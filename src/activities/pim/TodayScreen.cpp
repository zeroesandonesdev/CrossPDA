#if CROSSPDA_PIM

#include "TodayScreen.h"

#include <HalPowerManager.h>
#include <I18n.h>
#include <Logging.h>
#include <PimDateFormat.h>
#include <PimList.h>
#include <PimRecurrence.h>
#include <PimWeatherView.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "PimNavigation.h"
#include "PimRowText.h"
#include "PimService.h"
#include "PimWeatherShared.h"
#include "activities/ActivityManager.h"
#include "util/BookProgress.h"

namespace fui = freeink::ui;
using pim::ui::TimelineRow;
using pim::ui::WidgetEntry;
using pim::ui::WidgetKind;
using pim_time::DeviceLocalTime;

namespace {

constexpr unsigned long kDayCheckMs = 5000;

// The item's title, or Untitled.
pim::PString titleOf(const pim::RecordId& id) {
  const pim::ItemSummary* item = PIM_SERVICE.isOpen() ? PIM_SERVICE.store().summary(id) : nullptr;
  if (item == nullptr || item->title.empty()) return pim::PString(tr(STR_PIM_UNTITLED));
  return item->title;
}

pim::PString birthdayLine(const bool birthday, const pim::RecordId& contact) {
  char text[96];
  pim_rows::birthdayText(birthday, titleOf(contact).c_str(), text, sizeof(text));
  return pim::PString(text);
}

pim::PString whenText(const pim::ui::RowWhen& when) {
  char text[40];
  pim_rows::formatWhen(when, text, sizeof(text));
  return pim::PString(text);
}

// The app a list widget's heading opens.
pim::ui::AppSlot headingApp(const WidgetKind widget) {
  switch (widget) {
    case WidgetKind::Schedule:
      return pim::ui::AppSlot::Calendar;
    case WidgetKind::DueTasks:
      return pim::ui::AppSlot::Tasks;
    case WidgetKind::Birthdays:
      return pim::ui::AppSlot::Contacts;
    default:
      return pim::ui::AppSlot::Notes;
  }
}

// The screen an entry opens.
uint8_t screenOf(const WidgetEntry::Kind kind) {
  switch (kind) {
    case WidgetEntry::Kind::Event:
      return PimNavigation::kScreenEventView;
    case WidgetEntry::Kind::Task:
      return PimNavigation::kScreenTaskView;
    case WidgetEntry::Kind::Note:
      return PimNavigation::kScreenNoteView;
    default:
      return PimNavigation::kScreenContactView;
  }
}

}  // namespace

TodayScreen::TodayScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::ScrollAnchor& anchor)
    : PimScreen("PimToday", renderer, mappedInput, pim::ui::AppSlot::Home), place(pim::ui::todayPlace(anchor)) {}

bool TodayScreen::isHomeActivity() const {
  return onNow && PIM_SERVICE.settings().home.home == pim::ui::HomeScreen::Today;
}

const char* TodayScreen::title() const { return tr(STR_PIM_TODAY); }

bool TodayScreen::localNow(uint32_t& date, uint16_t& minute) {
  uint32_t seconds = 0;
  if (!PIM_SERVICE.localNow(date, seconds)) {
    date = 0;
    minute = 0;
    return false;
  }
  minute = static_cast<uint16_t>(seconds / 60);
  return true;
}

void TodayScreen::onEnterScreen() {
  app.on(kLineAction, &TodayScreen::onLineEvent, this);
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  linesPerPage =
      std::min(pim::ui::listRowsPerPage(PIM_SERVICE.settings().appearance.density, frame.content.height), kMaxLines);
  // A page kept in the history is rebuilt for the time it was built for, on
  // the same day; after midnight, Now.
  uint32_t date = 0;
  uint16_t minute = 0;
  localNow(date, minute);
  if (place.now || date == 0 || PIM_SERVICE.todayDate() != date) {
    showNow();
    return;
  }
  today = PIM_SERVICE.todayDate();
  nowMinute = PIM_SERVICE.todayMinute();
  showPlace(place);
}

void TodayScreen::loop() {
  // The Now page's lists at a new day. Checked before the frame's input,
  // which may leave the screen: the history's top would then be another's.
  if (onNow && millis() - lastDayCheck >= kDayCheckMs) {
    lastDayCheck = millis();
    uint32_t date = 0;
    uint16_t minute = 0;
    localNow(date, minute);
    if (date != today) showNow();
  }
  PimScreen::loop();
}

void TodayScreen::loadBook() {
  if (bookLoaded) return;
  bookLoaded = true;
  hasBook = bookBeingRead(bookPath, bookTitle);
  bookProgress = hasBook ? loadBookProgress(bookPath) : -1;
}

void TodayScreen::showNow() {
  const unsigned long start = millis();
  localNow(today, nowMinute);
  PIM_SERVICE.todayDate() = today;
  PIM_SERVICE.todayMinute() = nowMinute;
  place = pim::ui::TodayPlace{};
  loadBook();
  loadWeather();
  pim::PVector<Line> made;
  addWidgetLines(made);
  const bool earlier = hasEntries(false);
  const bool later = hasEntries(true);
  LOG_DBG("PIM", "Today now: %u lines in %lu ms", static_cast<unsigned>(made.size()), millis() - start);
  {
    RenderLock lock;
    lines.swap(made);
    onNow = true;
    emptyPage = false;
    canEarlier = earlier;
    canLater = later;
    linesDrawn = false;
  }
  if (!PIM_SERVICE.history().empty()) PIM_SERVICE.history().setAnchor(pim::ui::toAnchor(place));
  app.clearTapFlash();
  requestUpdate();
}

void TodayScreen::buildPage(const pim::ui::TimelineRequest& request, pim::ui::TimelinePage& page) const {
  if (!PIM_SERVICE.isOpen()) return;
  const DeviceLocalTime time;
  const pim::ui::EventTimes times(time, &pim_time::tableRule);
  pim::ui::buildTimelinePage(PIM_SERVICE.store(), times, pim::ui::timelineFilter(PIM_SERVICE.settings().home), request,
                             page);
}

bool TodayScreen::hasEntries(const bool forward) const {
  if (today == 0) return false;
  pim::ui::TimelineRequest request;
  request.forward = forward;
  request.maxRows = 2;  // a header and an entry
  request.today = today;
  request.nowMinute = nowMinute;
  pim::ui::TimelinePage page;
  buildPage(request, page);
  return !page.rows.empty();
}

TodayScreen::Line TodayScreen::singleLine(const WidgetKind widget) const {
  Line line;
  switch (widget) {
    case WidgetKind::DateClock: {
      // The date and battery; the time is in the status strip (owner, 2026-12-11).
      if (today != 0) {
        char date[pim::ui::kDateTextSize];
        pim::ui::formatDate(date, sizeof(date), today, pim::ui::DateStyle::Long,
                            PIM_SERVICE.settings().appearance.dateOrder, pim::ui::kEnglishDateNames);
        line.label = date;
      } else {
        line.label = tr(STR_PIM_UPDATE_CLOCK_NOT_SET);
      }
      char battery[8];
      std::snprintf(battery, sizeof(battery), "%u%%", std::min<unsigned>(powerManager.getBatteryPercentage(), 100));
      line.value = battery;
      line.bold = true;
      break;
    }
    case WidgetKind::Reading:
      if (hasBook) {
        line.label = bookTitle.empty() ? bookPath.c_str() : bookTitle.c_str();
        if (bookProgress >= 0) {
          char progress[8];
          std::snprintf(progress, sizeof(progress), "%d%%", bookProgress);
          line.value = progress;
        }
        line.tap = Tap::Book;
      } else {
        line.label = tr(STR_LIBRARY);
        line.value = ">";
        line.tap = Tap::Library;
      }
      break;
    default:  // QuickNote
      line.label = tr(STR_PIM_QUICK_NOTE);
      line.value = "+";
      line.tap = Tap::QuickNote;
      break;
  }
  return line;
}

TodayScreen::Line TodayScreen::entryLine(const WidgetKind widget, const WidgetEntry& entry, const uint32_t today) {
  Line line;
  line.item = entry.item;
  if (widget == WidgetKind::PinnedNotebooks) {
    const pim::Notebook* book = PIM_SERVICE.store().notebook(entry.item);
    line.label = book != nullptr ? book->name : pim::PString();
    line.value = ">";
    line.tap = Tap::Notebook;
    return line;
  }
  const bool dates = entry.kind == WidgetEntry::Kind::Birthday || entry.kind == WidgetEntry::Kind::Anniversary;
  line.label = dates ? birthdayLine(entry.kind == WidgetEntry::Kind::Birthday, entry.item) : titleOf(entry.item);
  line.mark = pim::ui::widgetMark(entry, today);
  line.value = whenText(pim::ui::widgetWhen(entry, today));
  line.tap = Tap::Item;
  line.screen = screenOf(entry.kind);
  if (entry.kind == WidgetEntry::Kind::Event) line.date = entry.occurrence;
  return line;
}

void TodayScreen::addWidgetLines(pim::PVector<Line>& out) {
  const pim::ui::HomeSettings& home = PIM_SERVICE.settings().home;
  const pim::ui::WidgetSettings& widgets = home.widgets;
  const bool open = PIM_SERVICE.isOpen();
  const DeviceLocalTime device;
  const pim::ui::EventTimes times(device, &pim_time::tableRule);
  WidgetKind shown[pim::ui::kWidgetKinds];
  uint16_t totals[pim::ui::kWidgetKinds] = {};
  pim::PVector<WidgetEntry> entries[pim::ui::kWidgetKinds];
  // With weather off its widget is not shown (spec pim-home).
  const bool weatherOff = PIM_SERVICE.settings().weather.source == pim::ui::WeatherSource::Off;
  uint8_t count = 0;
  for (uint8_t at = 0; at < std::min(widgets.shownCount, pim::ui::kWidgetKinds); ++at) {
    const auto widget = static_cast<WidgetKind>(widgets.order[at]);
    if (widget != WidgetKind::Weather || !weatherOff) shown[count++] = widget;
  }
  for (uint8_t i = 0; i < count; ++i) {
    if (shown[i] == WidgetKind::Weather) {
      totals[i] = weatherEntries();
      continue;
    }
    if (!open) continue;
    const pim::PimStore& store = PIM_SERVICE.store();
    size_t total = 0;
    switch (shown[i]) {
      case WidgetKind::Schedule:
        total = pim::ui::scheduleEntries(store, today, widgets.scheduleDays, kMaxLines, entries[i], times);
        break;
      case WidgetKind::DueTasks:
        total = pim::ui::dueTaskEntries(store, today, widgets.dueTasks, kMaxLines, entries[i]);
        break;
      case WidgetKind::RecentNotes:
        total = pim::ui::recentNoteEntries(store, kMaxLines, entries[i]);
        break;
      case WidgetKind::Birthdays:
        total = pim::ui::birthdayEntries(store, today, kMaxLines, entries[i]);
        break;
      case WidgetKind::PinnedNotebooks:
        for (const pim::RecordId& id : home.pinnedNotebooks) {
          if (store.notebook(id) == nullptr) continue;
          WidgetEntry entry;
          entry.kind = WidgetEntry::Kind::Notebook;
          entry.item = id;
          entries[i].push_back(entry);
        }
        total = entries[i].size();
        break;
      default:
        break;
    }
    totals[i] = static_cast<uint16_t>(std::min<size_t>(total, UINT16_MAX));
  }
  pim::ui::NowLine layout[kMaxLines];
  const size_t used = pim::ui::layoutNowBlock(shown, totals, count, linesPerPage, layout);
  out.reserve(used);
  for (size_t n = 0; n < used; ++n) {
    const pim::ui::NowLine& at = layout[n];
    size_t index = 0;
    while (index < count && shown[index] != at.widget) ++index;
    if (at.widget == WidgetKind::Weather) {
      addWeatherLines(at, totals[index], out);
    } else if (at.kind == pim::ui::NowLine::Kind::Single) {
      out.push_back(singleLine(at.widget));
    } else if (at.kind == pim::ui::NowLine::Kind::Heading) {
      Line line;
      line.label = pim_rows::widgetName(at.widget);
      line.bold = true;
      line.tap = Tap::App;
      line.screen = static_cast<uint8_t>(headingApp(at.widget));
      if (at.more > 0) {
        char more[24];
        std::snprintf(more, sizeof(more), tr(STR_PIM_MORE_FORMAT), static_cast<unsigned>(at.more));
        line.value = more;
      } else if (totals[index] == 0) {
        line.value = tr(STR_NONE_OPT);
      }
      out.push_back(std::move(line));
    } else if (at.entry < entries[index].size()) {
      out.push_back(entryLine(at.widget, entries[index][at.entry], today));
    }
  }
}

TodayScreen::Line TodayScreen::timelineLine(const TimelineRow& row) const {
  Line line;
  const pim::ui::TimelineKey& key = row.key;
  if (row.kind == TimelineRow::Kind::DayHeader) {
    char day[pim::ui::kDateTextSize];
    const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
    if (key.date == today || key.date == pim::addDays(today, 1)) {
      line.label = key.date == today ? tr(STR_PIM_TODAY) : tr(STR_PIM_TOMORROW);
      pim::ui::formatDate(day, sizeof(day), key.date, pim::ui::DateStyle::DayMonth, order, pim::ui::kEnglishDateNames);
      line.value = day;
    } else {
      pim::ui::formatDate(day, sizeof(day), key.date, pim::ui::DateStyle::Long, order, pim::ui::kEnglishDateNames);
      line.label = day;
    }
    // The next 7 days' weather (spec pim-timeline), if turned on.
    const pim::ui::WeatherDay* weather =
        hasForecast && PIM_SERVICE.settings().home.timeline.weatherHeaders && pim::ui::weatherShownOn(today, key.date)
            ? pim::ui::weatherDay(forecast, key.date)
            : nullptr;
    if (weather != nullptr) {
      char summary[32];
      pim::ui::formatDaySummary(*weather, PIM_SERVICE.settings().weather.temperature, summary, sizeof(summary));
      if (!line.value.empty()) line.value += "  ";
      line.value += summary;
      line.symbol = pim::ui::weatherSymbol(weather->code);
    }
    line.bold = true;
    line.tap = Tap::Day;  // the Calendar's day
    line.date = key.date;
    return line;
  }
  const bool dates = row.kind == TimelineRow::Kind::Birthday || row.kind == TimelineRow::Kind::Anniversary;
  line.label = dates ? birthdayLine(row.kind == TimelineRow::Kind::Birthday, key.item) : titleOf(key.item);
  line.mark = pim::ui::timelineMark(row);
  line.value = whenText(pim::ui::timelineWhen(row));
  if (row.kind == TimelineRow::Kind::Event) {
    // An outdoor event's rain warning: the umbrella and the chance.
    if (const pim::ui::RainWarning* warning = warningFor(key.item, row.occurrence)) {
      char chance[8];
      std::snprintf(chance, sizeof(chance), "%u%% ", warning->chance);
      line.mark = pim::ui::RowMark::Rain;
      line.value = pim::PString(chance) + line.value;
    }
  }
  line.item = key.item;
  line.tap = Tap::Item;
  switch (row.kind) {
    case TimelineRow::Kind::Event:
      line.screen = PimNavigation::kScreenEventView;
      line.date = row.occurrence;
      break;
    case TimelineRow::Kind::TaskDue:
    case TimelineRow::Kind::TaskDone:
      line.screen = PimNavigation::kScreenTaskView;
      break;
    case TimelineRow::Kind::Note:
      line.screen = PimNavigation::kScreenNoteView;
      break;
    default:
      line.screen = PimNavigation::kScreenContactView;
      break;
  }
  return line;
}

void TodayScreen::showPlace(const pim::ui::TodayPlace& to) {
  if (to.now || today == 0) {
    showNow();
    return;
  }
  if (!weatherLoaded) loadWeather();  // a page kept in the history, opened again
  pim::ui::TimelinePage page;
  pim::ui::TimelineRequest request;
  request.anchor = to.anchor;
  request.forward = to.forward;
  request.maxRows = linesPerPage;
  request.today = today;
  request.nowMinute = nowMinute;
  const unsigned long start = millis();
  buildPage(request, page);
  LOG_DBG("PIM", "Today page: %u rows in %lu ms", static_cast<unsigned>(page.rows.size()), millis() - start);
  // Paging back to Now from the first page on either side.
  if (page.rows.empty() && page.reachesNow) {
    showNow();
    return;
  }
  pim::PVector<Line> made;
  made.reserve(page.rows.size());
  for (const TimelineRow& row : page.rows) made.push_back(timelineLine(row));
  place = to;
  {
    RenderLock lock;
    lines.swap(made);
    onNow = false;
    emptyPage = page.rows.empty();
    if (emptyPage) {
      // Nothing that way: only back towards where the page came from.
      canEarlier = to.forward;
      canLater = !to.forward;
    } else {
      canEarlier = page.moreBefore;
      canLater = page.moreAfter;
    }
    first = page.first;
    last = page.last;
    linesDrawn = false;
  }
  if (!PIM_SERVICE.history().empty()) PIM_SERVICE.history().setAnchor(pim::ui::toAnchor(place));
  app.clearTapFlash();
  requestUpdate();
}

void TodayScreen::turn(const bool forward) {
  if (forward ? !canLater : !canEarlier) return;
  if (!onNow && emptyPage) {
    showNow();  // the empty page's only way is back
    return;
  }
  if (onNow) {
    // The pages are built for this moment; after midnight, today's Now first.
    uint32_t date = 0;
    uint16_t minute = 0;
    localNow(date, minute);
    if (date != today) {
      showNow();
      return;
    }
    nowMinute = minute;
    PIM_SERVICE.todayMinute() = minute;
  }
  pim::ui::TodayPlace to;
  to.now = false;
  to.forward = forward;
  to.anchor = onNow ? pim::ui::nowKey() : (forward ? last : first);
  showPlace(to);
}

const char* TodayScreen::actionLabel(const uint8_t index) const {
  switch (index) {
    case 0:
      return tr(STR_PIM_EARLIER);
    case 1:
      return tr(STR_PIM_TODAY);
    default:
      return tr(STR_PIM_LATER);
  }
}

bool TodayScreen::actionEnabled(const uint8_t index) const {
  switch (index) {
    case 0:
      return canEarlier;
    case 1:
      return !onNow;
    default:
      return canLater;
  }
}

void TodayScreen::onAction(const uint8_t index) {
  if (index == 1) {
    if (!onNow) showNow();
    return;
  }
  turn(index == 2);
}

bool TodayScreen::onButtonAction(const pim::ui::ButtonAction action) {
  using pim::ui::ButtonAction;
  switch (action) {
    case ButtonAction::Previous:
    case ButtonAction::Next:
      turn(action == ButtonAction::Next);
      return true;
    case ButtonAction::JumpToToday:
    case ButtonAction::Today:
      // Already here: back to the Now page.
      if (!onNow) showNow();
      return true;
    default:
      return false;
  }
}

void TodayScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  linesDrawn = true;
  if (lines.empty()) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    screen.target().text(content, tr(STR_PIM_NOTHING_FOUND), style);
    return;
  }
  fui::ListItem items[kMaxLines];
  const size_t count = std::min<size_t>(lines.size(), kMaxLines);
  for (size_t i = 0; i < count; ++i) {
    items[i].label = lines[i].label.c_str();
    items[i].value = lines[i].value.empty() ? nullptr : lines[i].value.c_str();
    if (lines[i].symbol != pim::ui::WeatherSymbol::None) {
      items[i].icon = pim_weather::symbolIcon(lines[i].symbol);
    } else if (const fui::BitmapRef* icon = pim_rows::markIcon(lines[i].mark)) {
      items[i].icon = *icon;
    }
    items[i].bold = lines[i].bold;
    items[i].actionValue = static_cast<int16_t>(i);
    items[i].enabled = lines[i].tap != Tap::None;
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(count);
  props.action = kLineAction;
  props.inputMask = fui::InputTouch;
  props.labelText = screen.theme().bodyText;
  props.valueText = screen.theme().bodyText;
  props.rowHeight = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.list(props);
}

void TodayScreen::loadWeather() {
  if (!weatherLoaded) {
    weatherLoaded = true;
    const unsigned long start = millis();
    hasForecast = pim_weather::loadDefaultForecast(forecast);
    LOG_DBG("PIM", "Today forecast: %s in %lu ms", hasForecast ? "read" : "none", millis() - start);
  }
  warnings.clear();
  rainLine.clear();
  if (!hasForecast) return;
  const DeviceLocalTime time;
  const int64_t now = PIM_SERVICE.nowMs();
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  // The rain answer for the next 24 hours; none if the forecast doesn't cover now.
  pim::ui::QuickAnswers answers;
  pim::ui::RainRule rule;
  rule.chance = weather.wetThreshold;
  if (today != 0 && pim::ui::quickAnswers(forecast, time, now, rule, answers)) {
    char text[96];
    pim::ui::formatRainAnswer(pim::ui::rainAnswer(forecast, answers, now), time, today, pim_rows::clock24h(),
                              pim::ui::kEnglishDateNames, tr(STR_PIM_DRY), tr(STR_PIM_RAIN_FROM_FORMAT),
                              tr(STR_PIM_RAIN_FROM_UNTIL_FORMAT), text, sizeof(text));
    rainLine = text;
  }
  if (PIM_SERVICE.isOpen()) {
    const pim::ui::EventTimes times(time, &pim_time::tableRule);
    pim::ui::rainWarnings(PIM_SERVICE.store(), forecast, times, weather.warnThreshold, now, warnings);
  }
}

uint16_t TodayScreen::weatherEntries() const {
  if (!hasForecast) return 0;
  return static_cast<uint16_t>(std::min<size_t>((rainLine.empty() ? 0 : 1) + warnings.size(), UINT16_MAX));
}

const pim::ui::RainWarning* TodayScreen::warningFor(const pim::RecordId& item, const uint32_t occurrence) const {
  for (const pim::ui::RainWarning& warning : warnings) {
    if (warning.item == item && warning.occurrence == occurrence) return &warning;
  }
  return nullptr;
}

// The weather widget: the default place, its temperature now and the
// forecast's age, the rain answer for the next 24 hours, then the rain
// warnings for outdoor events. The spec's rain-warnings widget is part of
// this one rather than a widget of its own.
void TodayScreen::addWeatherLines(const pim::ui::NowLine& at, const uint16_t total, pim::PVector<Line>& out) const {
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  Line line;
  line.tap = Tap::Weather;
  if (at.kind == pim::ui::NowLine::Kind::Heading) {
    const size_t place = weather.defaultPlace < weather.places.size() ? weather.defaultPlace : 0;
    line.label = place < weather.places.size() ? weather.places[place].name : pim::PString(tr(STR_PIM_WEATHER));
    line.bold = true;
    const int64_t now = PIM_SERVICE.nowMs();
    const int hour = hasForecast ? pim::ui::nearestHour(forecast, now) : -1;
    if (hour >= 0) line.symbol = pim::ui::weatherSymbol(forecast.hours[hour].code, forecast.hours[hour].isDay);
    char value[40];
    if (at.more > 0) {
      std::snprintf(value, sizeof(value), tr(STR_PIM_MORE_FORMAT), static_cast<unsigned>(at.more));
    } else if (hour >= 0) {
      // "12°C  5 h": the temperature now and how old the forecast is.
      char temperature[16];
      char age[16];
      pim::ui::formatTemperature(forecast.hours[hour].temperature, weather.temperature, true, temperature,
                                 sizeof(temperature));
      pim::ui::formatAge(forecast.fetchedAt, now, age, sizeof(age));
      std::snprintf(value, sizeof(value), "%s  %s", temperature, age);
    } else if (total == 0 || !hasForecast) {
      std::snprintf(value, sizeof(value), "%s", tr(STR_NONE_OPT));
    } else {
      pim::ui::formatAge(forecast.fetchedAt, now, value, sizeof(value));
    }
    line.value = value;
    out.push_back(std::move(line));
    return;
  }
  size_t index = at.entry;
  if (!rainLine.empty()) {
    if (index == 0) {
      line.label = rainLine;
      if (const pim::ui::WeatherDay* day = pim::ui::weatherDay(forecast, today)) {
        char temps[24];
        pim::ui::formatHighLow(day->high, day->low, weather.temperature, temps, sizeof(temps));
        line.value = temps;
      }
      out.push_back(std::move(line));
      return;
    }
    --index;
  }
  if (index >= warnings.size()) return;
  const pim::ui::RainWarning& warning = warnings[index];
  line.label = titleOf(warning.item);
  line.mark = pim::ui::RowMark::Rain;
  pim::ui::RowWhen when;
  when.kind = warning.startTime == pim::ItemSummary::kNoTime ? pim::ui::RowWhen::Kind::Date
              : warning.date == today                        ? pim::ui::RowWhen::Kind::Time
                                                             : pim::ui::RowWhen::Kind::DateTime;
  when.date = warning.date;
  when.minute = warning.startTime == pim::ItemSummary::kNoTime ? 0 : warning.startTime;
  char value[48];
  std::snprintf(value, sizeof(value), "%u%% %s", warning.chance, whenText(when).c_str());
  line.value = value;
  line.tap = Tap::Item;
  line.screen = PimNavigation::kScreenEventView;
  line.item = warning.item;
  line.date = warning.occurrence;  // the occurrence holding the warned day
  out.push_back(std::move(line));
}

void TodayScreen::onLineEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<TodayScreen*>(user);
  if (!self->linesDrawn || event.value < 0) return;
  const auto index = static_cast<size_t>(event.value);
  if (index < self->lines.size()) self->openLine(index);
}

void TodayScreen::openLine(const size_t index) {
  const Line line = lines[index];  // a copy: opening may change the lines
  if (line.tap == Tap::None) return;
  app.clearTapFlash();
  switch (line.tap) {
    case Tap::Item:
      PimNavigation::openItem(renderer, mappedInput, static_cast<PimNavigation::ScreenKind>(line.screen),
                              pim::ui::AppSlot::Home, line.item, line.date);
      return;
    case Tap::Day:
      PimNavigation::openItem(renderer, mappedInput, PimNavigation::kScreenCalendar, pim::ui::AppSlot::Calendar,
                              pim::RecordId{}, line.date);
      return;
    case Tap::App:
      PimNavigation::openApp(renderer, mappedInput, static_cast<pim::ui::AppSlot>(line.screen));
      return;
    case Tap::Book:
      activityManager.goToReader(bookPath);
      return;
    case Tap::Library:
      activityManager.goToLibrary();
      return;
    case Tap::QuickNote:
      if (PIM_SERVICE.isOpen()) newNote(PIM_SERVICE.store().defaultNotebook());
      return;
    case Tap::Notebook:
      // Notes' notebook for this session (it is not saved), as the picker sets it.
      PIM_SERVICE.pickNotebook(pim::ui::AppSlot::Notes, line.item);
      PimNavigation::openApp(renderer, mappedInput, pim::ui::AppSlot::Notes);
      return;
    case Tap::Weather:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenWeather);
      return;
    case Tap::None:
      return;
  }
}

#endif  // CROSSPDA_PIM
