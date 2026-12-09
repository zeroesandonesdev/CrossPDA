#if CROSSPDA_PIM

#include "EventViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimEventEdit.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "CrossPointSettings.h"
#include "PimNavigation.h"
#include "PimService.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kSide = 16;
constexpr int16_t kTop = 12;
constexpr int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif
constexpr int16_t kGap = 8;
constexpr size_t kLocationMax = 80;  // bytes typed

bool clock24h() { return SETTINGS.clockFormat != 1; }

uint32_t today() {
  uint32_t date = 0;
  uint32_t seconds = 0;
  return PIM_SERVICE.localNow(date, seconds) ? date : 0;
}

}  // namespace

EventViewScreen::EventViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                                 const pim::ui::AppSlot app, const uint32_t date)
    : PimRecordScreen("PimEventView", renderer, mappedInput, app, item), occurrence(date) {}

const char* EventViewScreen::title() const { return tr(STR_PIM_CALENDAR); }

void EventViewScreen::onEnterScreen() {
  app.on(kTitleAction, &EventViewScreen::onEvent, this);
  registerLinked();
  load();
}

void EventViewScreen::load() {
  pim::Item event;
  const bool ok = PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, event) && !event.trashedAt &&
                  (event.roles & pim::kRoleEvent);
  const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
  const pim::ui::DateNames& names = pim::ui::kEnglishDateNames;
  char day[sizeof(dayText)] = "";
  char time[sizeof(timeText)] = "";
  char due[sizeof(dueText)] = "";
  const char* repeats = "";
  if (ok) {
    // A repeating event shows the occurrence opened.
    shownDate = occurrence != 0 && !event.repeatRule.empty() ? occurrence : event.startDate;
    if (pim::ui::occurrenceEnd(event, shownDate) == shownDate) {
      pim::ui::formatDate(day, sizeof(day), shownDate, pim::ui::DateStyle::Long, order, names);
    }
    pim::ui::formatEventTime(time, sizeof(time), event, shownDate, order, clock24h(), names, tr(STR_PIM_ALL_DAY));
    repeat = pim::ui::eventRepeat(event);
    if (repeat != pim::ui::RepeatChoice::None) repeats = repeatLabel(repeat);
    if ((event.roles & pim::kRoleTask) && event.dueDate) {
      char date[pim::ui::kDateTextSize];
      pim::ui::formatDate(date, sizeof(date), *event.dueDate, pim::ui::DateStyle::Short, order, names);
      snprintf(due, sizeof(due), tr(STR_PIM_DUE_FORMAT), date);
    }
    timed = !event.allDay && event.startTime.has_value();
    startTime = timed ? *event.startTime : 0;
    endTime = timed ? (event.endTime ? *event.endTime : startTime) : 0;
  }
  notebook = event.notebook;
  loadLinked();
  {
    RenderLock lock;
    found = ok;
    eventTitle.swap(event.title);
    eventBody.swap(event.body);
    locationText.swap(event.location);
    std::copy(day, day + sizeof(day), dayText);
    std::copy(time, time + sizeof(time), timeText);
    std::copy(due, due + sizeof(due), dueText);
    repeatText = repeats;
    drawn = false;
  }
  requestUpdate();
}

// Spec "Record action bar": from a note's app a note, otherwise an
// appointment on this event's day, in its notebook.
void EventViewScreen::onNew() {
  if (!PIM_SERVICE.isOpen() || !found) return;
  const pim::RecordId into = pim::ui::newItemNotebook(notebook, PIM_SERVICE.store());
  if (appSlot() == pim::ui::AppSlot::Notes) {
    newNote(into);
    return;
  }
  newAppointment(shownDate, into);
}

void EventViewScreen::onDetails() {
  if (!found) return;
  static constexpr EditPart kParts[] = {EditPart::Title,  EditPart::Date,     EditPart::Time,
                                        EditPart::Repeat, EditPart::Location, EditPart::AddNote};
  const char* options[6];
  for (int i = 0; i < 6; ++i) options[i] = partLabel(kParts[i]);
  showOptions(tr(STR_DETAILS), options, 6, 0, [this](const int choice) {
    if (choice >= 0 && choice < 6) edit(kParts[choice]);
  });
}

const char* EventViewScreen::partLabel(const EditPart part) {
  switch (part) {
    case EditPart::Title:
      return tr(STR_PIM_TITLE);
    case EditPart::Date:
      return tr(STR_PIM_DATE);
    case EditPart::Time:
      return tr(STR_PIM_TIME);
    case EditPart::Repeat:
      return tr(STR_PIM_REPEAT);
    case EditPart::Location:
      return tr(STR_PIM_LOCATION);
    case EditPart::AddNote:
      return tr(STR_PIM_ADD_NOTE);
  }
  return "";
}

void EventViewScreen::edit(const EditPart part) {
  switch (part) {
    case EditPart::Title:
      editTitle(eventTitle);
      return;
    case EditPart::Date:
      editDate();
      return;
    case EditPart::Time:
      editTime();
      return;
    case EditPart::Location:
      editLocation();
      return;
    case EditPart::AddNote:
      addNote();
      return;
    case EditPart::Repeat:
      pickRepeat(repeat, [this](const pim::ui::RepeatChoice picked) {
        const uint32_t now = today();
        saveChange([picked, now](pim::Item& event) {
          if (!pim::ui::setEventRepeat(event, picked)) return false;
          // Also a task: count it from today, as the task view does.
          if (event.roles & pim::kRoleTask) pim::ui::restartRepeat(event, now);
          return true;
        });
      });
      return;
  }
}

// As a task's due date: Today, Tomorrow, In a week or a typed date. Moves
// the whole event, keeping how many days it spans.
void EventViewScreen::editDate() {
  const char* options[] = {tr(STR_PIM_TODAY), tr(STR_PIM_TOMORROW), tr(STR_PIM_IN_A_WEEK), tr(STR_PIM_OTHER_DATE)};
  showOptions(tr(STR_PIM_DATE), options, 4, 0, [this](const int choice) {
    if (choice == 3) {
      typeStartDate();
      return;
    }
    static constexpr pim::ui::QuickDue kQuick[] = {pim::ui::QuickDue::Today, pim::ui::QuickDue::Tomorrow,
                                                   pim::ui::QuickDue::InAWeek};
    if (choice < 0 || choice > 2) return;
    const uint32_t date = pim::ui::quickDueDate(kQuick[choice], today());
    if (date != 0) moveTo(date);  // 0: today is unknown
  });
}

void EventViewScreen::typeStartDate() {
  typeDate(tr(STR_PIM_DATE), shownDate, [this](const uint32_t date) { moveTo(date); });
}

void EventViewScreen::moveTo(const uint32_t date) {
  occurrence = 0;  // the old occurrence may no longer be one
  saveChange([date](pim::Item& event) {
    pim::ui::setEventDate(event, date);
    return true;
  });
}

// All day, the start (keeping the length) or the end, each with the
// hour-then-minutes picker.
void EventViewScreen::editTime() {
  char start[pim::ui::kDateTextSize] = "";
  char end[pim::ui::kDateTextSize] = "";
  char startLabel[pim::ui::kDateTextSize + 16];
  char endLabel[pim::ui::kDateTextSize + 16];
  if (timed) {
    pim::ui::formatTime(start, sizeof(start), startTime, clock24h(), pim::ui::kEnglishDateNames);
    pim::ui::formatTime(end, sizeof(end), endTime, clock24h(), pim::ui::kEnglishDateNames);
  } else {
    snprintf(start, sizeof(start), "-");
  }
  snprintf(startLabel, sizeof(startLabel), tr(STR_PIM_START_FORMAT), start);
  snprintf(endLabel, sizeof(endLabel), tr(STR_PIM_END_FORMAT), end);
  const char* options[] = {tr(STR_PIM_ALL_DAY), startLabel, endLabel};
  showOptions(tr(STR_PIM_TIME), options, timed ? 3 : 2, timed ? 1 : 0, [this](const int choice) {
    if (choice == 0) {
      saveChange([](pim::Item& event) {
        pim::ui::setAllDay(event);
        return true;
      });
    } else if (choice == 1) {
      const auto from = static_cast<uint16_t>(timed ? startTime : PIM_SERVICE.settings().calendar.dayStartHour * 60);
      pickTime(tr(STR_PIM_STARTS_AT), from, [this](const uint16_t at) {
        saveChange([at](pim::Item& event) {
          pim::ui::setEventStart(event, at);
          return true;
        });
      });
    } else if (choice == 2) {
      pickTime(tr(STR_PIM_ENDS_AT), endTime, [this](const uint16_t at) {
        bool refused = false;
        saveChange([at, &refused](pim::Item& event) {
          refused = !pim::ui::setEventEnd(event, at);
          return !refused;
        });
        if (refused) showMessage(tr(STR_PIM_TIME), tr(STR_PIM_END_AFTER_START));
      });
    }
  });
}

void EventViewScreen::editLocation() {
  std::string start(locationText.c_str(), locationText.size());
  const size_t limit = std::max(kLocationMax, start.size());
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_PIM_LOCATION),
                                                           std::move(start), limit, InputType::Text);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: location keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    const std::string text = std::get<KeyboardResult>(result.data).text;
    saveChange([&text](pim::Item& event) {
      // Empty clears it.
      if (!pim::ui::titleFromTyping(text.c_str(), text.size(), event.location)) event.location.clear();
      return true;
    });
  });
}

void EventViewScreen::onEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<EventViewScreen*>(user);
  if (!self->drawn || !self->found) return;
  if (event.action == kTitleAction) self->editTitle(self->eventTitle);
}

void EventViewScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  auto& target = screen.target();
  if (!found) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    target.text(content, tr(STR_PIM_EVENT_GONE), style);
    return;
  }
  const fui::TextStyle body = screen.theme().bodyText;
  const fui::TextStyle small = screen.theme().smallText;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t smallHeight = target.lineHeight(small.font);
  const auto headingHeight = static_cast<int16_t>(renderer.getLineHeight(kTitleFont));
  const auto left = static_cast<int16_t>(content.x + kSide);
  const auto width = static_cast<int16_t>(content.width - 2 * kSide);
  auto y = static_cast<int16_t>(content.y + kTop);

  const char* shownTitle = eventTitle.empty() ? tr(STR_PIM_UNTITLED) : eventTitle.c_str();
  screen.frame().hit(fui::Rect{content.x, y, content.width, headingHeight}, kTitleAction, 0, fui::InputTouch);
  renderer.drawText(kTitleFont, left, y,
                    renderer.truncatedText(kTitleFont, shownTitle, width, EpdFontFamily::BOLD).c_str(), true,
                    EpdFontFamily::BOLD);
  y = static_cast<int16_t>(y + headingHeight + kGap);

  const char* lines[] = {dayText, timeText, repeatText, locationText.c_str(), dueText};
  for (const char* line : lines) {
    if (!line[0]) continue;
    target.text(fui::Rect{left, y, width, bodyHeight}, line, body);
    y = static_cast<int16_t>(y + bodyHeight + kGap);
  }

  // The event's notes, up to three lines, then its linked items.
  if (!eventBody.empty()) {
    fui::TextStyle notes = small;
    notes.maxLines = 3;
    target.text(fui::Rect{left, y, width, static_cast<int16_t>(smallHeight * 3)}, eventBody.c_str(), notes);
    y = static_cast<int16_t>(y + smallHeight * 3 + kGap);
  }
  const int16_t linkedRows = linkedHeight();
  if (linkedRows > 0) drawLinked(screen, fui::Rect{content.x, y, content.width, linkedRows});
}

#endif  // CROSSPDA_PIM
