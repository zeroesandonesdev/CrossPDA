#if CROSSPDA_PIM

#include "EventViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimCategories.h>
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

constexpr int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif
using pim_rows::clock24h;

}  // namespace

EventViewScreen::EventViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                                 const pim::ui::AppSlot app, const uint32_t date)
    : PimRecordScreen("PimEventView", renderer, mappedInput, app, item), occurrence(date) {}

const char* EventViewScreen::title() const { return tr(STR_PIM_CALENDAR); }

void EventViewScreen::onEnterScreen() {
  app.on(kFieldAction, &EventViewScreen::onEvent, this);
  registerLinked();
  registerPages();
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
  char repeats[sizeof(repeatShown)] = "";
  pim::PString category;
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
    repeatText(event.repeatRule, event.startDate, repeats, sizeof(repeats));
    if ((event.roles & pim::kRoleTask) && event.dueDate) {
      pim::ui::formatDate(due, sizeof(due), *event.dueDate, pim::ui::DateStyle::Short, order, names);
    }
    const pim::Tag* tag = store.tag(pim::ui::categoryOf(store, item));
    category = tag ? tag->name : pim::PString(tr(STR_NONE_OPT));
    loadWeather(shown, event.location, weatherLine, symbol);
    if (event.location.empty()) event.location = tr(STR_NONE_OPT);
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
    std::copy(repeats, repeats + sizeof(repeats), repeatShown);
    categoryText.swap(category);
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
    newNote(into);
    return;
  }
  newAppointment(shownDeviceDate, into);  // on the day shown, which is this device's
}

void EventViewScreen::onDetails() {
  if (!found) return;
  DetailsEntry own[kMaxDetails];
  size_t count = 0;
  own[count++] = {tr(STR_PIM_TITLE), kTitlePart};
  count += addRoleSettings(pim::kRoleEvent, own + count);
  showDetails(pim::kRoleEvent, own, count);
}

void EventViewScreen::editPart(const uint8_t part) {
  if (part == kTitlePart) editTitle(eventTitle);
}

// A tapped line opens its choices at once (spec "Event view layout").
void EventViewScreen::editField(const int16_t field) {
  switch (field) {
    case kTitleField:
      editTitle(eventTitle);
      return;
    case kTimeField:
      editEventPart(EventPart::EventTime);
      return;
    case kRepeatField:
      editEventPart(EventPart::Repeat);
      return;
    case kLocationField:
      editEventPart(EventPart::Location);
      return;
    case kCategoryField:
      editEventPart(EventPart::Category);
      return;
    default:
      return;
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
  if (event.action == kFieldAction) self->editField(event.value);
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
  const auto left = static_cast<int16_t>(content.x + kViewSide);
  const auto width = static_cast<int16_t>(content.width - 2 * kViewSide);
  // Each tappable line at least the minimum touch height, as in the task view.
  const auto lineStep = static_cast<int16_t>(std::max<int16_t>(bodyHeight, kMinLineHeight) + kViewGap);
  const auto lineInset = static_cast<int16_t>((lineStep - kViewGap - bodyHeight) / 2);

  // The spec's fields, then what else the event has, its notes and its links.
  blocks.clear();
  kinds.clear();
  const auto add = [&](const Kind kind, const int16_t height, const uint8_t taps, const uint32_t index = 0) {
    blocks.push_back(pim::ui::ViewBlock{height, taps});
    kinds.push_back(Block{kind, index});
  };
  add(Kind::Time, lineStep, 1);
  if (dayText[0]) add(Kind::Day, lineStep, 1);
  if (zoneText[0]) add(Kind::Zone, static_cast<int16_t>(smallHeight + kViewGap), 0);
  add(Kind::Repeat, lineStep, 1);
  add(Kind::Location, lineStep, 1);
  add(Kind::Category, lineStep, 1);
  if (weatherText[0]) add(Kind::Weather, lineStep, 0);
  if (dueText[0]) add(Kind::Due, lineStep, 0);
  wrapNotes(screen, eventBody, width);
  for (uint32_t i = 0; i < noteLines.size(); ++i) add(Kind::Note, smallHeight, 0, i);
  if (!noteLines.empty()) blocks.back().height = static_cast<int16_t>(blocks.back().height + kViewGap);
  const int16_t linkedRows = linkedHeight();
  if (linkedRows > 0) add(Kind::Linked, linkedRows, linkedTaps());

  const auto headHeight = static_cast<int16_t>(headingHeight + kViewGap);
  starts.resize(blocks.size() + 1);
  uint16_t pages = 1;
  const uint16_t shown = layoutPages(blocks.data(), blocks.size(), content, headHeight, 1, starts.data(), pages);
  const size_t from = starts[shown];
  const size_t to = shown + 1 < pages ? starts[shown + 1] : blocks.size();

  auto y = static_cast<int16_t>(content.y + kViewTop);
  if (shown == 0) {
    const char* shownTitle = eventTitle.empty() ? tr(STR_PIM_UNTITLED) : eventTitle.c_str();
    screen.frame().hit(fui::Rect{content.x, y, content.width, headingHeight}, kFieldAction, kTitleField,
                       fui::InputTouch);
    renderer.drawText(kTitleFont, left, y,
                      renderer.truncatedText(kTitleFont, shownTitle, width, EpdFontFamily::BOLD).c_str(), true,
                      EpdFontFamily::BOLD);
    y = static_cast<int16_t>(y + headHeight);
  }
  for (size_t i = from; i < to; ++i) {
    const fui::Rect line{content.x, static_cast<int16_t>(y + lineInset), content.width, bodyHeight};
    const auto field = [&](const int16_t value) {
      screen.frame().hit(fui::Rect{content.x, y, content.width, lineStep}, kFieldAction, value, fui::InputTouch);
    };
    switch (kinds[i].kind) {
      case Kind::Time:
        drawLabelled(screen, line, tr(STR_PIM_EVENT_TIME), timeText);
        field(kTimeField);
        break;
      case Kind::Day:
        drawLabelled(screen, line, "", dayText);
        field(kTimeField);
        break;
      case Kind::Zone:  // its own times, in small text
        target.text(fui::Rect{static_cast<int16_t>(left + kLabelWidth), y,
                              static_cast<int16_t>(width - kLabelWidth), smallHeight},
                    zoneText, small);
        break;
      case Kind::Repeat:
        drawLabelled(screen, line, tr(STR_PIM_REPEAT), repeatShown);
        field(kRepeatField);
        break;
      case Kind::Location:
        drawLabelled(screen, line, tr(STR_PIM_LOCATION), locationText.c_str());
        field(kLocationField);
        break;
      case Kind::Category:
        drawLabelled(screen, line, tr(STR_PIM_CATEGORY), categoryText.c_str());
        field(kCategoryField);
        break;
      case Kind::Weather:  // the weather at the location, after its symbol
        pim_rows::drawIconText(target,
                               fui::Rect{static_cast<int16_t>(left + kLabelWidth), line.y,
                                         static_cast<int16_t>(width - kLabelWidth), bodyHeight},
                               pim_weather::symbolIcon(weatherSymbol), weatherText, body, kViewGap);
        break;
      case Kind::Due:
        drawLabelled(screen, line, tr(STR_PIM_DUE), dueText);
        break;
      case Kind::Note:
        drawNoteLine(screen, fui::Rect{content.x, y, content.width, smallHeight}, eventBody, kinds[i].index);
        break;
      case Kind::Linked:
        drawLinked(screen, fui::Rect{content.x, y, content.width, linkedRows});
        break;
    }
    y = static_cast<int16_t>(y + blocks[i].height);
  }
  drawPageArrows(screen, content, shown, pages);
}

#endif  // CROSSPDA_PIM
