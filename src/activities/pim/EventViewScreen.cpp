#if CROSSPDA_PIM

#include "EventViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimEventEdit.h>
#include <PimEventTime.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>

#include "CrossPointSettings.h"
#include "PimNavigation.h"
#include "PimRowText.h"
#include "PimService.h"
#include "PimWeatherFetch.h"
#include "PimWeatherShared.h"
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

using pim_rows::clock24h;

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
  char zone[sizeof(zoneText)] = "";
  char due[sizeof(dueText)] = "";
  char weatherLine[sizeof(weatherText)] = "";
  pim::ui::WeatherSymbol symbol = pim::ui::WeatherSymbol::None;
  const char* repeats = "";
  if (ok) {
    const pim::PimStore& store = PIM_SERVICE.store();
    // A repeating event shows the occurrence opened.
    series = !event.repeatRule.empty();
    // A one-off event shows its start, so a later Repeat starts the series there.
    if (!series) occurrence = 0;
    shownDate = occurrence != 0 ? occurrence : event.startDate;
    shownIsOccurrence = false;
    if (series) {
      for (const pim::PimStore::Occurrence& o : store.eventOccurrences(shownDate, shownDate)) {
        if (o.item == item && o.date == shownDate) shownIsOccurrence = true;
      }
    }
    // In this device's time; one whose zone reads differently also shows
    // its own times, which edits change.
    const pim_time::DeviceLocalTime device;
    const pim::ui::EventTimes times(device, &pim_time::tableRule);
    pim::ui::ShownTimes shown;
    if (pim::ui::eventInDeviceTime(store, event, shownDate, times, shown)) {
      if (const char* city = pim_time::eventZoneName(store, *store.summary(item))) {
        pim::ui::formatOwnZoneTime(zone, sizeof(zone), event, shownDate, shown.startDate, order, clock24h(), names,
                                   city);
      }
    }
    if (shown.endDate == shown.startDate) {
      pim::ui::formatDate(day, sizeof(day), shown.startDate, pim::ui::DateStyle::Long, order, names);
    }
    pim::ui::formatEventSpan(time, sizeof(time), shown.allDay, shown.startDate, shown.endDate, shown.startTime,
                             shown.endTime, order, clock24h(), names, tr(STR_PIM_ALL_DAY));
    shownDeviceDate = shown.startDate;
    const pim::ui::RepeatChoice repeat = pim::ui::eventRepeat(event);
    if (repeat != pim::ui::RepeatChoice::None) repeats = repeatLabel(repeat);
    if ((event.roles & pim::kRoleTask) && event.dueDate) {
      char date[pim::ui::kDateTextSize];
      pim::ui::formatDate(date, sizeof(date), *event.dueDate, pim::ui::DateStyle::Short, order, names);
      snprintf(due, sizeof(due), tr(STR_PIM_DUE_FORMAT), date);
    }
    loadWeather(shown, event.location, weatherLine, symbol);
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
    std::copy(zone, zone + sizeof(zone), zoneText);
    std::copy(due, due + sizeof(due), dueText);
    std::copy(weatherLine, weatherLine + sizeof(weatherLine), weatherText);
    weatherSymbol = symbol;
    repeatText = repeats;
    drawn = false;
  }
  requestUpdate();
}

void EventViewScreen::loadWeather(const pim::ui::ShownTimes& shown, const pim::PString& location, char (&text)[40],
                                  pim::ui::WeatherSymbol& symbol) const {
  if (!pim_weather::weatherOn() || location.empty()) return;
  const pim::ui::WeatherSettings& settings = PIM_SERVICE.settings().weather;
  const int index = pim::ui::matchPlace(settings, location.c_str(), location.size());
  const uint32_t start = shown.startDate;
  uint32_t today = 0;
  uint32_t seconds = 0;
  if (index < 0 || !PIM_SERVICE.localNow(today, seconds)) return;
  // The first of its days within the next 7: a multi-day event already
  // running shows today's.
  const uint32_t date = std::max(start, today);
  if (shown.endDate < today || !pim::ui::weatherShownOn(today, date)) return;
  const pim::ui::WeatherPlace& place = settings.places[index];
  pim::ui::Forecast forecast;  // PSRAM, only while this runs
  if (!pim_weather::readCachedForecast(place.latitude, place.longitude, forecast)) return;
  if (!shown.allDay && shown.startTime != pim::ItemSummary::kNoTime && date == start) {
    // At its start: "12°C  60%  12 mph". The temperature and wind are the
    // nearest reading's; the rain chance is the hour's from the start, as
    // the rain warnings take it.
    const pim_time::DeviceLocalTime time;
    const int64_t startMs = time.join(start, shown.startTime);
    const int hour = pim::ui::nearestHour(forecast, startMs);
    if (hour < 0) return;
    const pim::ui::WeatherHour& at = forecast.hours[hour];
    const int wet = pim::ui::rainHour(forecast, startMs);
    const uint8_t chance = wet >= 0 ? forecast.hours[wet].rainChance : pim::ui::kNoValue8;
    char temperature[16];
    char wind[16];
    pim::ui::formatTemperature(at.temperature, settings.temperature, true, temperature, sizeof(temperature));
    pim::ui::formatWind(at.wind, settings.wind, wind, sizeof(wind));
    snprintf(text, sizeof(text), "%s  %u%%  %s", temperature, chance == pim::ui::kNoValue8 ? 0 : chance, wind);
    symbol = pim::ui::weatherSymbol(at.code, at.isDay);
    return;
  }
  // All day, or a day after its start: the day's high, low and rain chance.
  const pim::ui::WeatherDay* day = pim::ui::weatherDay(forecast, date);
  if (day == nullptr) return;
  pim::ui::formatDaySummary(*day, settings.temperature, text, sizeof(text));
  symbol = pim::ui::weatherSymbol(day->code);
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
  // On the day shown, which is this device's.
  offerTemplates(pim::kRoleEvent, tr(STR_PIM_NEW_APPOINTMENT), {into, pim::RecordId{}, shownDeviceDate},
                 [this, into] { newAppointment(shownDeviceDate, into); });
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
  char day[64];
  eventDayLabel(shownDate, day, sizeof(day));
  char only[sizeof(day) + 16];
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
    char day[64];
    eventDayLabel(shownDate, day, sizeof(day));
    char message[128];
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

  const char* lines[] = {dayText, timeText, zoneText, repeatText, locationText.c_str(), weatherText, dueText};
  for (const char* line : lines) {
    if (!line[0]) continue;
    const fui::Rect rect{left, y, width, bodyHeight};
    if (line == weatherText) {
      // The weather at the location, after its symbol.
      pim_rows::drawIconText(target, rect, pim_weather::symbolIcon(weatherSymbol), line, body, kGap);
    } else if (line == zoneText) {
      target.text(rect, line, small);
    } else {
      target.text(rect, line, body);
    }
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
