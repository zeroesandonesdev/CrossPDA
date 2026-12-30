#include "PimScreen.h"

#if CROSSPDA_PIM

#include <FreeInkUIIcon.h>
#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimCategories.h>
#include <PimContacts.h>
#include <PimDateFormat.h>
#include <PimEventEdit.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>
#include <PimStatusStrip.h>
#include <PimTrash.h>

#include <algorithm>
#include <array>
#include <climits>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "CrossPointSettings.h"
#include "FrontlightToggle.h"
#include "NotebookPickerScreen.h"
#include "PimBarDraw.h"
#include "PimDeviceTime.h"
#include "PimEditorActivity.h"
#include "PimNavigation.h"
#include "PimRecordScreen.h"
#include "PimService.h"
#include "PimStripDraw.h"
#include "PimTextRender.h"
#include "RecentBooksStore.h"
#include "SyncScreen.h"
#include "activities/ActivityManager.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;
using pim::ui::AppSlot;

namespace {

// One handler for the whole frame, so subclasses keep five of the six.
constexpr fui::ActionId kActionFrame = 1;
constexpr int16_t kValueNotebook = 0;
constexpr int16_t kValueBack = 1;
constexpr int16_t kValueNotebooks = 2;
constexpr int16_t kValueTitle = 3;
constexpr int16_t kValueFirstAction = 10;
constexpr int16_t kValueFirstAppSlot = 20;

constexpr int16_t kTitleTabTop = 8;
constexpr int16_t kTitleTabPadding = 16;
constexpr int16_t kNotebookWidth = 160;

constexpr int16_t kActionInset = 4;
constexpr uint8_t kRuleWidth = 2;
constexpr unsigned long kStripCheckMs = 1000;

fui::Rect toRect(const pim::ui::FrameRect& r) { return fui::Rect{r.x, r.y, r.width, r.height}; }

// A ruled line across the top edge of `rect`.
void ruleAbove(fui::DrawTarget& target, const fui::Rect& rect) {
  target.fill(fui::Rect{rect.x, rect.y, rect.width, kRuleWidth}, fui::Paint::solid(fui::Color::Black));
}

// A new item made from `to`'s view: it joins the project `to`
// (pim-projects D11) or is attached to `to`.
bool linkNewItem(pim::PimStore& store, const pim::RecordId& to, const pim::RecordId& made, const bool join) {
  return join ? store.addToProject(made, to) : store.attach(to, made);
}

// Without a trusted clock the completion time is left out, not saved as 0.
void markDone(pim::Item& item, const bool done) {
  const int64_t now = PIM_SERVICE.nowMs();
  pim::setDone(item, done, now);
  if (now == 0) item.completedAt.reset();
}

// " · 20 min late" after `message` when a notice shows a minute or more
// after it was due (spec pim-clock), cut between characters.
void appendLate(char* message, const size_t size, const int64_t dueMs) {
  char late[48];
  if (!pim::ui::formatLate(dueMs, PIM_SERVICE.nowMs(), tr(STR_PIM_LATE_FORMAT), late, sizeof(late))) return;
  char tail[sizeof(late) + 4];
  std::snprintf(tail, sizeof(tail), " \xC2\xB7 %s", late);
  const size_t used = std::strlen(message);
  if (used + 1 >= size) return;
  const size_t length = pim::ui::utf8Cut(tail, std::strlen(tail), size - 1 - used);
  std::memcpy(message + used, tail, length);
  message[used + length] = '\0';
}

// Three short flashes, then the light as it was. About 1.5 s on the loop task.
void flashLight() {
  const bool wasOn = Frontlight.isOn();
  for (int i = 0; i < 3; ++i) {
    Frontlight.setOn(!wasOn);
    delay(250);
    Frontlight.setOn(wasOn);
    delay(250);
  }
}

}  // namespace

PimScreen::PimScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput, AppSlot app)
    : Activity(std::move(name), renderer, mappedInput), UiAppHost(renderer), currentApp(app) {}

void PimScreen::onEnter() {
  Activity::onEnter();
  // Read here: the history changes on the loop task, and only while the
  // screen is replaced.
  historyBehind = PIM_SERVICE.history().size() > 1;
  // The organiser is in front again; a screen opened over a book (Share) keeps
  // the book's way back.
  if (!openedOver) PimNavigation::forgetReturn();
  resetUi();
  app.on(kActionFrame, &PimScreen::onFrameEvent, this);
  seenStoreRows = PIM_SERVICE.storeRows();
  onEnterScreen();
  // Fast; the refresh policy (design D7) decides when to clean.
  app.setScreen(&PimScreen::frameScreen, this, fui::RefreshHint::Fast);
  requestUpdate();
}

void PimScreen::checkStrip() {
  const unsigned long now = millis();
  if (now - lastStripCheck >= kStripCheckMs) {
    lastStripCheck = now;
    const uint32_t key = currentStripKey();
    const uint32_t drawn = drawnStripKey.load();
    if (key != drawn && key != requestedStripKey) {
      requestedStripKey = key;
      if (pim::ui::sameStripDay(key, drawn)) {
        stripTick = true;
        Activity::requestUpdate();
      } else {
        requestUpdate();  // a new day: content may show "today"
      }
    }
  }
}

void PimScreen::timerDurationText(const uint32_t seconds, char* out, const size_t size) {
  if (seconds % 60 == 0) {
    std::snprintf(out, size, tr(STR_SLEEP_TIMER_VALUE_FORMAT), static_cast<unsigned>(seconds / 60));
  } else {
    pim::ui::formatDuration(static_cast<int64_t>(seconds) * 1000, false, out, size);
  }
}

// The notice's flashes wait for its frame (render() moves 1 to 2, loop() flashes).
void PimScreen::armNoticeFlash() {
  if (PIM_SERVICE.settings().clock.flashLight && Frontlight.present()) noticeFlash.store(kNoticeFlashArmed);
}

void PimScreen::checkClockDue() {
  if (!PIM_SERVICE.isOpen() || PIM_SERVICE.syncHeld()) return;
  const int64_t now = PIM_SERVICE.nowMs();
  if (now <= 0) return;
  const int64_t second = now / 1000;
  if (second == lastDueSecond || (popup && popup->isActive())) return;
  lastDueSecond = second;
  const pim::ui::PimSettings& settings = PIM_SERVICE.settings();
  const pim::ui::ClockState& state = settings.clockState;
  if (pim::ui::timerEnded(state, now) && PIM_SERVICE.timerNoticeShown() != state.timerEnd) {
    timerNotice();
    return;
  }
  PIM_SERVICE.resetCursorsIfAhead(now);
  pim::ui::DueCursor& cursor = PIM_SERVICE.clockDueCursor();
  // A snooze that came due before the cursor (while the device slept, or
  // before the clock moved back) rings late, once.
  if (state.snoozeUntil != 0 && state.snoozeUntil <= cursor.at && PIM_SERVICE.lateSnoozeShown() != state.snoozeUntil) {
    alarmNotice(pim::ui::DueAlarm{state.snoozeUntil, 0});
    return;
  }
  // Alarm clock and event alarms in time order; the other waits its turn.
  const pim_time::DeviceLocalTime zone;
  const pim::ui::DueAlarm due = pim::ui::nextDueAlarm(settings.clock, state, zone, cursor, now, now);
  const pim::ui::EventAlarm* event = PIM_SERVICE.dueEventAlarm(now);
  if (due.order >= 0 && (event == nullptr || due.at <= event->at)) {
    cursor = pim::ui::DueCursor{due.at, due.order};
    alarmNotice(due);
    return;
  }
  if (due.order < 0) cursor = pim::ui::DueCursor{now, INT_MAX};
  if (event == nullptr) return;
  const pim::ui::EventAlarm shown = *event;
  PIM_SERVICE.eventAlarmShown(shown);
  eventNotice(shown, zone);
}

// The event's start in device time and its title; Snooze rings it again
// later as an alarm, without the title.
void PimScreen::eventNotice(const pim::ui::EventAlarm& due, const pim::ui::LocalTime& device) {
  const pim::ItemSummary* summary = PIM_SERVICE.store().summary(due.item);
  if (summary == nullptr) return;
  // Its snooze is saved with no title ("Private" for a private event), so
  // no event title goes into the clock state, where a later notice, maybe
  // over the lock screen, would show it. This notice shows the title, but
  // not a hidden private one, and none while locked (spec pim-security).
  const pim::PimStore& store = PIM_SERVICE.store();
  const bool isPrivate = store.privateItem(*summary);
  pim::ui::Alarm alarm;
  if (isPrivate) alarm.label.assign(tr(STR_PIM_PRIVATE));
  pim::PString shown = alarm.label;
  if (PimService::locked()) {
    shown.clear();
  } else if (!isPrivate || !store.hiddenPrivate(*summary)) {
    shown.assign(summary->title.data(),
                 pim::ui::utf8Cut(summary->title.data(), summary->title.size(), pim::ui::kAlarmLabelMax));
  }
  char message[pim::ui::kAlarmLabelMax + pim::ui::kDateTextSize + 32];
  uint32_t date = 0;
  uint16_t minute = 0;
  if (due.allDay) {
    // All day: the date, and a snooze shows the time it was due.
    pim::ui::formatDate(message, pim::ui::kDateTextSize, due.date, pim::ui::DateStyle::Short,
                        PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames);
    device.split(due.at, date, minute);
  } else {
    device.split(due.startMs, date, minute);
    pim::ui::formatTime(message, sizeof(message), minute, SETTINGS.clockFormat != 1, pim::ui::kEnglishDateNames);
  }
  alarm.minute = minute;
  const size_t used = std::strlen(message);
  if (!shown.empty()) std::snprintf(message + used, sizeof(message) - used, "  %s", shown.c_str());
  appendLate(message, sizeof(message), due.at);
  armNoticeFlash();
  confirmAction(
      tr(STR_PIM_ALARM), message, tr(STR_PIM_SNOOZE),
      [this, alarm] {
        const int64_t now = PIM_SERVICE.nowMs();
        if (now <= 0) return;
        pim::ui::ClockState again = PIM_SERVICE.settings().clockState;
        pim::ui::snoozeAlarm(again, alarm, now + static_cast<int64_t>(pim::ui::kSnoozeSeconds) * 1000);
        if (!PIM_SERVICE.setClockState(again)) LOG_ERR("PIM", "Clock state not saved");
        requestUpdate();
      },
      tr(STR_DONE));
}

// The timer is done once its notice shows; +5 min runs it again from now.
void PimScreen::timerNotice() {
  pim::ui::ClockState changed = PIM_SERVICE.settings().clockState;
  const int64_t endedAt = changed.timerEnd;
  PIM_SERVICE.timerNoticeShown() = endedAt;  // even if the save below fails
  pim::ui::cancelTimer(changed);
  if (!PIM_SERVICE.setClockState(changed)) LOG_ERR("PIM", "Clock state not saved");
  char duration[16];
  timerDurationText(changed.timerSeconds, duration, sizeof(duration));
  uint32_t date = 0;
  uint32_t seconds = 0;
  PimService::localTime(endedAt, date, seconds);
  char at[pim::ui::kDateTextSize];
  pim::ui::formatTime(at, sizeof(at), static_cast<uint16_t>(seconds / 60), SETTINGS.clockFormat != 1,
                      pim::ui::kEnglishDateNames);
  char message[72];
  std::snprintf(message, sizeof(message), "%s  (%s)", duration, at);
  appendLate(message, sizeof(message), endedAt);
  armNoticeFlash();
  char extra[16] = "+";
  std::snprintf(extra + 1, sizeof(extra) - 1, tr(STR_SLEEP_TIMER_VALUE_FORMAT),
                static_cast<unsigned>(pim::ui::kTimerExtraSeconds / 60));
  confirmAction(
      tr(STR_PIM_TIMER), message, extra,
      [this] {
        pim::ui::ClockState again = PIM_SERVICE.settings().clockState;
        pim::ui::extendTimer(again, pim::ui::kTimerExtraSeconds, PIM_SERVICE.nowMs());
        if (!PIM_SERVICE.setClockState(again)) LOG_ERR("PIM", "Clock state not saved");
        requestUpdate();
      },
      tr(STR_DONE));
}

// A one-time alarm turns off as it rings, and a snooze is cleared; Snooze
// rings the same time and label again later.
void PimScreen::alarmNotice(const pim::ui::DueAlarm& due) {
  pim::ui::Alarm alarm;
  if (due.order == 0) {
    pim::ui::ClockState changed = PIM_SERVICE.settings().clockState;
    PIM_SERVICE.lateSnoozeShown() = changed.snoozeUntil;  // even if the save below fails
    alarm.minute = changed.snoozeMinute;
    alarm.label = changed.snoozeLabel;
    pim::ui::clearSnooze(changed);
    if (!PIM_SERVICE.setClockState(changed)) LOG_ERR("PIM", "Clock state not saved");
  } else {
    pim::ui::ClockSettings changed = PIM_SERVICE.settings().clock;
    const auto index = static_cast<size_t>(due.order - 1);
    if (index >= changed.alarms.size()) return;
    alarm = changed.alarms[index];
    pim::ui::alarmRang(changed, index);
    if (!PIM_SERVICE.setClock(changed)) LOG_ERR("PIM", "Clock settings not saved");
  }
  char message[pim::ui::kAlarmLabelMax + pim::ui::kDateTextSize + 32];
  pim::ui::formatTime(message, sizeof(message), alarm.minute, SETTINGS.clockFormat != 1, pim::ui::kEnglishDateNames);
  if (!alarm.label.empty()) {
    const size_t used = std::strlen(message);
    std::snprintf(message + used, sizeof(message) - used, "  %s", alarm.label.c_str());
  }
  appendLate(message, sizeof(message), due.at);
  armNoticeFlash();
  confirmAction(
      tr(STR_PIM_ALARM), message, tr(STR_PIM_SNOOZE),
      [this, alarm] {
        pim::ui::ClockState again = PIM_SERVICE.settings().clockState;
        const int64_t now = PIM_SERVICE.nowMs();
        if (now <= 0) return;
        pim::ui::snoozeAlarm(again, alarm, now + static_cast<int64_t>(pim::ui::kSnoozeSeconds) * 1000);
        if (!PIM_SERVICE.setClockState(again)) LOG_ERR("PIM", "Clock state not saved");
        requestUpdate();
      },
      tr(STR_DONE));
}

void PimScreen::requestLiveUpdate() {
  liveTick = true;
  Activity::requestUpdate();
}

void PimScreen::showOptions(const char* title, const char* const* labels, const int count, const int current,
                            std::function<void(int)> onSelect) {
  app.clearTapFlash();
  {
    RenderLock lock;  // render() reads the popup's strings
    ensurePopup();
    popup->show(title, labels, count, current, std::move(onSelect));
  }
  requestUpdate();
}

OptionPopup& PimScreen::choicePopup() {
  ensurePopup();
  return *popup;
}

void PimScreen::ensurePopup() {
  if (popup) return;
  popup = std::make_unique<OptionPopup>();
  // Inside the content band, so a long list scrolls instead of covering the bar.
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  popup->limitTo(toRect(frame.content));
}

void PimScreen::newNote(const pim::RecordId& notebook, const pim::RecordId& attachTo, const NewLink link) {
  if (!PIM_SERVICE.isOpen()) return;
  // The note screen: Title and Body together, the caret in the title (design D42).
  auto editor = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_NEW_NOTE), "",
                                                     PimEditorActivity::Mode::Note);
  if (!editor) {
    LOG_ERR("PIM", "OOM: new note editor");
    return;
  }
  editor->noteTitle("", true);
  editor->editsItem(pim::RecordId{}, false);
  app.clearTapFlash();
  const AppSlot slot = pim::isZeroId(attachTo) ? AppSlot::Notes : appSlot();
  startActivityForResult(std::move(editor), [this, notebook, attachTo, slot, link](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::Item note;
    note.roles = pim::kRoleNote;
    note.notebook = notebook;
    if (!pim::ui::noteFromScreen(text.c_str(), text.size(), note.title, note.body)) return;  // nothing typed
    pim::PimStore& store = PIM_SERVICE.store();
    if (!store.createItem(note)) {
      LOG_ERR("PIM", "Note not created: %u", static_cast<unsigned>(store.lastError()));
      return;
    }
    // If the item went meanwhile, the note is kept on its own.
    if (!pim::isZeroId(attachTo) && !linkNewItem(store, attachTo, note.id, link == NewLink::JoinProject)) {
      LOG_ERR("PIM", "Note not attached");
    }
    if (pim::isZeroId(attachTo) && appSlot() == AppSlot::Notes) takeFilterCategory(note.id);
    PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenNoteView, slot, note.id);
  });
}

uint8_t PimScreen::searchRoleOf(const AppSlot app) {
  switch (app) {
    case AppSlot::Calendar:
      return pim::kRoleEvent;
    case AppSlot::Contacts:
      return pim::kRoleContact;
    case AppSlot::Tasks:
      return pim::kRoleTask;
    case AppSlot::Notes:
      return pim::kRoleNote;
    default:
      return 0;
  }
}

void PimScreen::askSearchText(const pim::PString& start, std::function<void(const pim::PString&)> onQuery,
                              const bool needsStore) {
  if (needsStore && !PIM_SERVICE.isOpen()) return;
  // The organiser's editor, for Paste (design D38); no typing aids in a search.
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_SEARCH),
                                                       std::string(start.c_str(), start.size()),
                                                       PimEditorActivity::Mode::Title, kSearchMax, false);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: search keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [onQuery = std::move(onQuery), needsStore](const ActivityResult& result) {
    if (result.isCancelled || (needsStore && !PIM_SERVICE.isOpen())) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    if (text.find_first_not_of(" \t") == std::string::npos) return;  // nothing typed
    onQuery(pim::PString(text.c_str(), text.size()));
  });
}

void PimScreen::startSearch(const uint8_t firstRole, const bool again, const bool onlyFirst) {
  const AppSlot slot = appSlot();
  const bool only = again ? PIM_SERVICE.searchOnlyFirst() : onlyFirst;
  askSearchText(again ? PIM_SERVICE.searchQuery() : pim::PString(),
                [this, firstRole, again, slot, only](const pim::PString& query) {
                  PIM_SERVICE.searchQuery() = query;
                  PIM_SERVICE.searchFirstRole() = firstRole;
                  PIM_SERVICE.searchOnlyFirst() = only;
                  PimNavigation::openSearch(renderer, mappedInput, slot, again);
                });
}

void PimScreen::newTask(const pim::RecordId& notebook, const pim::RecordId& parent, const pim::RecordId& attachTo,
                        const NewLink link) {
  if (!PIM_SERVICE.isOpen()) return;
  const bool subtask = !pim::isZeroId(parent);
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput,
                                                       subtask ? tr(STR_PIM_NEW_SUBTASK) : tr(STR_PIM_NEW_TASK), "",
                                                       PimEditorActivity::Mode::Title, pim::ui::kTitleEditMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: new task keyboard");
    return;
  }
  // A private task's new subtask is private too (owner, 2026-12-12), and so is its typing.
  const pim::ItemSummary* parentSummary = subtask ? PIM_SERVICE.store().summary(parent) : nullptr;
  keyboard->editsItem(pim::RecordId{}, parentSummary != nullptr && PIM_SERVICE.store().privateItem(*parentSummary));
  app.clearTapFlash();
  startActivityForResult(
      std::move(keyboard), [this, notebook, parent, subtask, attachTo, link](const ActivityResult& result) {
        if (result.isCancelled) return;
        const std::string& text = std::get<KeyboardResult>(result.data).text;
        pim::Item task;
        task.roles = pim::kRoleTask;
        task.notebook = notebook;
        if (!pim::ui::titleFromTyping(text.c_str(), text.size(), task.title)) return;
        pim::PimStore& store = PIM_SERVICE.store();
        // A private task's new subtask is private too (owner, 2026-12-12).
        const pim::ItemSummary* above = subtask ? store.summary(parent) : nullptr;
        task.isPrivate = above != nullptr && above->is(pim::ItemSummary::kPrivate);
        if (!store.createItem(task)) {
          LOG_ERR("PIM", "Task not created: %u", static_cast<unsigned>(store.lastError()));
          return;
        }
        // Last among the subtasks. If the parent went meanwhile, the new one stays a plain task.
        if (subtask && !store.addSubtask(parent, task.id, pim::RecordId{})) LOG_ERR("PIM", "Not made a subtask");
        // Spec "Subtask takes the category"; a top-level task made in Tasks
        // takes the list's (spec "Creating inside a filter").
        if (subtask) {
          const pim::RecordId tag = pim::ui::categoryOf(store, parent);
          const pim::Tag* category = pim::isZeroId(tag) ? nullptr : store.tag(tag);
          // A copy: setting it can change the store's tags.
          const pim::PString name = category ? category->name : pim::PString();
          if (category && !pim::ui::setCategory(store, task.id, name)) LOG_ERR("PIM", "Category not set");
        } else if (pim::isZeroId(attachTo) && appSlot() == AppSlot::Tasks) {
          takeFilterCategory(task.id);
        }
        if (!pim::isZeroId(attachTo) && !linkNewItem(store, attachTo, task.id, link == NewLink::JoinProject)) {
          LOG_ERR("PIM", "Task not attached");
        }
        PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenTaskView, appSlot(), task.id);
      });
}

namespace {
constexpr size_t kNameMax = 60;  // bytes typed for a name
}  // namespace

void PimScreen::newProject(std::function<void(const pim::RecordId&)> onCreated) {
  if (!PIM_SERVICE.isOpen()) return;
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_NEW_PROJECT), "",
                                                       PimEditorActivity::Mode::Title, pim::ui::kTitleEditMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: new project keyboard");
    return;
  }
  keyboard->editsItem(pim::RecordId{}, false);
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [onCreated = std::move(onCreated)](const ActivityResult& result) {
    if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::Item project;
    project.roles = pim::kRoleProject;
    if (!pim::ui::titleFromTyping(text.c_str(), text.size(), project.title)) return;
    project.projectStatus = static_cast<uint8_t>(pim::ProjectStatus::NotStarted);
    project.projectPriority = static_cast<uint8_t>(pim::ProjectPriority::Medium);
    pim::PimStore& store = PIM_SERVICE.store();
    if (!store.createItem(project)) {
      LOG_ERR("PIM", "Project not created: %u", static_cast<unsigned>(store.lastError()));
      return;
    }
    onCreated(project.id);
  });
}

void PimScreen::newContact(const pim::RecordId& notebook, std::function<void(const pim::RecordId&)> onCreated) {
  if (!PIM_SERVICE.isOpen()) return;
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_FIRST_NAME), "",
                                                       PimEditorActivity::Mode::Title, kNameMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: contact keyboard");
    return;
  }
  keyboard->editsItem(pim::RecordId{}, false);
  app.clearTapFlash();
  startActivityForResult(
      std::move(keyboard), [this, notebook, onCreated = std::move(onCreated)](const ActivityResult& result) mutable {
        if (result.isCancelled) return;
        const std::string& text = std::get<KeyboardResult>(result.data).text;
        pim::PString first;
        pim::ui::titleFromTyping(text.c_str(), text.size(), first);  // may be empty
        auto last = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_LAST_NAME), "",
                                                         PimEditorActivity::Mode::Title, kNameMax);
        if (!last) {
          LOG_ERR("PIM", "OOM: contact keyboard");
          return;
        }
        last->editsItem(pim::RecordId{}, false);
        startActivityForResult(std::move(last), [this, notebook, first = std::move(first),
                                                 onCreated = std::move(onCreated)](const ActivityResult& lastResult) {
          if (lastResult.isCancelled || !PIM_SERVICE.isOpen()) return;
          const std::string& typed = std::get<KeyboardResult>(lastResult.data).text;
          pim::Item contact;
          contact.roles = pim::kRoleContact;
          contact.notebook = notebook;
          contact.firstName = first;
          pim::ui::titleFromTyping(typed.c_str(), typed.size(), contact.lastName);
          if (!pim::ui::contactTitle(contact, contact.title)) return;  // nothing typed
          pim::PimStore& store = PIM_SERVICE.store();
          if (!store.createItem(contact)) {
            LOG_ERR("PIM", "Contact not created: %u", static_cast<unsigned>(store.lastError()));
            return;
          }
          if (appSlot() == AppSlot::Contacts) takeFilterCategory(contact.id);
          onCreated(contact.id);
        });
      });
}

void PimScreen::pickTime(const char* title, const uint16_t current, std::function<void(uint16_t)> onTime,
                         uint8_t step) {
  if (step < 5 || 60 % step != 0) step = 15;
  const bool clock24h = SETTINGS.clockFormat != 1;
  char hours[24][pim::ui::kDateTextSize];  // short-lived: the popup copies them
  const char* options[24];
  for (int hour = 0; hour < 24; ++hour) {
    pim::ui::formatTime(hours[hour], sizeof(hours[hour]), static_cast<uint16_t>(hour * 60), clock24h,
                        pim::ui::kEnglishDateNames);
    options[hour] = hours[hour];
  }
  const int currentHour = std::min(current / 60, 23);
  showOptions(title, options, 24, currentHour,
              [this, current, currentHour, clock24h, step, onTime = std::move(onTime)](const int hour) mutable {
                if (hour < 0 || hour > 23) return;
                // The steps, with a time set elsewhere (10:20) kept in its place.
                constexpr int kMaxTimes = 60 / 5 + 1;
                std::array<uint16_t, kMaxTimes> times{};
                int count = 0;
                const bool odd = hour == currentHour && current % step != 0;
                for (int minute = 0; minute < 60; minute += step) {
                  const auto at = static_cast<uint16_t>(hour * 60 + minute);
                  if (odd && current < at && (count == 0 || times[count - 1] < current)) times[count++] = current;
                  times[count++] = at;
                }
                if (odd && times[count - 1] < current) times[count++] = current;
                char labels[kMaxTimes][pim::ui::kDateTextSize];
                const char* choices[kMaxTimes];
                int shown = 0;
                for (int i = 0; i < count; ++i) {
                  pim::ui::formatTime(labels[i], sizeof(labels[i]), times[i], clock24h, pim::ui::kEnglishDateNames);
                  choices[i] = labels[i];
                  if (times[i] == current) shown = i;
                }
                showOptions(tr(STR_PIM_MINUTES), choices, count, shown,
                            [times, count, onTime = std::move(onTime)](const int choice) {
                              if (choice >= 0 && choice < count) onTime(times[choice]);
                            });
              });
}

void PimScreen::newAppointment(const uint32_t date, const pim::RecordId& notebook, const int start,
                               const pim::RecordId& attachTo, const NewLink link) {
  if (!PIM_SERVICE.isOpen() || date == 0) return;
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_NEW_APPOINTMENT), "",
                                                       PimEditorActivity::Mode::Title, pim::ui::kTitleEditMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: new appointment keyboard");
    return;
  }
  keyboard->editsItem(pim::RecordId{}, false);
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, date, notebook, start, attachTo,
                                               link](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::PString title;
    if (!pim::ui::titleFromTyping(text.c_str(), text.size(), title)) return;  // nothing typed
    const auto create = [this, date, notebook, title, attachTo, link](const uint16_t at) {
      if (!PIM_SERVICE.isOpen()) return;
      pim::Item event;
      event.title = title;
      event.notebook = notebook;
      pim::ui::startEvent(event, date, at);
      pim::PimStore& store = PIM_SERVICE.store();
      if (!store.createItem(event)) {
        LOG_ERR("PIM", "Event not created: %u", static_cast<unsigned>(store.lastError()));
        return;
      }
      if (!pim::isZeroId(attachTo) && !linkNewItem(store, attachTo, event.id, link == NewLink::JoinProject)) {
        LOG_ERR("PIM", "Event not attached");
      }
      PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenEventView, AppSlot::Calendar, event.id,
                              date);
    };
    if (start >= 0) {
      create(static_cast<uint16_t>(start));
    } else {
      // Owner, 2026-12-09: New asks for the start; cancelling makes nothing.
      pickTime(tr(STR_PIM_STARTS_AT), static_cast<uint16_t>(PIM_SERVICE.settings().calendar.dayStartHour * 60), create);
    }
  });
}

void PimScreen::tickTask(const pim::ui::TaskRow& row, std::function<void()> reload) {
  if (!PIM_SERVICE.isOpen() || !pim::ui::taskTickable(row)) return;
  const pim::ui::TaskRow task = row;  // `reload` may replace the caller's rows
  pim::PimStore& store = PIM_SERVICE.store();
  if (task.repeating) {
    uint32_t today = 0;
    uint32_t seconds = 0;
    if (!PIM_SERVICE.localNow(today, seconds)) return;  // "missed" needs today's date
    if (!store.handleTaskOccurrence(task.id, today, true)) LOG_ERR("PIM", "Occurrence not completed");
    reload();
    return;
  }
  pim::Item item;
  if (!store.getItem(task.id, item)) return;
  const bool done = !item.done;
  markDone(item, done);
  if (!store.saveItem(item)) {
    LOG_ERR("PIM", "Task not saved: %u", static_cast<unsigned>(store.lastError()));
    return;
  }
  reload();
  // Spec "Last subtask done": offer the parent, never tick it.
  if (!done || !pim::ui::lastOpenSubtask(store, task.id)) return;
  const pim::RecordId parent = store.parentOf(task.id);
  const pim::ItemSummary* summary = store.summary(parent);
  if (summary == nullptr) return;
  char title[48];
  pim::ui::shortTitle(summary->title.empty() ? tr(STR_PIM_UNTITLED) : summary->title.c_str(), title, sizeof(title), 40);
  char message[200];
  snprintf(message, sizeof(message), tr(STR_PIM_PARENT_DONE_FORMAT), title);
  confirmAction(
      "", message, tr(STR_PIM_MARK_DONE),
      [parent, reload] {
        if (!PIM_SERVICE.isOpen()) return;
        pim::PimStore& store = PIM_SERVICE.store();
        const pim::ItemSummary* now = store.summary(parent);  // it may have changed meanwhile
        if (now == nullptr || now->is(pim::ItemSummary::kDone) || now->is(pim::ItemSummary::kRepeats)) return;
        pim::Item item;
        if (!store.getItem(parent, item)) return;
        markDone(item, true);
        if (!store.saveItem(item)) LOG_ERR("PIM", "Task not saved: %u", static_cast<unsigned>(store.lastError()));
        reload();
      },
      tr(STR_PIM_LEAVE_OPEN));
}

void PimScreen::showMessage(const char* title, const char* message, std::function<void()> onOk) {
  app.clearTapFlash();
  const char* options[] = {tr(STR_OK_BUTTON)};
  {
    RenderLock lock;  // render() reads the popup's strings
    ensurePopup();
    popup->showMessage(title, message, options, 1, 0, [onOk = std::move(onOk)](int) {
      if (onOk) onOk();
    });
  }
  requestUpdate();
}

void PimScreen::confirmAction(const char* title, const char* message, const char* confirmLabel,
                              std::function<void()> onConfirm, const char* cancelLabel) {
  app.clearTapFlash();
  const char* options[] = {cancelLabel ? cancelLabel : tr(STR_CANCEL), confirmLabel};
  {
    RenderLock lock;  // render() reads the popup's strings
    ensurePopup();
    popup->showMessage(title, message, options, 2, 0, [onConfirm = std::move(onConfirm)](const int choice) {
      if (choice == 1) onConfirm();
    });
  }
  requestUpdate();
}

void PimScreen::loop() {
  if (noticeFlash.load() == kNoticeFlashDrawn) {
    noticeFlash.store(kNoticeFlashNone);
    flashLight();
  }
  checkStrip();
  checkClockDue();
  if (PIM_SERVICE.storeRows() != seenStoreRows && !(popup && popup->isActive())) {
    seenStoreRows = PIM_SERVICE.storeRows();
    onStoreChanged();
    requestUpdate();
  }
  if (popup && popup->handleInput(mappedInput, [this] { requestUpdate(); })) return;
  TouchRoute route;
  if (wantsTouchFirst() && routingReady()) {
    route.snap = touchSnapshotFrom(mappedInput, usesLongPress());
    if (takeTouch(route.snap)) return;
    if (route.snap.touchPressed || route.snap.touchReleased) {
      route.routed = true;
      route.event = this->route(route.snap);
    }
  } else {
    route = routeTouch(mappedInput, usesLongPress());
  }
  if (route.routed && !route.event && route.snap.longPress && route.snap.touchReleased) {
    if (onLongPressAt(route.snap.touchX, route.snap.touchY)) return;
    // A long press where nothing takes one counts as a tap, so a screen with
    // long-press rows treats every other control as one without them.
    fui::InputSnapshot tap = route.snap;
    tap.longPress = false;
    route.event = this->route(tap);
  }
  if (route.routed && app.invalidated()) requestUpdate();
  if (route.event) onTouchRouted();
  if (route) return;
  const pim::ui::ButtonAction action = pressedButtonAction();
  if (action != pim::ui::ButtonAction::None) {
    runButtonAction(action);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) goBack();
}

void PimScreen::goBack() {
  app.clearTapFlash();  // Back leaves the screen or changes its level
  if (onBack()) return;
  if (openedOver) {
    finish();
    return;
  }
  PimNavigation::back(renderer, mappedInput);
}

bool PimScreen::backEnabled() const { return historyBehind || openedOver; }

bool PimScreen::usesOrganiserDoubleTap() const {
  // Confirm does nothing on organiser screens, so Home taps need not wait for it.
  const auto action =
      pim::ui::buttonAction(PIM_SERVICE.settings().navigation, pim::ui::PimButton::Home, pim::ui::Press::Double);
  return action != pim::ui::ButtonAction::None && action != pim::ui::ButtonAction::Confirm;
}

pim::ui::ButtonAction PimScreen::pressedButtonAction() {
  using pim::ui::PimButton;
  using pim::ui::Press;
  using Button = MappedInputManager::Button;
  // The X4 Pro's Left and Right keys are the side pair Up and Down, which the
  // reader's front-button remapping doesn't touch.
  PimButton button;
  Press press;
  // Power set to Page turn turns the page here too, as in the reader
  // (ReaderUtils.h); Refresh screen and the frontlight are handled in main.cpp.
  if (mappedInput.homeButtonAction() == HomeButtonAction::NextPage ||
      (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::PAGE_TURN && mappedInput.wasPowerSingleClick())) {
    return pim::ui::ButtonAction::Next;
  }
  if (mappedInput.wasOrganiserHomeTapped() || mappedInput.wasOrganiserHomeHeld() ||
      mappedInput.wasOrganiserHomeDoubleTapped()) {
    button = PimButton::Home;
    press = mappedInput.wasOrganiserHomeHeld()           ? Press::Hold
            : mappedInput.wasOrganiserHomeDoubleTapped() ? Press::Double
                                                         : Press::Tap;
  } else if (mappedInput.wasLongPressed(Button::Up, pim::ui::kButtonHoldMs)) {
    button = PimButton::Left;
    press = Press::Hold;
  } else if (mappedInput.wasLongPressed(Button::Down, pim::ui::kButtonHoldMs)) {
    button = PimButton::Right;
    press = Press::Hold;
  } else if (mappedInput.wasReleased(Button::Up) || mappedInput.wasReleased(Button::Down)) {
    button = mappedInput.wasReleased(Button::Up) ? PimButton::Left : PimButton::Right;
    press = Press::Tap;
  } else {
    return pim::ui::ButtonAction::None;
  }
  if (press == Press::Hold && button != PimButton::Home && onSideHold(button == PimButton::Right)) {
    return pim::ui::ButtonAction::None;
  }
  const pim::ui::PimSettings& settings = PIM_SERVICE.settings();
  return pim::ui::buttonAction(settings.navigation, button, press);
}

void PimScreen::runButtonAction(const pim::ui::ButtonAction action) {
  using pim::ui::ButtonAction;
  LOG_DBG("PIM", "Button action %u", static_cast<unsigned>(action));
  // Opened over another activity: only what stays on this screen.
  if (openedOver && action != ButtonAction::Previous && action != ButtonAction::Next &&
      action != ButtonAction::RefreshScreen && action != ButtonAction::ToggleFrontlight) {
    return;
  }
  if (onButtonAction(action)) return;
  switch (action) {
    case ButtonAction::Launcher:
      if (isHomeActivity()) return;  // already home: no redraw
      app.clearTapFlash();
      PimNavigation::openLauncher(renderer, mappedInput);
      return;
    case ButtonAction::Today:  // the Agenda handles it itself (back to today)
      app.clearTapFlash();
      PimNavigation::openApp(renderer, mappedInput, AppSlot::Today);
      return;
    case ButtonAction::Calendar:
    case ButtonAction::Contacts:
    case ButtonAction::Tasks:
    case ButtonAction::Notes: {
      constexpr AppSlot kApps[] = {AppSlot::Calendar, AppSlot::Contacts, AppSlot::Tasks, AppSlot::Notes};
      static_assert(static_cast<uint8_t>(ButtonAction::Notes) - static_cast<uint8_t>(ButtonAction::Calendar) == 3,
                    "Calendar to Notes are in kApps order");
      const AppSlot slot = kApps[static_cast<uint8_t>(action) - static_cast<uint8_t>(ButtonAction::Calendar)];
      PimNavigation::openApp(renderer, mappedInput, slot);
      return;
    }
    case ButtonAction::ContinueReading: {
      app.clearTapFlash();
      std::string path;
      std::string title;
      if (bookBeingRead(path, title)) {
        PimNavigation::markReturn();
        activityManager.goToReader(path);
      } else {
        PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenLibrary);
      }
      return;
    }
    case ButtonAction::RefreshScreen: {
      RenderLock lock;
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
      return;
    }
    case ButtonAction::ToggleFrontlight:
      toggleFrontlight();
      return;
    case ButtonAction::NewTask:
      if (PIM_SERVICE.isOpen()) newTask(pim::ui::newItemNotebook(pim::RecordId{}, PIM_SERVICE.store()));
      return;
    case ButtonAction::NewNote:
      if (PIM_SERVICE.isOpen()) newNote(pim::ui::newItemNotebook(pim::RecordId{}, PIM_SERVICE.store()));
      return;
    case ButtonAction::NewEvent: {
      uint32_t today = 0;
      uint32_t seconds = 0;
      if (PIM_SERVICE.isOpen() && PIM_SERVICE.localNow(today, seconds)) {
        newAppointment(today, pim::ui::newItemNotebook(pim::RecordId{}, PIM_SERVICE.store()));
      }
      return;
    }
    case ButtonAction::NewContact:
      if (!PIM_SERVICE.isOpen()) return;
      newContact(pim::ui::newItemNotebook(pim::RecordId{}, PIM_SERVICE.store()), [this](const pim::RecordId& id) {
        PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenContactView, AppSlot::Contacts, id);
      });
      return;
    case ButtonAction::Calculator:
      if (name == "PimCalculator") return;  // already here: no second history entry
      app.clearTapFlash();
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenCalculator);
      return;
    case ButtonAction::Weather:
      if (name == "PimWeather") return;
      app.clearTapFlash();
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenWeather);
      return;
    case ButtonAction::Sync:  // spec pim-sync: a mapped button syncs at once (the Sync screen handles it there)
      app.clearTapFlash();
      SyncScreen::syncOnOpen();
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenSync);
      return;
    case ButtonAction::Search:  // the Launcher's action bar
      searchHere();
      return;
    default:
      LOG_DBG("PIM", "Button action %u not available here", static_cast<unsigned>(action));
      return;
  }
}

bool PimScreen::bookBeingRead(std::string& path, std::string& title) {
  for (const auto& book : RECENT_BOOKS.getBooks()) {
    if (RecentBooksStore::isMissing(book)) continue;
    path = book.path;
    title = book.title;
    return true;
  }
  return false;
}

void PimScreen::requestUpdate(const bool immediate) {
  fullRedraw = true;
  Activity::requestUpdate(immediate);
}

void PimScreen::requestUpdateAndWait() {
  fullRedraw = true;
  Activity::requestUpdateAndWait();
}

void PimScreen::render(RenderLock&&) {
  // Strip (or live area) only for the ticks alone: not when this screen asked
  // for a redraw, and not when another screen was shown since the last render. Requests
  // made straight to ActivityManager carry no tick, so they redraw in full,
  // unless one lands in the same render as a tick.
  const uint32_t visit = activityManager.visit();
  const bool tick = stripTick.exchange(false) | pim_strip::takeTick();
  const bool live = liveTick.exchange(false);
  const bool full = fullRedraw.exchange(false);
  const bool newScreen = visit != renderedVisit;
  const bool partial = (tick || live) && !full && !newScreen;
  renderedVisit = visit;

  renderer.clearScreen();
  renderUi();
  renderOverlay();
  if (popup) popup->render(renderer);
  if (app.interactionOverflowed() || app.handlerOverflowed()) {
    LOG_ERR("PIM", "%s: too many tap areas or handlers; some taps are dropped", name.c_str());
  }
  // A partial push assumes the rest of the framebuffer matches the panel;
  // the only expected difference is a tap flash that this render cleared.
  fui::Rect liveRect{};
  if (partial && (!live || liveArea(liveRect))) {
    // Live pushes clean the whole screen now and then (RefreshPolicy).
    const bool clean = live && PIM_SERVICE.refreshPolicy().onLivePush(PIM_SERVICE.settings().appearance) ==
                                   pim::ui::PanelRefresh::Clean;
    if (clean) {
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    } else if (CROSSPDA_NO_DISPLAY_WINDOW) {
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    } else {
      // One push: the strip, the live area, or the band holding both.
      const pim::ui::PimFrame frame = pim::ui::pimFrame(renderer.getScreenWidth(), renderer.getScreenHeight());
      const fui::Rect strip{frame.status.x, frame.status.y, frame.status.width, frame.status.height};
      fui::Rect push = tick ? strip : liveRect;
      if (tick && live) {
        const auto left = std::min(strip.x, liveRect.x);
        const auto top = std::min(strip.y, liveRect.y);
        push = fui::Rect{left, top, static_cast<int16_t>(std::max(strip.right(), liveRect.right()) - left),
                         static_cast<int16_t>(std::max(strip.bottom(), liveRect.bottom()) - top)};
      }
      renderer.displayWindow(push.x, push.y, push.width, push.height);
    }
    if (tick) PIM_SERVICE.refreshPolicy().onStripPush();
  } else {
    const fui::RefreshHint hint = app.lastRenderRefreshHint();
    // A new FreeInkApp starts with a Full hint that setScreen() can't lower,
    // so the hint counts only after the screen's first draw.
    const bool asked = (!newScreen && (hint == fui::RefreshHint::Full || hint == fui::RefreshHint::Clean)) ||
                       (cleanFirst && !drawnBefore);
    const bool clean = PIM_SERVICE.refreshPolicy().onScreenRedraw(PIM_SERVICE.settings().appearance, currentApp, visit,
                                                                  !drawnBefore, asked) == pim::ui::PanelRefresh::Clean;
    drawnBefore = true;
    renderer.displayBuffer(clean ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  }
  drawnStripKey = buildingStripKey;
  if (!partial && popup && popup->isActive()) {
    uint8_t armed = kNoticeFlashArmed;
    noticeFlash.compare_exchange_strong(armed, kNoticeFlashDrawn);  // the notice is on the panel
  }
}

uint32_t PimScreen::currentStripKey() { return pim_strip::currentKey(); }

const char* PimScreen::pickerLabel() const {
  const pim::PString& name = PIM_SERVICE.currentNotebookName(currentApp);
  return name.empty() ? tr(STR_PIM_ALL) : name.c_str();
}

void PimScreen::onNotebookPicker() { openNotebookPicker(); }

const char* PimScreen::categoryLabel() const {
  switch (PIM_SERVICE.categoryFilter(currentApp).kind) {
    case pim::ui::CategoryFilter::Kind::Category:
      return PIM_SERVICE.categoryFilterName(currentApp).c_str();
    case pim::ui::CategoryFilter::Kind::None:
      return tr(STR_NONE_OPT);  // as the popup and the owner's list say
    case pim::ui::CategoryFilter::Kind::All:
      break;
  }
  return tr(STR_PIM_ALL);
}

void PimScreen::pickCategoryFilter(const size_t page) {
  if (!PIM_SERVICE.isOpen()) return;
  using pim::ui::FilterLine;
  const pim::PimStore& store = PIM_SERVICE.store();
  pim::PVector<pim::RecordId> tags = pim::ui::categories(store);
  FilterLine onPage[pim::ui::kFilterPageLines];
  const size_t count = pim::ui::filterPage(tags.size(), page, onPage);
  std::array<FilterLine, pim::ui::kFilterPageLines> lines{};  // kept by the popup's handler
  std::copy(onPage, onPage + count, lines.begin());
  const pim::ui::CategoryFilter& shown = PIM_SERVICE.categoryFilter(currentApp);
  const char* options[pim::ui::kFilterPageLines];
  int current = 0;
  for (size_t i = 0; i < count; ++i) {
    switch (lines[i].kind) {
      case FilterLine::Kind::All:
        options[i] = tr(STR_PIM_ALL);
        break;
      case FilterLine::Kind::None:
        options[i] = tr(STR_NONE_OPT);
        if (shown.kind == pim::ui::CategoryFilter::Kind::None) current = static_cast<int>(i);
        break;
      case FilterLine::Kind::Category:
        options[i] = store.tag(tags[lines[i].index])->name.c_str();
        if (shown.kind == pim::ui::CategoryFilter::Kind::Category && shown.tag == tags[lines[i].index]) {
          current = static_cast<int>(i);
        }
        break;
      case FilterLine::Kind::Previous:
        options[i] = tr(STR_PIM_PREVIOUS);
        break;
      case FilterLine::Kind::Next:
        options[i] = tr(STR_PIM_NEXT);
        break;
    }
  }
  showOptions(tr(STR_PIM_CATEGORY), options, static_cast<int>(count), current,
              [this, page, count, lines, tags = std::move(tags)](const int choice) {
                if (choice < 0 || static_cast<size_t>(choice) >= count) return;
                const FilterLine line = lines[choice];
                pim::ui::CategoryFilter filter;
                switch (line.kind) {
                  case FilterLine::Kind::Previous:
                    pickCategoryFilter(page > 0 ? page - 1 : 0);
                    return;
                  case FilterLine::Kind::Next:
                    pickCategoryFilter(page + 1);
                    return;
                  case FilterLine::Kind::None:
                    filter.kind = pim::ui::CategoryFilter::Kind::None;
                    break;
                  case FilterLine::Kind::Category:
                    filter.kind = pim::ui::CategoryFilter::Kind::Category;
                    filter.tag = tags[line.index];
                    break;
                  case FilterLine::Kind::All:
                    break;
                }
                PIM_SERVICE.pickCategory(currentApp, filter);
                onNotebookChanged();
              });
}

void PimScreen::takeFilterCategory(const pim::RecordId& id) {
  if (!PIM_SERVICE.isOpen()) return;
  PIM_SERVICE.dropMissingCategory(currentApp);
  if (PIM_SERVICE.categoryFilter(currentApp).kind != pim::ui::CategoryFilter::Kind::Category) return;
  if (!pim::ui::setCategory(PIM_SERVICE.store(), id, PIM_SERVICE.categoryFilterName(currentApp))) {
    LOG_ERR("PIM", "Category not set");
  }
}

void PimScreen::openNotebookPicker() {
  app.clearTapFlash();
  startActivityForResult(std::make_unique<NotebookPickerScreen>(renderer, mappedInput, currentApp),
                         [this](const ActivityResult&) { onNotebookChanged(); });
}

void PimScreen::onAppSlot(AppSlot slot) {
  // On the Agenda, its own slot goes back to today.
  if (slot == AppSlot::Today && onButtonAction(pim::ui::ButtonAction::Today)) return;
  PimNavigation::openApp(renderer, mappedInput, slot);
}

void PimScreen::frameScreen(UiScreen& screen, void* user) { static_cast<PimScreen*>(user)->buildFrame(screen); }

void PimScreen::buildFrame(UiScreen& screen) {
  const fui::Rect full = screen.device().screen();
  const pim::ui::PimFrame frame = pim::ui::pimFrame(full.width, full.height);
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();

  buildStatusStrip(screen, toRect(frame.status));
  ruleAbove(target, toRect(frame.title));

  // Title row: a black tab with the screen title on the left, the notebook on the right.
  fui::TextStyle titleText;
  titleText.font = theme.fontTitle;
  titleText.bold = true;
  titleText.color = fui::Color::White;
  titleText.align = fui::TextAlign::Center;
  const char* titleLabel = title();
  const bool notebooksButton = filtersByNotebook() && showsNotebooksButton();
  const auto slotsWidth = static_cast<int16_t>(kNotebookWidth * (notebooksButton ? 2 : 1));
  const int16_t tabWidth =
      static_cast<int16_t>(target.measureText(titleText.font, titleLabel, titleText).width + 2 * kTitleTabPadding);
  const fui::Rect tab{0, static_cast<int16_t>(frame.title.y + kTitleTabTop),
                      std::min<int16_t>(tabWidth, static_cast<int16_t>(full.width - slotsWidth)),
                      static_cast<int16_t>(frame.title.height - kTitleTabTop)};
  target.fill(tab, fui::Paint::solid(fui::Color::Black), 8, fui::CornerTopRight);
  target.text(fui::Rect{static_cast<int16_t>(tab.x + kTitleTabPadding), tab.y,
                        static_cast<int16_t>(tab.width - 2 * kTitleTabPadding), tab.height},
              titleLabel, titleText);
  if (titleTappable()) {
    screen.frame().hit(fui::Rect{tab.x, frame.title.y, tab.width, frame.title.height}, kActionFrame, kValueTitle,
                       fui::InputTouch);
  }

  if (filtersByNotebook()) {
    fui::ButtonProps notebook;
    notebook.label = pickerLabel();
    notebook.action = kActionFrame;
    notebook.value = kValueNotebook;
    notebook.minTouchSize = pim::ui::kMinTouchSize;
    notebook.borderEdges = fui::EdgesNone;
    notebook.text.font = theme.fontBody;
    screen.button(notebook, fui::Rect{static_cast<int16_t>(full.width - kNotebookWidth),
                                      static_cast<int16_t>(frame.title.y + kRuleWidth), kNotebookWidth,
                                      static_cast<int16_t>(frame.title.height - kRuleWidth)});
  }
  if (notebooksButton) {
    // The notebook shown, or "Notebooks" for All.
    const pim::PString& shown = PIM_SERVICE.currentNotebookName(currentApp);
    fui::ButtonProps notebooks;
    notebooks.label = shown.empty() ? tr(STR_PIM_NOTEBOOKS) : shown.c_str();
    notebooks.action = kActionFrame;
    notebooks.value = kValueNotebooks;
    notebooks.minTouchSize = pim::ui::kMinTouchSize;
    notebooks.borderEdges = fui::EdgesNone;
    notebooks.text.font = theme.fontBody;
    screen.button(notebooks, fui::Rect{static_cast<int16_t>(full.width - slotsWidth),
                                       static_cast<int16_t>(frame.title.y + kRuleWidth), kNotebookWidth,
                                       static_cast<int16_t>(frame.title.height - kRuleWidth)});
  }

  // Action bar: Back in the left quarter (unless showsBack() is false), then the screen's actions.
  ruleAbove(target, toRect(frame.actionBar));
  const pim::ui::ActionBarLayout bar = pim::ui::actionBarLayout(showsBack(), actionCount());
  if (bar.overflow) LOG_ERR("PIM", "%s: too many actions", title());
  fui::StyleSet actionStyles = fui::defaultButtonStyles();
  actionStyles.disabled = actionStyles.normal;  // greyOut() does the greying
  for (uint8_t i = 0; i < bar.slots; ++i) {
    const bool isBack = i < bar.firstAction;
    const auto index = static_cast<uint8_t>(i - bar.firstAction);
    fui::ButtonProps button;
    const int8_t arrow = isBack ? 0 : actionArrow(index);
    button.label = isBack ? tr(STR_PIM_BACK) : arrow != 0 ? "" : actionLabel(index);
    button.enabled = isBack ? backEnabled() : actionEnabled(index);
    button.styles = actionStyles;
    button.action = kActionFrame;
    button.value = static_cast<int16_t>(isBack ? kValueBack : kValueFirstAction + index);
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.radius = 6;
    button.text.font = theme.fontBody;
    button.text.align = fui::TextAlign::Center;
    const fui::Rect slot = toRect(pim::ui::actionBarSlot(frame, bar, i));
    screen.button(button,
                  fui::Rect{static_cast<int16_t>(slot.x + kActionInset), static_cast<int16_t>(slot.y + kActionInset),
                            static_cast<int16_t>(slot.width - 2 * kActionInset),
                            static_cast<int16_t>(slot.height - 2 * kActionInset)});
    if (arrow != 0) {  // a filled triangle pointing left or right; solid grey when off
      constexpr int16_t kHalf = 12;
      const auto cx = static_cast<int16_t>(slot.x + slot.width / 2);
      const auto cy = static_cast<int16_t>(slot.y + slot.height / 2);
      const auto tip = static_cast<int16_t>(cx + arrow * kHalf);
      const auto base = static_cast<int16_t>(cx - arrow * kHalf);
      target.triangle(fui::Point{tip, cy}, fui::Point{base, static_cast<int16_t>(cy - kHalf)},
                      fui::Point{base, static_cast<int16_t>(cy + kHalf)},
                      fui::Paint::solid(button.enabled ? fui::Color::Black : fui::Color::LightGray));
    }
    if (!button.enabled) {  // below the bar's top rule, which stays solid
      greyOut(fui::Rect{slot.x, static_cast<int16_t>(slot.y + kRuleWidth), slot.width,
                        static_cast<int16_t>(slot.height - kRuleWidth)});
    }
  }

  // App strip: the current app is shown inverted.
  ruleAbove(target, toRect(frame.appStrip));
  fui::StyleSet slotStyles;
  slotStyles.explicitlySet = true;
  slotStyles.selected.background = fui::Paint::solid(fui::Color::Black);
  slotStyles.selected.foreground = fui::Paint::solid(fui::Color::White);
  slotStyles.active = slotStyles.selected;  // pressed
  pim::ui::FrameRect stripSlots[pim::ui::kAppSlotCount];
  pim_bar::appStripSlots(target, theme.fontSmall, frame.appStrip, stripSlots);
  for (uint8_t i = 0; appStripLive() && i < pim::ui::kAppSlotCount; ++i) {
    const auto slot = static_cast<AppSlot>(i);
    fui::ButtonProps button;
    button.label = pim_bar::appSlotLabel(slot);
    button.action = kActionFrame;
    button.value = static_cast<int16_t>(kValueFirstAppSlot + i);
    button.state = slot == currentApp && highlightsAppSlot() ? fui::StateSelected : fui::StateNormal;
    button.styles = slotStyles;
    button.borderEdges = fui::EdgesNone;
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.text.font = theme.fontSmall;  // equal slots when too long: then labels end in "..."
    button.text.align = fui::TextAlign::Center;
    const fui::Rect rect = toRect(stripSlots[i]);
    screen.button(button, fui::Rect{rect.x, static_cast<int16_t>(rect.y + kRuleWidth), rect.width,
                                    static_cast<int16_t>(rect.height - kRuleWidth)});
  }

  // Content last, so the frame's taps are registered even if the content
  // fills the interaction table. The layout area is narrowed too, so SDK
  // lists and centred text stay inside the content band.
  const fui::Rect content = toRect(frame.content);
  screen.setContentMarginFromScreen(
      fui::Insets{content.y, 0, static_cast<int16_t>(full.height - content.y - content.height), 0});
  buildContent(screen, content);
  ruleAbove(target, content);  // after the content, so a filled first row can't cover it
}

void PimScreen::greyOut(const fui::Rect rect) const {
  for (int16_t y = rect.y; y < rect.bottom(); ++y) {
    for (int16_t x = static_cast<int16_t>(rect.x + (y & 1)); x < rect.right(); x += 2) renderer.drawPixel(x, y, false);
  }
}

void PimScreen::buildStatusStrip(UiScreen& screen, const fui::Rect strip) {
  const uint8_t items = static_cast<uint8_t>(pim::ui::kStripDate | pim::ui::kStripTime | pim::ui::kStripBattery |
                                             (showsStatusMarks() ? pim::ui::kStripMarks : 0));
  buildingStripKey = pim_strip::draw(screen.target(), screen.device(), strip, items);
}

void PimScreen::onFrameEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<PimScreen*>(user);
  const int16_t value = event.value;
  if (value == kValueNotebook) {
    self->onNotebookPicker();
  } else if (value == kValueNotebooks) {
    self->openNotebookPicker();
  } else if (value == kValueTitle) {
    self->app.clearTapFlash();
    self->onTitleTap();
  } else if (value == kValueBack) {
    if (self->showsBack() && self->backEnabled()) self->goBack();
  } else if (value >= kValueFirstAppSlot && value < kValueFirstAppSlot + pim::ui::kAppSlotCount) {
    self->app.clearTapFlash();  // the tap leaves this screen
    self->onAppSlot(static_cast<AppSlot>(value - kValueFirstAppSlot));
  } else if (value >= kValueFirstAction && value < kValueFirstAction + pim::ui::kMaxActions &&
             value - kValueFirstAction < self->actionCount() &&
             self->actionEnabled(static_cast<uint8_t>(value - kValueFirstAction))) {
    self->onAction(static_cast<uint8_t>(value - kValueFirstAction));
  }
}

#endif  // CROSSPDA_PIM
