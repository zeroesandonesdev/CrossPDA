#if CROSSPDA_PIM

#include "WeatherScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimDateFormat.h>
#include <PimFrameLayout.h>
#include <PimList.h>
#include <PimRecurrence.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <utility>

#include "PimNavigation.h"
#include "PimRowText.h"
#include "PimService.h"
#include "PimWeatherShared.h"
#include "WeatherPlacesScreen.h"

namespace fui = freeink::ui;
using pim::ui::WeatherHour;
using pim_time::DeviceLocalTime;

namespace {

constexpr int16_t kSide = 16;
constexpr int16_t kGap = 8;
constexpr int16_t kRuleWidth = 2;
constexpr int16_t kIconGap = 8;

const pim::ui::DateNames& names() { return pim::ui::kEnglishDateNames; }

using pim_weather::WeatherMark;
fui::BitmapRef icon(const WeatherMark mark) { return pim_weather::markIcon(mark); }

// The view row's labels, existing strings only (flash budget).
const char* viewName(const int index) {
  switch (index) {
    case 0:
      return tr(STR_PIM_TODAY);
    case 1:
      return tr(STR_PIM_VIEW_DAY);
    case 2:
      return tr(STR_PIM_VIEW_WEEK);
    default:
      return tr(STR_DETAILS);
  }
}

// "Sat 08:00", or "08:00" today.
void hourText(const pim::ui::LocalTime& time, const pim::ui::Forecast& forecast, const int hour, const uint32_t today,
              char* out, const size_t size) {
  pim::ui::formatWhenAt(pim::ui::hourTime(forecast, hour), time, today, pim_rows::clock24h(), names(), out, size);
}

// Clock time of `seconds` since 1970 (sunrise, sunset).
void clockText(const pim::ui::LocalTime& time, const int64_t seconds, char* out, const size_t size) {
  uint32_t date = 0;
  uint16_t minute = 0;
  time.split(seconds * 1000, date, minute);
  pim::ui::formatTime(out, size, minute, pim_rows::clock24h(), names());
}

}  // namespace

WeatherScreen::WeatherScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimScreen("PimWeather", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* WeatherScreen::title() const { return tr(STR_PIM_WEATHER); }

const char* WeatherScreen::pickerLabel() const {
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  return place < weather.places.size() ? weather.places[place].name.c_str() : tr(STR_PIM_SEARCH_DOTS);
}

void WeatherScreen::onEnterScreen() {
  app.on(kViewRowAction, &WeatherScreen::onViewRowEvent, this);
  app.on(kRowAction, &WeatherScreen::onRowEvent, this);
  app.on(kPlacesAction, &WeatherScreen::onPlacesEvent, this);
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  const auto rowsHeight = static_cast<int16_t>(frame.content.height - pim::ui::kMinTouchSize);
  perPage = std::max<uint8_t>(
      1, std::min<uint8_t>(pim::ui::listRowsPerPage(PIM_SERVICE.settings().appearance.density, rowsHeight), kMaxRows));
  load(PIM_SERVICE.settings().weather.defaultPlace);
}

void WeatherScreen::loop() {
  if (updating && pim_weather::jobState() != pim_weather::JobState::Running) {
    const pim_weather::JobState state = pim_weather::jobState();
    pim_weather::clearJob();
    {
      RenderLock lock;
      updating = false;
      lastUpdate = state;
    }
    load(place);  // the new forecast, if one came
    // Why it failed shows on Now.
    if (problemText(state) != nullptr && view != View::Now) show(View::Now);
  }
  PimScreen::loop();
}

void WeatherScreen::onExit() {
  if (updating) {
    pim_weather::stopJob(WeatherPlacesScreen::kStopWaitMs);
    pim_weather::clearJob();
  }
  PimScreen::onExit();
}

void WeatherScreen::load(size_t index) {
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  if (index >= weather.places.size()) index = 0;
  pim::ui::Forecast got;
  const unsigned long start = millis();
  bool have = false;
  if (weather.source != pim::ui::WeatherSource::Off && index < weather.places.size()) {
    have = pim_weather::readCachedForecast(weather.places[index].latitude, weather.places[index].longitude, got);
  }
  LOG_DBG("PIM", "Weather: forecast %s in %lu ms", have ? "read" : "missing", millis() - start);
  uint32_t date = 0;
  uint32_t seconds = 0;
  PIM_SERVICE.localNow(date, seconds);
  {
    RenderLock lock;
    place = index;
    hasForecast = have;
    forecast = std::move(got);
    nowMs = PIM_SERVICE.nowMs();
    today = date;
  }
  // Another place's hours differ: its details start from Now.
  show(hasForecast && view != View::Details ? view : View::Now, day);
}

void WeatherScreen::show(const View to, const uint32_t date, const int hour) {
  int first = 0;
  int count = 0;
  int detail = -1;
  if (hasForecast) {
    const int hours = static_cast<int>(forecast.hours.size());
    const int now = pim::ui::nearestHour(forecast, nowMs);
    switch (to) {
      case View::Hours:
        if (date != 0) {
          const DeviceLocalTime time;
          pim::ui::hoursOfDay(forecast, time, date, first, count);
        } else if (now >= 0) {
          first = now;
          count = std::min(hours - now, static_cast<int>(kNextHours));
        }
        break;
      case View::Week: {
        // From today, as the days are local dates.
        while (first < static_cast<int>(forecast.days.size()) && forecast.days[first].date < today) ++first;
        count = std::min(static_cast<int>(forecast.days.size()) - first, static_cast<int>(kWeekDays));
        break;
      }
      case View::Details: {
        detail = hour >= 0 && hour < hours ? hour : now;
        DetailLine lines[kMaxDetails];
        count = detail >= 0 ? static_cast<int>(detailLines(detail, lines)) : 0;
        break;
      }
      case View::Now:
        break;
    }
  }
  {
    RenderLock lock;
    view = to;
    day = to == View::Hours ? date : 0;
    detailFromHours = false;
    detailHour = detail;
    rangeFirst = first;
    rangeCount = std::max(count, 0);
    pageFirst = 0;
    rowsDrawn = false;
  }
  app.clearTapFlash();
  requestUpdate();
}

void WeatherScreen::turn(const int direction) {
  if (view == View::Now) return;
  const int to = pageFirst + direction * perPage;
  if (to < 0 || to >= rangeCount) return;
  {
    RenderLock lock;
    pageFirst = to;
    rowsDrawn = false;
  }
  app.clearTapFlash();
  requestUpdate();
}

const char* WeatherScreen::actionLabel(const uint8_t index) const {
  switch (index) {
    case 0:
      return tr(STR_PIM_PREVIOUS);
    case 1:
      return tr(STR_UPDATE);
    default:
      return tr(STR_PIM_NEXT);
  }
}

bool WeatherScreen::actionEnabled(const uint8_t index) const {
  if (index == 1) {
    const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
    return !updating && !pim_weather::busy() && pim::ui::fetchesOnDevice(weather) && !weather.places.empty();
  }
  if (view == View::Now) return false;
  return index == 0 ? pageFirst > 0 : pageFirst + perPage < rangeCount;
}

void WeatherScreen::onAction(const uint8_t index) {
  if (index == 1) {
    startUpdate();
    return;
  }
  turn(index == 0 ? -1 : 1);
}

bool WeatherScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action == pim::ui::ButtonAction::Previous || action == pim::ui::ButtonAction::Next) {
    turn(action == pim::ui::ButtonAction::Next ? 1 : -1);
    return true;
  }
  return false;
}

// Back first leaves an hour's details for its hours, and a day's hours for
// the 7 days, then closes.
bool WeatherScreen::onBack() {
  if (view == View::Details && detailFromHours) {
    // The page of hours that holds the hour shown.
    const int hour = detailHour;
    show(View::Hours, day);
    if (hour >= rangeFirst && hour < rangeFirst + rangeCount) {
      RenderLock lock;
      pageFirst = (hour - rangeFirst) / perPage * perPage;
    }
    return true;
  }
  if (view == View::Hours && day != 0) {
    show(View::Week);
    return true;
  }
  return false;
}

void WeatherScreen::startUpdate() {
  if (updating || pim_weather::busy()) return;
  const pim_weather::JobState state = pim_weather::startRefresh();
  if (state == pim_weather::JobState::Busy) return;
  {
    RenderLock lock;
    updating = state == pim_weather::JobState::Running;
    lastUpdate = state;
  }
  if (state == pim_weather::JobState::Done) {
    load(place);
    return;
  }
  if (!updating && view != View::Now) {
    show(View::Now);  // why it failed shows on Now
    return;
  }
  app.clearTapFlash();
  requestUpdate();
}

// A failed update, shown with the forecast instead of a popup (spec
// pim-offline): Offline, or the places screen's failure text; none for a
// good one.
const char* WeatherScreen::problemText(const pim_weather::JobState state) {
  using pim_weather::JobState;
  if (state == JobState::Done || state == JobState::Idle || state == JobState::Busy || state == JobState::Running) {
    return nullptr;
  }
  if (state == JobState::NoWifi) return tr(STR_PIM_OFFLINE);
  return WeatherPlacesScreen::failureText(state, false);
}

void WeatherScreen::openPlaces() {
  app.clearTapFlash();
  PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenWeatherPlaces);
}

// The saved places, then Search... for the place list (spec "Saved places").
void WeatherScreen::onNotebookPicker() {
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  const size_t count = std::min(weather.places.size(), pim::ui::kMaxWeatherPlaces);
  if (count == 0) {
    openPlaces();
    return;
  }
  const char* labels[pim::ui::kMaxWeatherPlaces + 1];
  for (size_t i = 0; i < count; ++i) labels[i] = weather.places[i].name.c_str();
  labels[count] = tr(STR_PIM_SEARCH_DOTS);
  showOptions(tr(STR_PIM_WEATHER), labels, static_cast<int>(count + 1), static_cast<int>(place),
              [this, count](const int choice) {
                if (choice < 0) return;
                if (static_cast<size_t>(choice) >= count) {
                  openPlaces();
                } else {
                  load(static_cast<size_t>(choice));
                }
              });
}

size_t WeatherScreen::detailLines(const int hour, DetailLine (&out)[kMaxDetails]) const {
  const pim::ui::WeatherSettings& settings = PIM_SERVICE.settings().weather;
  const WeatherHour& at = forecast.hours[hour];
  size_t count = 0;
  const auto add = [&](const WeatherMark mark) -> char* {
    out[count].icon = icon(mark);
    out[count].text[0] = '\0';
    return out[count++].text;
  };
  constexpr size_t kText = sizeof(DetailLine::text);
  // The hour and its temperature first.
  char value[24];
  out[count].icon = pim_weather::symbolIcon(pim::ui::weatherSymbol(at.code, at.isDay));
  const DeviceLocalTime time;
  hourText(time, forecast, hour, today, value, sizeof(value));
  char temperature[16];
  pim::ui::formatTemperature(at.temperature, settings.temperature, true, temperature, sizeof(temperature));
  std::snprintf(out[count++].text, kText, "%s  %s", value, temperature);
  // The hour's day, for its sunrise and sunset.
  uint32_t date = 0;
  uint16_t minute = 0;
  time.split(pim::ui::hourTime(forecast, hour), date, minute);
  if (const pim::ui::WeatherDay* dayOf = pim::ui::weatherDay(forecast, date)) {
    if (dayOf->sunrise != 0) clockText(time, dayOf->sunrise, add(WeatherMark::Sunrise), kText);
    if (dayOf->sunset != 0) clockText(time, dayOf->sunset, add(WeatherMark::Sunset), kText);
  }
  if (at.feelsLike != pim::ui::kNoTemperature) {
    pim::ui::formatTemperature(at.feelsLike, settings.temperature, true, value, sizeof(value));
    std::snprintf(add(WeatherMark::FeelsLike), kText, tr(STR_PIM_FEELS_LIKE_FORMAT), value);
  }
  if (at.rainChance != pim::ui::kNoValue8 || at.rain != pim::ui::kNoValue16) {
    pim::ui::formatRain(at.rain, value, sizeof(value));
    std::snprintf(add(WeatherMark::Umbrella), kText, "%u%%  %s",
                  at.rainChance == pim::ui::kNoValue8 ? 0 : at.rainChance, value);
  }
  if (at.wind != pim::ui::kNoValue16) {
    pim::ui::formatWind(at.wind, settings.wind, value, sizeof(value));
    char* text = add(WeatherMark::Wind);
    const int used = std::snprintf(text, kText, "%s %s", value, pim::ui::compassPoint(at.windDirection));
    if (at.gusts != pim::ui::kNoValue16 && used > 0 && static_cast<size_t>(used) < kText) {
      pim::ui::formatWind(at.gusts, settings.wind, value, sizeof(value));
      std::snprintf(text + used, kText - used, " (%s)", value);  // gusts
    }
  }
  if (at.uvIndex != pim::ui::kNoValue8) {
    std::snprintf(add(WeatherMark::Uv), kText, "UV %u", (at.uvIndex + 5u) / 10u);
  }
  if (at.pressure != pim::ui::kNoValue16) {
    std::snprintf(add(WeatherMark::Pressure), kText, "%u hPa", (at.pressure + 5u) / 10u);
  }
  if (at.humidity != pim::ui::kNoValue8) std::snprintf(add(WeatherMark::Humidity), kText, "%u%%", at.humidity);
  if (at.dewPoint != pim::ui::kNoTemperature) {
    pim::ui::formatTemperature(at.dewPoint, settings.temperature, true, add(WeatherMark::DewPoint), kText);
  }
  if (at.visibility != pim::ui::kNoValue16) {
    // Visibility in units of 10 m: metres below 1 km, then km.
    const unsigned metres = at.visibility * 10u;
    char* text = add(WeatherMark::Visibility);
    if (metres < 1000) {
      std::snprintf(text, kText, "%u m", metres);
    } else {
      std::snprintf(text, kText, "%u km", (metres + 500) / 1000);
    }
  }
  if (at.cloudCover != pim::ui::kNoValue8) std::snprintf(add(WeatherMark::Cloud), kText, "%u%%", at.cloudCover);
  return count;
}

void WeatherScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const fui::Rect row{content.x, static_cast<int16_t>(content.bottom() - pim::ui::kMinTouchSize), content.width,
                      pim::ui::kMinTouchSize};
  drawViewRow(screen, row);
  const fui::Rect area{content.x, content.y, content.width, static_cast<int16_t>(row.y - content.y)};
  if (view == View::Now || !hasForecast) {
    drawNow(screen, area);
  } else {
    drawRows(screen, area);
  }
}

void WeatherScreen::drawViewRow(UiScreen& screen, const fui::Rect row) const {
  const fui::ThemeTokens& theme = screen.theme();
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.selected.background = fui::Paint::solid(fui::Color::Black);
  styles.selected.foreground = fui::Paint::solid(fui::Color::White);
  styles.active = styles.selected;
  constexpr int kViews = 4;
  for (int i = 0; i < kViews; ++i) {
    fui::ButtonProps button;
    button.label = viewName(i);
    button.action = kViewRowAction;
    button.value = static_cast<int16_t>(i);
    button.state = static_cast<int>(view) == i ? fui::StateSelected : fui::StateNormal;
    button.styles = styles;
    button.borderEdges = fui::EdgesNone;
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.text.font = theme.fontBody;
    button.text.align = fui::TextAlign::Center;
    const auto x = static_cast<int16_t>(row.x + row.width * i / kViews);
    const auto right = static_cast<int16_t>(row.x + row.width * (i + 1) / kViews);
    const fui::Rect rect{x, static_cast<int16_t>(row.y + kRuleWidth), static_cast<int16_t>(right - x),
                         static_cast<int16_t>(row.height - kRuleWidth)};
    screen.button(button, rect);
    if (!hasForecast && i > 0) greyOut(rect);
  }
  screen.target().fill(fui::Rect{row.x, row.y, row.width, kRuleWidth}, fui::Paint::solid(fui::Color::Black));
}

// Now: the symbol and temperature, feels like, the rain answer, the day's
// high, the wind and the forecast's age. Without a forecast: None, or
// Search... when no place is saved, or Disabled when weather is off.
void WeatherScreen::drawNow(UiScreen& screen, const fui::Rect area) const {
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();
  const pim::ui::WeatherSettings& settings = PIM_SERVICE.settings().weather;
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const auto left = static_cast<int16_t>(area.x + kSide);
  const auto width = static_cast<int16_t>(area.width - 2 * kSide);
  const fui::TextStyle body = theme.bodyText;
  const int16_t bodyHeight = target.lineHeight(body.font);
  auto y = static_cast<int16_t>(area.y + kGap * 2);
  const int hour = hasForecast ? pim::ui::nearestHour(forecast, nowMs) : -1;

  if (hour < 0) {
    fui::TextStyle centred = body;
    centred.align = fui::TextAlign::Center;
    if (settings.source == pim::ui::WeatherSource::Off) {
      target.text(fui::Rect{area.x, y, area.width, bodyHeight}, tr(STR_DISABLED), centred);
      return;
    }
    if (settings.places.empty()) {
      fui::ButtonProps search;
      search.label = tr(STR_PIM_SEARCH_DOTS);
      search.action = kPlacesAction;
      search.minTouchSize = pim::ui::kMinTouchSize;
      search.text.font = theme.fontBody;
      search.text.align = fui::TextAlign::Left;
      screen.button(search, fui::Rect{area.x, area.y, area.width, pim::ui::kMinTouchSize});
      return;
    }
    const fui::BitmapRef none = icon(WeatherMark::NoForecast);
    target.bitmap(fui::Rect{static_cast<int16_t>(area.x + (area.width - none.width) / 2), y,
                            static_cast<int16_t>(none.width), static_cast<int16_t>(none.height)},
                  none, fui::BitmapMode::Center, ink);
    y = static_cast<int16_t>(y + none.height + kGap);
    const char* why = tr(STR_NONE_OPT);
    if (updating) {
      why = tr(STR_LOADING);
    } else if (lastUpdate == pim_weather::JobState::NoWifi) {
      why = tr(STR_PIM_WEATHER_NEEDS_WIFI);
    } else if (problemText(lastUpdate) != nullptr) {
      why = problemText(lastUpdate);
    }
    target.text(fui::Rect{area.x, y, area.width, bodyHeight}, why, centred);
    return;
  }

  const WeatherHour& at = forecast.hours[hour];
  char text[96];
  // The symbol and the temperature, large.
  const fui::BitmapRef symbol = pim_weather::symbolIcon(pim::ui::weatherSymbol(at.code, at.isDay), true);
  const int16_t big = 40;
  if (symbol) {
    target.bitmap(fui::Rect{left, y, big, big}, symbol, fui::BitmapMode::Center, ink);
  }
  fui::TextStyle large = theme.titleText;
  large.bold = true;
  const int16_t largeHeight = target.lineHeight(large.font);
  pim::ui::formatTemperature(at.temperature, settings.temperature, true, text, sizeof(text));
  const auto textX = static_cast<int16_t>(left + big + kIconGap * 2);
  target.text(fui::Rect{textX, static_cast<int16_t>(y + (big - largeHeight) / 2),
                        static_cast<int16_t>(left + width - textX), largeHeight},
              text, large);
  y = static_cast<int16_t>(y + big + kGap * 2);

  const DeviceLocalTime time;
  constexpr int16_t kMarkWidth = 20;  // the marks' size: lines without one line up
  const auto line = [&](const fui::BitmapRef& mark, const char* words) {
    pim_rows::drawIconText(target, fui::Rect{left, y, width, bodyHeight}, mark, words, body, kIconGap, kMarkWidth);
    y = static_cast<int16_t>(y + bodyHeight + kGap);
  };
  char value[24];
  if (at.feelsLike != pim::ui::kNoTemperature) {
    pim::ui::formatTemperature(at.feelsLike, settings.temperature, true, value, sizeof(value));
    std::snprintf(text, sizeof(text), tr(STR_PIM_FEELS_LIKE_FORMAT), value);
    line(icon(WeatherMark::FeelsLike), text);
  }
  pim::ui::QuickAnswers answers;
  pim::ui::RainRule rule;
  rule.chance = settings.wetThreshold;
  if (pim::ui::quickAnswers(forecast, time, nowMs, rule, answers)) {
    pim::ui::formatRainAnswer(pim::ui::rainAnswer(forecast, answers, nowMs), time, today, pim_rows::clock24h(), names(),
                              tr(STR_PIM_DRY), tr(STR_PIM_RAIN_FROM_FORMAT), tr(STR_PIM_RAIN_FROM_UNTIL_FORMAT), text,
                              sizeof(text));
    line(icon(WeatherMark::Umbrella), text);
    if (answers.high != pim::ui::kNoTemperature) {
      pim::ui::formatTemperature(answers.high, settings.temperature, true, value, sizeof(value));
      if (answers.highAt != 0) {
        char when[24];
        pim::ui::formatWhenAt(answers.highAt, time, today, pim_rows::clock24h(), names(), when, sizeof(when));
        std::snprintf(text, sizeof(text), tr(STR_PIM_HIGH_AT_FORMAT), value, when);
      } else {
        const pim::ui::WeatherDay* now = pim::ui::weatherDay(forecast, today);
        pim::ui::formatHighLow(answers.high, now != nullptr ? now->low : pim::ui::kNoTemperature, settings.temperature,
                               text, sizeof(text));
      }
      line(fui::BitmapRef{}, text);
    }
  }
  if (at.wind != pim::ui::kNoValue16) {
    pim::ui::formatWind(at.wind, settings.wind, value, sizeof(value));
    std::snprintf(text, sizeof(text), "%s %s", value, pim::ui::compassPoint(at.windDirection));
    line(icon(WeatherMark::Wind), text);
  }
  // The forecast's age (spec "Forecasts work offline from the last fetch"),
  // with Loading or why the last update failed (spec pim-offline).
  pim::ui::formatForecastAge(forecast.fetchedAt, nowMs, tr(STR_PIM_AGE_OLD_FORMAT),
                             updating ? tr(STR_LOADING) : problemText(lastUpdate), text, sizeof(text));
  if (text[0] != '\0') line(icon(WeatherMark::Age), text);
}

// Hours, the 7 days, or an hour's details, a page at a time.
void WeatherScreen::drawRows(UiScreen& screen, const fui::Rect area) {
  rowsDrawn = true;
  const fui::ThemeTokens& theme = screen.theme();
  if (rangeCount == 0) {
    fui::TextStyle style = theme.bodyText;
    style.align = fui::TextAlign::Center;
    screen.target().text(area, tr(STR_NONE_OPT), style);
    return;
  }
  if (view != View::Details) {
    drawTable(screen, area);
  } else {
    // The hour first (bold), then its details; nothing to tap.
    fui::ListItem items[kMaxRows];
    DetailLine lines[kMaxDetails];
    const size_t total = detailLines(detailHour, lines);
    const auto shown = static_cast<size_t>(std::min<int>(perPage, rangeCount - pageFirst));
    size_t count = 0;
    for (size_t i = 0; i < shown && count < kMaxRows; ++i) {
      const size_t line = pageFirst + i;
      if (line >= total) break;
      items[count].label = lines[line].text;
      items[count].icon = lines[line].icon;
      items[count].bold = line == 0;
      items[count].enabled = false;
      ++count;
    }
    fui::ListProps props;
    props.items = items;
    props.count = static_cast<uint16_t>(count);
    props.action = kRowAction;
    props.inputMask = fui::InputTouch;
    props.labelText = theme.bodyText;
    props.rowHeight = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
    props.rowGap = 0;
    props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
    props.scrollIndicator = false;
    screen.list(props);
  }
  LOG_DBG("PIM", "Weather rows drawn; render stack free %u B",
          static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
}

// Hours and the 7 days in columns, sized for the widest values they can
// take, so every row lines up: Hours "08:00 [sym]
// 12° (10°) 60% 0.4 mm"; Week "Sat 13 [sym] 14°/6° 60% 2.1 mm 12 mph". The
// rain amount is left out if the columns don't fit.
void WeatherScreen::drawTable(UiScreen& screen, const fui::Rect area) {
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();
  const pim::ui::WeatherSettings& settings = PIM_SERVICE.settings().weather;
  const pim::ui::TemperatureUnit unit = settings.temperature;
  const bool week = view == View::Week;
  fui::TextStyle style = theme.bodyText;
  const auto widest = [&](std::initializer_list<const char*> samples) {
    int16_t most = 0;
    for (const char* sample : samples) most = std::max(most, target.measureText(style.font, sample, style).width);
    return most;
  };
  // Samples: the longest weekday and clock texts, temperatures to -15° and
  // three-digit °F, 100%, 9.9 and 99 mm, and the wind unit's widest.
  constexpr int kCells = 5;  // after the symbol: the first cell is before it
  char clock[16];
  pim::ui::formatTime(clock, sizeof(clock), 23 * 60 + 58, pim_rows::clock24h(), names());
  char windSample[16];
  pim::ui::formatWind(1999, settings.wind, windSample, sizeof(windSample));
  int16_t widths[kCells + 1] = {};
  // Every weekday name of the language, as the rows write them; today's row
  // is bold, so it is measured bold.
  fui::TextStyle boldStyle = style;
  boldStyle.bold = true;
  for (const char* weekday : names().weekdays) {
    char sample[40];
    if (week) {
      std::snprintf(sample, sizeof(sample), "%s 30", weekday);
    } else {
      std::snprintf(sample, sizeof(sample), "%s %s", weekday, clock);
    }
    const int16_t width = target.measureText(boldStyle.font, sample, boldStyle).width;
    widths[0] = std::max(widths[0], width);
  }
  if (week) {
    widths[1] = widest({"-12\xC2\xB0/-15\xC2\xB0", "100\xC2\xB0/-10\xC2\xB0"});
    widths[2] = widest({"100%"});
    widths[3] = widest({"9.9 mm", "99 mm"});
    widths[4] = widest({windSample});
  } else {
    widths[1] = widest({"-12\xC2\xB0", "100\xC2\xB0"});
    widths[2] = widest({"(-15\xC2\xB0)", "(100\xC2\xB0)"});
    widths[3] = widest({"100%"});
    widths[4] = widest({"9.9 mm", "99 mm"});
  }
  constexpr int16_t kCellGap = 10;
  constexpr int16_t kSymbol = 20;
  const int16_t mmColumn = week ? 3 : 4;
  const auto total = [&](const bool withMm) {
    int sum = kSide * 2 + kSymbol + kCellGap;
    for (int c = 0; c <= kCells; ++c) {
      if (widths[c] == 0 || (c == mmColumn && !withMm)) continue;
      sum += widths[c] + kCellGap;
    }
    return sum;
  };
  const bool withMm = total(true) <= area.width;
  if (!withMm) widths[mmColumn] = 0;

  const int16_t rowHeight = pim::ui::listRowHeight(PIM_SERVICE.settings().appearance.density);
  const auto shown = std::min<int>(perPage, rangeCount - pageFirst);
  const DeviceLocalTime time;
  const fui::Paint rule = fui::Paint::solid(fui::Color::LightGray);
  for (int i = 0; i < shown; ++i) {
    const int index = rangeFirst + pageFirst + i;
    const fui::Rect row{area.x, static_cast<int16_t>(area.y + i * rowHeight), area.width, rowHeight};
    if (row.bottom() > area.bottom()) break;
    char cells[kCells + 1][24] = {};
    pim::ui::WeatherSymbol symbol = pim::ui::WeatherSymbol::None;
    bool bold = false;
    if (week) {
      const pim::ui::WeatherDay& at = forecast.days[index];
      std::snprintf(cells[0], sizeof(cells[0]), "%s %u", names().weekdays[pim::weekdayOf(at.date)],
                    static_cast<unsigned>(at.date % 100));
      pim::ui::formatHighLow(at.high, at.low, unit, cells[1], sizeof(cells[1]));
      std::snprintf(cells[2], sizeof(cells[2]), "%u%%", at.rainChance == pim::ui::kNoValue8 ? 0 : at.rainChance);
      pim::ui::formatRain(at.rain, cells[3], sizeof(cells[3]));
      pim::ui::formatWind(at.windMax, settings.wind, cells[4], sizeof(cells[4]));
      symbol = pim::ui::weatherSymbol(at.code);
      bold = at.date == today;
    } else {
      const WeatherHour& at = forecast.hours[index];
      hourText(time, forecast, index, today, cells[0], sizeof(cells[0]));
      pim::ui::formatTemperature(at.temperature, unit, false, cells[1], sizeof(cells[1]));
      char feels[16];
      pim::ui::formatTemperature(at.feelsLike, unit, false, feels, sizeof(feels));
      std::snprintf(cells[2], sizeof(cells[2]), "(%s)", feels);
      std::snprintf(cells[3], sizeof(cells[3]), "%u%%", at.rainChance == pim::ui::kNoValue8 ? 0 : at.rainChance);
      pim::ui::formatRain(at.rain, cells[4], sizeof(cells[4]));
      symbol = pim::ui::weatherSymbol(at.code, at.isDay);
    }
    screen.frame().hit(row, kRowAction, static_cast<int16_t>(index), fui::InputTouch);
    style.bold = bold;
    auto x = static_cast<int16_t>(row.x + kSide);
    for (int c = 0; c <= kCells; ++c) {
      if (widths[c] == 0) continue;
      style.align = c == 0 ? fui::TextAlign::Left : fui::TextAlign::Right;
      target.text(fui::Rect{x, row.y, widths[c], row.height}, cells[c], style);
      x = static_cast<int16_t>(x + widths[c] + kCellGap);
      if (c == 0) {
        // The symbol after the day or hour.
        const fui::BitmapRef icon = pim_weather::symbolIcon(symbol);
        if (icon) {
          target.bitmap(fui::Rect{x, static_cast<int16_t>(row.y + (row.height - kSymbol) / 2), kSymbol, kSymbol}, icon,
                        fui::BitmapMode::Center, fui::Paint::solid(fui::Color::Black));
        }
        x = static_cast<int16_t>(x + kSymbol + kCellGap);
      }
    }
    target.fill(fui::Rect{row.x, static_cast<int16_t>(row.bottom() - 1), row.width, 1}, rule);
  }
}

void WeatherScreen::tapRow(const int value) {
  if (!hasForecast || value < 0) return;
  if (view == View::Hours) {
    // The hour's details; Back returns to these hours.
    const uint32_t from = day;
    show(View::Details, from, value);
    {
      RenderLock lock;
      day = from;
      detailFromHours = true;
    }
  } else if (view == View::Week && value < static_cast<int>(forecast.days.size())) {
    show(View::Hours, forecast.days[value].date);
  }
}

void WeatherScreen::onViewRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<WeatherScreen*>(user);
  if (!self->hasForecast && event.value > 0) return;
  self->show(static_cast<View>(std::clamp<int>(event.value, 0, 3)));
}

void WeatherScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<WeatherScreen*>(user);
  if (!self->rowsDrawn) return;
  self->tapRow(event.value);
}

void WeatherScreen::onPlacesEvent(const fui::ActionEvent& /*event*/, void* user) {
  static_cast<WeatherScreen*>(user)->openPlaces();
}

#endif  // CROSSPDA_PIM
