#include "PimScreen.h"

#if CROSSPDA_PIM

#include <FreeInkUIIcon.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimContacts.h>
#include <PimDateFormat.h>
#include <PimEventEdit.h>
#include <PimNoteEdit.h>
#include <PimStatusStrip.h>
#include <PimTemplates.h>
#include <PimTrash.h>

#include <algorithm>
#include <array>
#include <climits>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "CrossPointSettings.h"
#include "NotebookPickerScreen.h"
#include "PimDeviceTime.h"
#include "PimEditorActivity.h"
#include "PimNavigation.h"
#include "PimRecordScreen.h"
#include "PimService.h"
#include "PimStatusIcons.h"
#include "PimTextRender.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"

namespace fui = freeink::ui;
using pim::ui::AppSlot;

namespace {

// One handler for the whole frame, so subclasses keep five of the six.
constexpr fui::ActionId kActionFrame = 1;
constexpr int16_t kValueNotebook = 0;
constexpr int16_t kValueBack = 1;
constexpr int16_t kValueFirstAction = 10;
constexpr int16_t kValueFirstAppSlot = 20;

constexpr int16_t kTitleTabTop = 8;
constexpr int16_t kTitleTabPadding = 16;
constexpr int16_t kNotebookWidth = 160;
constexpr int16_t kActionInset = 4;
constexpr uint8_t kRuleWidth = 2;
constexpr int16_t kStripPadding = 8;
constexpr int16_t kStripGap = 8;
constexpr int16_t kMarkSize = 20;
constexpr int16_t kBatteryGlyphWidth = 16;
constexpr int16_t kBatteryNubWidth = 2;  // batteryIndicator's terminal
constexpr unsigned long kStripCheckMs = 1000;

// In pim::ui::StatusMark order.
const freeink::Icon* const kMarkIcons[] = {&icon_pim_alarm_20, &icon_pim_sync_20, &icon_pim_sync_failed_20,
                                           &icon_pim_offline_20, &icon_pim_private_20};
static_assert(sizeof(kMarkIcons) / sizeof(kMarkIcons[0]) == pim::ui::kStatusMarkCount, "one icon per status mark");

fui::Rect toRect(const pim::ui::FrameRect& r) { return fui::Rect{r.x, r.y, r.width, r.height}; }

const char* appSlotLabel(AppSlot slot) {
  switch (slot) {
    case AppSlot::Home:
      return tr(STR_PIM_HOME);  // the organiser's own key, not STR_HOME_SHORTCUT
    case AppSlot::Calendar:
      return tr(STR_PIM_CALENDAR);
    case AppSlot::Contacts:
      return tr(STR_PIM_CONTACTS);
    case AppSlot::Tasks:
      return tr(STR_PIM_TASKS);
    case AppSlot::Notes:
      return tr(STR_PIM_NOTES);
  }
  return "";
}

// A ruled line across the top edge of `rect`.
void ruleAbove(fui::DrawTarget& target, const fui::Rect& rect) {
  target.fill(fui::Rect{rect.x, rect.y, rect.width, kRuleWidth}, fui::Paint::solid(fui::Color::Black));
}

// Without a trusted clock the completion time is left out, not saved as 0.
void markDone(pim::Item& item, const bool done) {
  const int64_t now = PIM_SERVICE.nowMs();
  pim::setDone(item, done, now);
  if (now == 0) item.completedAt.reset();
}

}  // namespace

PimScreen::PimScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput, AppSlot app)
    : Activity(std::move(name), renderer, mappedInput), UiAppHost(renderer), currentApp(app) {}

void PimScreen::onEnter() {
  Activity::onEnter();
  // Read here: the history changes on the loop task, and only while the
  // screen is replaced.
  historyBehind = PIM_SERVICE.history().size() > 1;
  resetUi();
  app.on(kActionFrame, &PimScreen::onFrameEvent, this);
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

void PimScreen::checkClockDue() {
  if (!PIM_SERVICE.isOpen()) return;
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
  char message[pim::ui::kAlarmLabelMax + pim::ui::kDateTextSize + 4];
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
  char message[48];
  std::snprintf(message, sizeof(message), "%s  (%s)", duration, at);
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
  char message[pim::ui::kAlarmLabelMax + pim::ui::kDateTextSize + 4];
  pim::ui::formatTime(message, sizeof(message), alarm.minute, SETTINGS.clockFormat != 1, pim::ui::kEnglishDateNames);
  if (!alarm.label.empty()) {
    const size_t used = std::strlen(message);
    std::snprintf(message + used, sizeof(message) - used, "  %s", alarm.label.c_str());
  }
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
    if (!popup) popup = std::make_unique<OptionPopup>();
    popup->show(title, labels, count, current, std::move(onSelect));
  }
  requestUpdate();
}

OptionPopup& PimScreen::choicePopup() {
  if (!popup) popup = std::make_unique<OptionPopup>();
  return *popup;
}

void PimScreen::newNote(const pim::RecordId& notebook, const pim::RecordId& attachTo) {
  if (!PIM_SERVICE.isOpen()) return;
  // The note editor; its first line becomes the title.
  auto editor = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_NEW_NOTE), "",
                                                     PimEditorActivity::Mode::Body);
  if (!editor) {
    LOG_ERR("PIM", "OOM: new note editor");
    return;
  }
  app.clearTapFlash();
  const AppSlot slot = pim::isZeroId(attachTo) ? AppSlot::Notes : appSlot();
  startActivityForResult(std::move(editor), [this, notebook, attachTo, slot](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::Item note;
    note.roles = pim::kRoleNote;
    note.notebook = notebook;
    pim::ui::noteFromEditor(text.c_str(), text.size(), note.title, note.body);
    if (note.title.empty()) return;  // nothing typed
    pim::PimStore& store = PIM_SERVICE.store();
    if (!store.createItem(note)) {
      LOG_ERR("PIM", "Note not created: %u", static_cast<unsigned>(store.lastError()));
      return;
    }
    // If the item went meanwhile, the note is kept on its own.
    if (!pim::isZeroId(attachTo) && !store.attach(attachTo, note.id)) LOG_ERR("PIM", "Note not attached");
    PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenNoteView, slot, note.id);
  });
}

pim::PVector<pim::RecordId> PimScreen::offeredTemplates(const uint8_t role) {
  if (!PIM_SERVICE.isOpen()) return {};
  return pim::ui::templatesFor(PIM_SERVICE.store(), PIM_SERVICE.settings().items.templatesNotebook, role,
                               kMaxTemplates);
}

void PimScreen::templateLabels(const pim::PVector<pim::RecordId>& templates, const char** out) {
  for (size_t i = 0; i < templates.size(); ++i) {
    const pim::ItemSummary* summary = PIM_SERVICE.store().summary(templates[i]);
    out[i] = summary && !summary->title.empty() ? summary->title.c_str() : tr(STR_PIM_UNTITLED);
  }
}

void PimScreen::offerTemplates(const uint8_t role, const char* newLabel, const pim::ui::TemplateUse& use,
                               std::function<void()> plain, std::function<void(const pim::RecordId&)> onMade) {
  pim::PVector<pim::RecordId> found = offeredTemplates(role);
  if (found.empty()) {
    plain();
    return;
  }
  const char* labels[kMaxTemplates + 1];
  labels[0] = newLabel;
  templateLabels(found, labels + 1);
  showOptions(tr(STR_PIM_NEW), labels, static_cast<int>(found.size() + 1), 0,
              [this, role, use, found = std::move(found), plain = std::move(plain),
               onMade = std::move(onMade)](const int choice) {
                if (choice == 0) plain();
                if (choice > 0 && static_cast<size_t>(choice) <= found.size()) {
                  useTemplate(found[choice - 1], role, use, onMade);
                }
              });
}

void PimScreen::useTemplate(const pim::RecordId& templateId, const uint8_t role, pim::ui::TemplateUse use,
                            std::function<void(const pim::RecordId&)> onMade) {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::ItemSummary* summary = PIM_SERVICE.store().summary(templateId);
  if (!summary) return;
  const AppSlot slot = appSlot();
  const auto make = [this, templateId, role, slot, onMade](const pim::ui::TemplateUse& chosen) {
    if (!PIM_SERVICE.isOpen()) return;
    pim::RecordId made;
    if (!pim::ui::newFromTemplate(PIM_SERVICE.store(), templateId, chosen, made)) {
      LOG_ERR("PIM", "Not created from template: %u", static_cast<unsigned>(PIM_SERVICE.store().lastError()));
      showMessage(tr(STR_PIM_NEW), tr(STR_PIM_NOT_SAVED));
      return;
    }
    if (onMade) onMade(made);
    PimNavigation::openItem(renderer, mappedInput, PimRecordScreen::viewOf(role), slot, made, chosen.date);
  };
  if (!(summary->roles & pim::kRoleEvent)) {
    make(use);
    return;
  }
  // Dates are not copied (spec): ask them as "Schedule it" does.
  uint32_t today = 0;
  uint32_t seconds = 0;
  const uint32_t shown = use.date != 0 ? use.date : (PIM_SERVICE.localNow(today, seconds) ? today : 0);
  const bool allDay = summary->is(pim::ItemSummary::kAllDay);
  const uint16_t start = summary->startTime != pim::ItemSummary::kNoTime
                             ? summary->startTime
                             : static_cast<uint16_t>(PIM_SERVICE.settings().calendar.dayStartHour * 60);
  typeDate(tr(STR_PIM_DATE), shown, [this, use, allDay, start, make](const uint32_t picked) mutable {
    use.date = picked;
    if (allDay) {
      make(use);
      return;
    }
    pickTime(tr(STR_PIM_STARTS_AT), start, [use, make](const uint16_t time) mutable {
      use.start = time;
      make(use);
    });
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

void PimScreen::askSearchText(const pim::PString& start, std::function<void(const pim::PString&)> onQuery) {
  if (!PIM_SERVICE.isOpen()) return;
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(
      renderer, mappedInput, tr(STR_SEARCH), std::string(start.c_str(), start.size()), kSearchMax, InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: search keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [onQuery = std::move(onQuery)](const ActivityResult& result) {
    if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    if (text.find_first_not_of(" \t") == std::string::npos) return;  // nothing typed
    onQuery(pim::PString(text.c_str(), text.size()));
  });
}

void PimScreen::startSearch(const uint8_t firstRole, const bool again) {
  const AppSlot slot = appSlot();
  askSearchText(again ? PIM_SERVICE.searchQuery() : pim::PString(),
                [this, firstRole, again, slot](const pim::PString& query) {
                  PIM_SERVICE.searchQuery() = query;
                  PIM_SERVICE.searchFirstRole() = firstRole;
                  PimNavigation::openSearch(renderer, mappedInput, slot, again);
                });
}

void PimScreen::newTask(const pim::RecordId& notebook, const pim::RecordId& parent, const pim::RecordId& attachTo) {
  if (!PIM_SERVICE.isOpen()) return;
  const bool subtask = !pim::isZeroId(parent);
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput,
                                                       subtask ? tr(STR_PIM_NEW_SUBTASK) : tr(STR_PIM_NEW_TASK), "",
                                                       PimEditorActivity::Mode::Title, pim::ui::kTitleEditMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: new task keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(
      std::move(keyboard), [this, notebook, parent, subtask, attachTo](const ActivityResult& result) {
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
        if (!pim::isZeroId(attachTo) && !store.attach(attachTo, task.id)) LOG_ERR("PIM", "Task not attached");
        PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenTaskView, appSlot(), task.id);
      });
}

namespace {
constexpr size_t kNameMax = 60;  // bytes typed for a name
}  // namespace

void PimScreen::newContact(const pim::RecordId& notebook, std::function<void(const pim::RecordId&)> onCreated) {
  if (!PIM_SERVICE.isOpen()) return;
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_FIRST_NAME), "",
                                                       PimEditorActivity::Mode::Title, kNameMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: contact keyboard");
    return;
  }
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
        startActivityForResult(std::move(last), [notebook, first = std::move(first),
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
          onCreated(contact.id);
        });
      });
}

void PimScreen::typeDate(const char* title, const uint32_t shown, std::function<void(uint32_t)> onDate) {
  const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
  char start[pim::ui::kDateTextSize] = "";
  if (shown != 0) {
    pim::ui::formatDate(start, sizeof(start), shown, pim::ui::DateStyle::Numeric, order, pim::ui::kEnglishDateNames);
  }
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, title, start, 20, InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: date keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard),
                         [this, title, shown, order, onDate = std::move(onDate)](const ActivityResult& result) {
                           if (result.isCancelled) return;
                           const std::string& text = std::get<KeyboardResult>(result.data).text;
                           uint32_t today = 0;
                           uint32_t seconds = 0;
                           if (!PIM_SERVICE.localNow(today, seconds)) today = shown;
                           uint32_t date = 0;
                           if (!pim::ui::parseTypedDate(text.c_str(), text.size(), order, today, date)) {
                             char message[80];
                             snprintf(message, sizeof(message), tr(STR_PIM_NOT_A_DATE_FORMAT), text.c_str());
                             showMessage(title, message);
                             return;
                           }
                           onDate(date);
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
                               const pim::RecordId& attachTo) {
  if (!PIM_SERVICE.isOpen() || date == 0) return;
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_NEW_APPOINTMENT), "",
                                                       PimEditorActivity::Mode::Title, pim::ui::kTitleEditMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: new appointment keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, date, notebook, start, attachTo](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::PString title;
    if (!pim::ui::titleFromTyping(text.c_str(), text.size(), title)) return;  // nothing typed
    const auto create = [this, date, notebook, title, attachTo](const uint16_t at) {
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
      if (!pim::isZeroId(attachTo) && !store.attach(attachTo, event.id)) LOG_ERR("PIM", "Event not attached");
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

void PimScreen::showMessage(const char* title, const char* message) {
  app.clearTapFlash();
  const char* options[] = {tr(STR_OK_BUTTON)};
  {
    RenderLock lock;  // render() reads the popup's strings
    if (!popup) popup = std::make_unique<OptionPopup>();
    popup->showMessage(title, message, options, 1, 0, [](int) {});
  }
  requestUpdate();
}

void PimScreen::confirmAction(const char* title, const char* message, const char* confirmLabel,
                              std::function<void()> onConfirm, const char* cancelLabel) {
  app.clearTapFlash();
  const char* options[] = {cancelLabel ? cancelLabel : tr(STR_CANCEL), confirmLabel};
  {
    RenderLock lock;  // render() reads the popup's strings
    if (!popup) popup = std::make_unique<OptionPopup>();
    popup->showMessage(title, message, options, 2, 0, [onConfirm = std::move(onConfirm)](const int choice) {
      if (choice == 1) onConfirm();
    });
  }
  requestUpdate();
}

void PimScreen::loop() {
  checkStrip();
  checkClockDue();
  if (popup && popup->handleInput(mappedInput, [this] { requestUpdate(); })) return;
  const auto route = routeTouch(mappedInput, usesLongPress());
  if (route.routed && app.invalidated()) requestUpdate();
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
  PimNavigation::back(renderer, mappedInput);
}

bool PimScreen::backEnabled() const { return historyBehind; }

pim::ui::ButtonAction PimScreen::pressedButtonAction() {
  using pim::ui::PimButton;
  using pim::ui::Press;
  using Button = MappedInputManager::Button;
  // The X4 Pro's Left and Right keys are the side pair Up and Down, which the
  // reader's front-button remapping doesn't touch.
  PimButton button;
  Press press;
  if (mappedInput.wasOrganiserHomeTapped() || mappedInput.wasOrganiserHomeHeld()) {
    button = PimButton::Home;
    press = mappedInput.wasOrganiserHomeHeld() ? Press::Hold : Press::Tap;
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
  return pim::ui::buttonAction(settings.navigation, settings.home.home, button, press);
}

void PimScreen::runButtonAction(const pim::ui::ButtonAction action) {
  using pim::ui::ButtonAction;
  LOG_DBG("PIM", "Button action %u", static_cast<unsigned>(action));
  if (onButtonAction(action)) return;
  switch (action) {
    case ButtonAction::Today:
    case ButtonAction::Launcher: {
      // Today handles Today itself (back to its Now page).
      const pim::ui::HomeScreen which =
          action == ButtonAction::Today ? pim::ui::HomeScreen::Today : pim::ui::HomeScreen::Launcher;
      if (isHomeActivity() && which == PIM_SERVICE.settings().home.home) return;
      app.clearTapFlash();
      PimNavigation::openHomeScreen(renderer, mappedInput, which);
      return;
    }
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
    case ButtonAction::QuickNote:
      if (PIM_SERVICE.isOpen()) newNote(PIM_SERVICE.store().defaultNotebook());
      return;
    case ButtonAction::ContinueReading: {
      app.clearTapFlash();
      std::string path;
      std::string title;
      if (bookBeingRead(path, title)) {
        activityManager.goToReader(path);
      } else {
        activityManager.goToLibrary();
      }
      return;
    }
    case ButtonAction::Library:
      app.clearTapFlash();
      activityManager.goToLibrary();
      return;
    case ButtonAction::Search:
      startSearch(searchRoleOf(appSlot()));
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
  const bool tick = stripTick.exchange(false);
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
}

uint32_t PimScreen::currentStripKey() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  const uint8_t marks = PIM_SERVICE.statusMarks();
  return PIM_SERVICE.localNow(date, seconds) ? pim::ui::statusStripKey(date, seconds, marks)
                                             : pim::ui::statusStripKey(0, 0, marks);
}

const char* PimScreen::pickerLabel() const {
  const pim::PString& name = PIM_SERVICE.currentNotebookName(currentApp);
  return name.empty() ? tr(STR_PIM_ALL) : name.c_str();
}

void PimScreen::onNotebookPicker() {
  app.clearTapFlash();
  startActivityForResult(std::make_unique<NotebookPickerScreen>(renderer, mappedInput, currentApp),
                         [this](const ActivityResult&) { onNotebookChanged(); });
}

void PimScreen::onAppSlot(AppSlot slot) {
  if (slot == AppSlot::Home && isHomeActivity()) return;  // already home: no redraw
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
  const int16_t tabWidth =
      static_cast<int16_t>(target.measureText(titleText.font, titleLabel, titleText).width + 2 * kTitleTabPadding);
  const fui::Rect tab{0, static_cast<int16_t>(frame.title.y + kTitleTabTop),
                      std::min<int16_t>(tabWidth, static_cast<int16_t>(full.width - kNotebookWidth)),
                      static_cast<int16_t>(frame.title.height - kTitleTabTop)};
  target.fill(tab, fui::Paint::solid(fui::Color::Black), 8, fui::CornerTopRight);
  target.text(fui::Rect{static_cast<int16_t>(tab.x + kTitleTabPadding), tab.y,
                        static_cast<int16_t>(tab.width - 2 * kTitleTabPadding), tab.height},
              titleLabel, titleText);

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

  // Action bar: Back, then up to three of the screen's actions, equal widths.
  ruleAbove(target, toRect(frame.actionBar));
  if (actionCount() > kMaxScreenActions) LOG_ERR("PIM", "%s: too many actions", title());
  const uint8_t actions = static_cast<uint8_t>(1 + std::min<uint8_t>(actionCount(), kMaxScreenActions));
  fui::StyleSet actionStyles = fui::defaultButtonStyles();
  actionStyles.disabled = actionStyles.normal;  // greyOut() does the greying
  for (uint8_t i = 0; i < actions; ++i) {
    fui::ButtonProps button;
    button.label = i == 0 ? tr(STR_PIM_BACK) : actionLabel(static_cast<uint8_t>(i - 1));
    button.enabled = i == 0 ? backEnabled() : actionEnabled(static_cast<uint8_t>(i - 1));
    button.styles = actionStyles;
    button.action = kActionFrame;
    button.value = static_cast<int16_t>(i == 0 ? kValueBack : kValueFirstAction + i - 1);
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.radius = 6;
    button.text.font = theme.fontBody;
    button.text.align = fui::TextAlign::Center;
    const fui::Rect slot = toRect(pim::ui::actionSlot(frame, actions, i));
    screen.button(button,
                  fui::Rect{static_cast<int16_t>(slot.x + kActionInset), static_cast<int16_t>(slot.y + kActionInset),
                            static_cast<int16_t>(slot.width - 2 * kActionInset),
                            static_cast<int16_t>(slot.height - 2 * kActionInset)});
    if (!button.enabled) greyOut(slot);
  }

  // App strip: the current app is shown inverted.
  ruleAbove(target, toRect(frame.appStrip));
  fui::StyleSet slotStyles;
  slotStyles.explicitlySet = true;
  slotStyles.selected.background = fui::Paint::solid(fui::Color::Black);
  slotStyles.selected.foreground = fui::Paint::solid(fui::Color::White);
  slotStyles.active = slotStyles.selected;  // pressed
  for (uint8_t i = 0; appStripLive() && i < pim::ui::kAppSlotCount; ++i) {
    const auto slot = static_cast<AppSlot>(i);
    fui::ButtonProps button;
    button.label = appSlotLabel(slot);
    button.action = kActionFrame;
    button.value = static_cast<int16_t>(kValueFirstAppSlot + i);
    button.state = slot == currentApp ? fui::StateSelected : fui::StateNormal;
    button.styles = slotStyles;
    button.borderEdges = fui::EdgesNone;
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.text.font = theme.fontSmall;  // 96 px slots: longer translations end in "..."
    button.text.align = fui::TextAlign::Center;
    const fui::Rect rect = toRect(pim::ui::appSlot(frame, slot));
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

// Date on the left, time centred, battery on the right with the marks that
// apply to its left, always left to right.
void PimScreen::buildStatusStrip(UiScreen& screen, const fui::Rect strip) {
  fui::DrawTarget& target = screen.target();
  const fui::Rect inner = strip.inset(fui::Insets{0, kStripPadding, 0, kStripPadding});

  uint32_t date = 0;
  uint32_t seconds = 0;
  const bool clockSet = PIM_SERVICE.localNow(date, seconds);
  const uint8_t marks = PIM_SERVICE.statusMarks();
  buildingStripKey = clockSet ? pim::ui::statusStripKey(date, seconds, marks) : pim::ui::statusStripKey(0, 0, marks);

  fui::TextStyle text;
  text.font = fui::GfxRendererTarget::FONT_LABEL;  // as CrossPoint's header status
  int16_t timeRight = inner.x;
  if (clockSet) {
    // English day and month names; 12/24-hour follows SETTINGS.clockFormat.
    char dateText[pim::ui::kDateTextSize];
    pim::ui::formatDate(dateText, sizeof(dateText), date, pim::ui::DateStyle::Short,
                        PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames);
    text.align = fui::TextAlign::Left;
    target.text(inner, dateText, text);
    char timeText[pim::ui::kDateTextSize];
    pim::ui::formatTime(timeText, sizeof(timeText), static_cast<uint16_t>(seconds / 60), SETTINGS.clockFormat != 1,
                        pim::ui::kEnglishDateNames);
    text.align = fui::TextAlign::Center;
    target.text(strip, timeText, text);
    const int16_t timeWidth = target.measureText(text.font, timeText, text).width;
    timeRight = static_cast<int16_t>(strip.x + (strip.width + timeWidth) / 2);
  }

  fui::BatteryIndicatorProps battery;
  const uint16_t percent = powerManager.getBatteryPercentage();
  battery.percent = static_cast<uint8_t>(std::min<uint16_t>(percent, 100));
  battery.charging = gpio.isUsbConnected();
  char percentText[8];
  int16_t batteryWidth = static_cast<int16_t>(kBatteryGlyphWidth + kBatteryNubWidth);
  text.align = fui::TextAlign::Left;
  if (SETTINGS.hideBatteryPercentage != CrossPointSettings::HIDE_ALWAYS) {
    snprintf(percentText, sizeof(percentText), "%u%%", static_cast<unsigned>(battery.percent));
    battery.label = percentText;
    batteryWidth =
        static_cast<int16_t>(batteryWidth + battery.gap + target.measureText(text.font, percentText, text).width);
  }
  battery.text = text;
  battery.glyphWidth = kBatteryGlyphWidth;
  battery.glyphHeight = 12;
  const int16_t batteryX = static_cast<int16_t>(inner.right() - batteryWidth);
  fui::batteryIndicator(screen.frame(), fui::Rect{batteryX, inner.y, batteryWidth, inner.height}, battery);

  if (!showsStatusMarks()) return;
  int16_t x = batteryX;
  for (uint8_t i = pim::ui::kStatusMarkCount; i-- > 0;) {
    if (!(marks & pim::ui::markBit(static_cast<pim::ui::StatusMark>(i)))) continue;
    x = static_cast<int16_t>(x - kStripGap - kMarkSize);
    if (x < timeRight + kStripGap) break;  // never over the time
    const fui::Rect icon{x, static_cast<int16_t>(inner.y + (inner.height - kMarkSize) / 2), kMarkSize, kMarkSize};
    target.bitmap(icon, fui::bitmapFromIcon(*kMarkIcons[i]), fui::BitmapMode::Contain,
                  fui::Paint::solid(fui::Color::Black));
  }
}

void PimScreen::onFrameEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<PimScreen*>(user);
  const int16_t value = event.value;
  if (value == kValueNotebook) {
    self->onNotebookPicker();
  } else if (value == kValueBack) {
    if (self->backEnabled()) self->goBack();
  } else if (value >= kValueFirstAppSlot && value < kValueFirstAppSlot + pim::ui::kAppSlotCount) {
    self->app.clearTapFlash();  // the tap leaves this screen
    self->onAppSlot(static_cast<AppSlot>(value - kValueFirstAppSlot));
  } else if (value >= kValueFirstAction && value < kValueFirstAction + kMaxScreenActions &&
             value - kValueFirstAction < self->actionCount() &&
             self->actionEnabled(static_cast<uint8_t>(value - kValueFirstAction))) {
    self->onAction(static_cast<uint8_t>(value - kValueFirstAction));
  }
}

#endif  // CROSSPDA_PIM
