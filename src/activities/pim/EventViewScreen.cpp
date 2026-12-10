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
#include <iterator>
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

bool clock24h() { return SETTINGS.clockFormat != 1; }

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
    series = !event.repeatRule.empty();
    // A one-off event shows its start, so a later Repeat starts the series there.
    if (!series) occurrence = 0;
    shownDate = occurrence != 0 ? occurrence : event.startDate;
    shownIsOccurrence = false;
    if (series) {
      for (const pim::PimStore::Occurrence& o : PIM_SERVICE.store().eventOccurrences(shownDate, shownDate)) {
        if (o.item == item && o.date == shownDate) shownIsOccurrence = true;
      }
    }
    if (pim::ui::occurrenceEnd(event, shownDate) == shownDate) {
      pim::ui::formatDate(day, sizeof(day), shownDate, pim::ui::DateStyle::Long, order, names);
    }
    pim::ui::formatEventTime(time, sizeof(time), event, shownDate, order, clock24h(), names, tr(STR_PIM_ALL_DAY));
    const pim::ui::RepeatChoice repeat = pim::ui::eventRepeat(event);
    if (repeat != pim::ui::RepeatChoice::None) repeats = repeatLabel(repeat);
    if ((event.roles & pim::kRoleTask) && event.dueDate) {
      char date[pim::ui::kDateTextSize];
      pim::ui::formatDate(date, sizeof(date), *event.dueDate, pim::ui::DateStyle::Short, order, names);
      snprintf(due, sizeof(due), tr(STR_PIM_DUE_FORMAT), date);
    }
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
    offerTemplates(pim::kRoleNote, tr(STR_PIM_NEW_NOTE), {into}, [this, into] { newNote(into); });
    return;
  }
  offerTemplates(pim::kRoleEvent, tr(STR_PIM_NEW_APPOINTMENT), {into, pim::RecordId{}, shownDate},
                 [this, into] { newAppointment(shownDate, into); });
}

void EventViewScreen::onDetails() {
  if (!found) return;
  DetailsEntry own[kMaxDetails];
  size_t count = 0;
  own[count++] = {tr(STR_PIM_TITLE), kTitlePart};
  count += addRoleSettings(pim::kRoleEvent, own + count);
  own[count++] = {tr(STR_PIM_ADD_NOTE), kAddNotePart};
  showDetails(pim::kRoleEvent, own, count);
}

void EventViewScreen::editPart(const uint8_t part) {
  if (part == kTitlePart) {
    editTitle(eventTitle);
  } else if (part == kAddNotePart) {
    addNote();
  }
}

void EventViewScreen::moveEventTo(const uint32_t date) {
  if (date == shownDate) return;
  if (!series) {
    moveWholeEvent(shownDate, date);
    return;
  }
  askWhich(tr(STR_PIM_CHANGE_WHICH), [this, date](const bool all) {
    if (!all) {
      const int32_t days = pim::dayNumber(date) - pim::dayNumber(shownDate);
      saveOccurrence([days](pim::Item& event) {
        pim::ui::setEventDate(event, pim::addDays(event.startDate, days));
        return true;
      });
      return;
    }
    pim::Item event;
    if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().getItem(item, event)) return;
    occurrence = pim::ui::shiftDate(shownDate, pim::ui::seriesShift(event, shownDate, date));  // the same one, moved
    moveWholeEvent(shownDate, date);
  });
}

void EventViewScreen::askWhich(const char* title, std::function<void(bool all)> onChoice) {
  if (!shownIsOccurrence) {  // e.g. opened from a link on a date it no longer gives
    onChoice(true);
    return;
  }
  char day[pim::ui::kDateTextSize];
  pim::ui::formatDate(day, sizeof(day), shownDate, pim::ui::DateStyle::Short,
                      PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames);
  char only[pim::ui::kDateTextSize + 16];
  snprintf(only, sizeof(only), tr(STR_PIM_ONLY_FORMAT), day);
  const char* options[] = {only, tr(STR_PIM_ALL_DATES)};
  showOptions(title, options, 2, 0, [onChoice = std::move(onChoice)](const int choice) {
    if (choice == 0 || choice == 1) onChoice(choice == 1);
  });
}

void EventViewScreen::saveShown(std::function<bool(pim::Item&)> change) {
  if (!series) {
    saveItem(std::move(change));
    return;
  }
  askWhich(tr(STR_PIM_CHANGE_WHICH), [this, change = std::move(change)](const bool all) mutable {
    if (all) {
      saveItem(std::move(change));
    } else {
      saveOccurrence(change);
    }
  });
}

void EventViewScreen::saveOccurrence(const std::function<bool(pim::Item&)>& change) {
  if (!PIM_SERVICE.isOpen()) return;
  pim::PimStore& store = PIM_SERVICE.store();
  pim::Item copy;
  if (!store.occurrenceTemplate(item, shownDate, copy)) {
    load();
    return;
  }
  if (!change(copy)) return;
  if (!store.changeOccurrence(item, shownDate, copy)) {
    LOG_ERR("PIM", "Occurrence not changed: %u", static_cast<unsigned>(store.lastError()));
    showMessage(tr(STR_PIM_CALENDAR), tr(STR_PIM_NOT_SAVED));
    load();
    return;
  }
  app.clearTapFlash();
  PimNavigation::replaceItem(renderer, mappedInput, PimNavigation::kScreenEventView, appSlot(), copy.id,
                             copy.startDate);
}

// Repeating: Only drops the date from the series after a confirmation (not
// Trash: there is no item to keep); All dates goes to Trash.
void EventViewScreen::confirmDelete() {
  if (!series) {
    PimRecordScreen::confirmDelete();
    return;
  }
  askWhich(tr(STR_PIM_DELETE_WHICH), [this](const bool all) {
    if (all) {
      PimRecordScreen::confirmDelete();
      return;
    }
    char day[pim::ui::kDateTextSize];
    pim::ui::formatDate(day, sizeof(day), shownDate, pim::ui::DateStyle::Short,
                        PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames);
    char message[96];
    snprintf(message, sizeof(message), tr(STR_PIM_DELETE_DATE_FORMAT), day);
    confirmAction(tr(STR_DELETE), message, tr(STR_DELETE), [this] {
      if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().deleteOccurrence(item, shownDate)) {
        LOG_ERR("PIM", "Occurrence not deleted");
        return;
      }
      if (!PimNavigation::back(renderer, mappedInput)) PimNavigation::openApp(renderer, mappedInput, appSlot());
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
