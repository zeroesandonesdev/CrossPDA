#if CROSSPDA_PIM

#include "WeatherPlacesScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimFrameLayout.h>
#include <PimWeatherView.h>

#include <algorithm>
#include <cstdio>

#include "PimEditorActivity.h"
#include "PimService.h"
#include "PimWeatherFetch.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;

}  // namespace

WeatherPlacesScreen::WeatherPlacesScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimScreen("PimWeatherPlaces", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* WeatherPlacesScreen::title() const { return tr(STR_PIM_WEATHER); }

void WeatherPlacesScreen::onEnterScreen() {
  app.on(kRowAction, &WeatherPlacesScreen::onRowEvent, this);
  app.on(kSearchAction, &WeatherPlacesScreen::onSearchEvent, this);
  loadPlaceInfo();
}

// Each saved place's last forecast, read from the card: "12°C · 5 h old",
// after Default on the default place (spec pim-offline "Place search
// offline": saved places still show their last forecasts).
void WeatherPlacesScreen::loadPlaceInfo() {
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  const int64_t now = PIM_SERVICE.nowMs();
  pim::PVector<pim::PString> info;
  info.reserve(weather.places.size());
  for (size_t i = 0; i < weather.places.size(); ++i) {
    char text[64] = "";
    pim::ui::Forecast forecast;
    if (weather.source != pim::ui::WeatherSource::Off &&
        pim_weather::readCachedForecast(weather.places[i].latitude, weather.places[i].longitude, forecast)) {
      const int hour = pim::ui::nearestHour(forecast, now);
      char temperature[16] = "";
      if (hour >= 0) {
        pim::ui::formatTemperature(forecast.hours[hour].temperature, weather.temperature, true, temperature,
                                   sizeof(temperature));
      }
      // Without a reading for now, the age alone.
      char age[48];
      pim::ui::formatForecastAge(forecast.fetchedAt, now, tr(STR_PIM_AGE_OLD_FORMAT), nullptr, age, sizeof(age));
      pim::ui::joinWithDot(temperature, age, text, sizeof(text));
    }
    pim::PString line;
    if (i == weather.defaultPlace) {
      line = tr(STR_DEFAULT_VALUE);
      if (text[0] != '\0') line.append(" \xC2\xB7 ");
    }
    line.append(text);
    info.push_back(std::move(line));
  }
  {
    RenderLock lock;
    placeInfo.swap(info);
    rowsDrawn = false;
  }
}

void WeatherPlacesScreen::loop() {
  if (waiting != Waiting::None) {
    const pim_weather::JobState state = pim_weather::jobState();
    if (state != pim_weather::JobState::Running) finishJob(state);
  }
  if (searchQueued && !pim_weather::busy()) {
    {
      RenderLock lock;
      searchQueued = false;
    }
    startSearch();
  }
  PimScreen::loop();
}

void WeatherPlacesScreen::onExit() {
  // The job holds no pointer to this screen; cancelling keeps it from
  // using the network for a screen that is gone.
  pim_weather::stopJob(kStopWaitMs);
  pim_weather::clearJob();
  PimScreen::onExit();
}

const char* WeatherPlacesScreen::actionLabel(uint8_t /*index*/) const { return tr(STR_UPDATE); }

bool WeatherPlacesScreen::actionEnabled(uint8_t /*index*/) const {
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  return waiting == Waiting::None && !pim_weather::busy() && pim::ui::fetchesOnDevice(weather) &&
         !weather.places.empty();
}

void WeatherPlacesScreen::onAction(uint8_t /*index*/) {
  if (waiting != Waiting::None || pim_weather::busy()) return;
  started(pim_weather::startRefresh(), Waiting::Fetch);
}

// Low battery and other failures read Connection Failed.
const char* WeatherPlacesScreen::failureText(const pim_weather::JobState state, const bool search) {
  if (state == pim_weather::JobState::NoWifi) {
    return search ? tr(STR_PIM_PLACE_SEARCH_NEEDS_WIFI) : tr(STR_PIM_WEATHER_NEEDS_WIFI);
  }
  if (state == pim_weather::JobState::NoMemory && search) return tr(STR_LIBRARY_SEARCH_UNAVAILABLE);
  return tr(STR_CONNECTION_FAILED);
}

void WeatherPlacesScreen::started(const pim_weather::JobState state, const Waiting kind) {
  using pim_weather::JobState;
  if (state == JobState::Running) {
    RenderLock lock;
    waiting = kind;
    if (kind == Waiting::Search) note = tr(STR_LOADING);
    if (kind == Waiting::Fetch) lastFetch = JobState::Running;
  } else if (kind == Waiting::Search) {
    RenderLock lock;
    note = state == JobState::Busy ? tr(STR_LOADING) : failureText(state, true);
    searchQueued = state == JobState::Busy;
  } else if (state != JobState::Busy) {
    RenderLock lock;
    lastFetch = state;
  }
  redraw();
}

void WeatherPlacesScreen::finishJob(const pim_weather::JobState state) {
  using pim_weather::JobState;
  const Waiting kind = waiting;
  pim::PVector<pim::ui::PlaceResult> got;
  if (kind == Waiting::Search && state == JobState::Done) pim_weather::takeSearchResults(got);
  pim_weather::clearJob();
  if (kind == Waiting::Fetch) {
    {
      RenderLock lock;
      waiting = Waiting::None;
      lastFetch = state;
    }
    loadPlaceInfo();  // the new ages
    redraw();
    return;
  }
  // Results for a search left (Back) or replaced by a newer one are dropped.
  if (query.empty() || searchQueued) got.clear();
  pim::PVector<pim::PString> labels;
  labels.reserve(got.size());
  for (const pim::ui::PlaceResult& place : got) {
    pim::PString label = place.name;
    if (!place.region.empty()) {
      label.append(", ");
      label.append(place.region);
    }
    labels.push_back(std::move(label));
  }
  {
    RenderLock lock;
    waiting = Waiting::None;
    if (!searchQueued && !query.empty()) {
      if (state != JobState::Done) {
        note = failureText(state, true);
      } else {
        note = got.empty() ? tr(STR_PIM_NOTHING_FOUND) : nullptr;
      }
    }
    results.swap(got);
    resultLabels.swap(labels);
    rowsDrawn = false;
  }
  redraw();
}

// Update's end on the places list: none when it worked.
const char* WeatherPlacesScreen::fetchText(const pim_weather::JobState state) {
  using pim_weather::JobState;
  if (state == JobState::Idle || state == JobState::Done || state == JobState::Running || state == JobState::Busy) {
    return nullptr;
  }
  return failureText(state, false);
}

void WeatherPlacesScreen::redraw() {
  app.clearTapFlash();
  requestUpdate();
}

void WeatherPlacesScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  rowsDrawn = true;
  const fui::ThemeTokens& theme = screen.theme();
  char searchText[96];
  if (query.empty()) {
    snprintf(searchText, sizeof(searchText), "%s", tr(STR_PIM_SEARCH_DOTS));
  } else {
    snprintf(searchText, sizeof(searchText), tr(STR_PIM_SEARCH_FORMAT), query.c_str());
  }
  fui::ButtonProps search;
  search.label = searchText;
  search.action = kSearchAction;
  search.minTouchSize = pim::ui::kMinTouchSize;
  search.text.font = theme.fontBody;
  search.text.align = fui::TextAlign::Left;
  const fui::Rect searchRect = screen.takeTop(kRowHeight);
  screen.button(search, searchRect);

  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  // A full list takes no more places: the search row is greyed.
  if (query.empty() && weather.places.size() >= pim::ui::kMaxWeatherPlaces) greyOut(searchRect);
  const char* empty = nullptr;
  size_t count = 0;
  if (query.empty()) {
    count = weather.places.size();
    // Update's progress or why it failed, under the search row (spec pim-offline).
    const char* status = lastFetch == pim_weather::JobState::Running ? tr(STR_LOADING) : fetchText(lastFetch);
    if (status != nullptr && count > 0) {
      fui::TextStyle style = theme.bodyText;
      style.align = fui::TextAlign::Center;
      screen.target().text(screen.takeTop(kRowHeight), status, style);
    }
  } else if (note != nullptr) {
    empty = note;
  } else {
    count = results.size();
  }
  if (count == 0) {
    if (empty == nullptr) return;  // no places yet: the search row invites one
    fui::TextStyle style = theme.bodyText;
    style.align = fui::TextAlign::Center;
    screen.target().text(screen.takeTop(content.height), empty, style);
    return;
  }
  count = std::min<size_t>(count, kMaxRows);
  fui::ListItem items[kMaxRows];
  for (size_t i = 0; i < count; ++i) {
    fui::ListItem& item = items[i];
    item.actionValue = static_cast<int16_t>(i);
    if (query.empty()) {
      item.label = weather.places[i].name.c_str();
      if (i < placeInfo.size() && !placeInfo[i].empty()) {
        item.value = placeInfo[i].c_str();
      } else if (i == weather.defaultPlace) {
        item.value = tr(STR_DEFAULT_VALUE);
      }
    } else {
      item.label = resultLabels[i].c_str();
    }
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(count);
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = theme.bodyText;
  props.rowHeight = kRowHeight;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.list(props);
}

void WeatherPlacesScreen::typeQuery() {
  askSearchText(query, [this](const pim::PString& typed) {
    {
      RenderLock lock;
      query = typed;
      note = nullptr;
      searchQueued = false;
      results.clear();
      resultLabels.clear();
      rowsDrawn = false;
    }
    if (typed.empty()) {
      redraw();
    } else if (PIM_SERVICE.settings().weather.source == pim::ui::WeatherSource::Off) {
      // Weather is off: no requests at all.
      {
        RenderLock lock;
        note = tr(STR_DISABLED);
      }
      redraw();
    } else {
      startSearch();
    }
  });
}

void WeatherPlacesScreen::startSearch() {
  started(pim_weather::startSearch(query.c_str(), query.size()), Waiting::Search);
}

void WeatherPlacesScreen::showPlaces() {
  {
    RenderLock lock;
    query.clear();
    note = nullptr;
    searchQueued = false;
    results.clear();
    resultLabels.clear();
    rowsDrawn = false;
  }
  redraw();
}

// Back first leaves a search, then closes.
bool WeatherPlacesScreen::onBack() {
  if (!query.empty()) {
    showPlaces();
    return true;
  }
  return false;
}

void WeatherPlacesScreen::saveWeather(const pim::ui::WeatherSettings& changed) {
  if (!PIM_SERVICE.setWeather(changed)) LOG_ERR("PIM", "Weather settings not saved");
  loadPlaceInfo();
  redraw();
}

void WeatherPlacesScreen::savePlace(const size_t index) {
  if (index >= results.size()) return;
  const pim::ui::PlaceResult& place = results[index];
  const int32_t latitude = place.latitude;
  const int32_t longitude = place.longitude;
  pim::ui::WeatherSettings changed = PIM_SERVICE.settings().weather;
  // A position already saved is not added twice; the list shows it.
  if (pim::ui::findPlace(changed, latitude, longitude) < 0) {
    if (!pim::ui::addPlace(changed, place.name.c_str(), place.name.size(), latitude, longitude)) {
      LOG_INF("PIM", "Place not added (list full?)");
      return;
    }
    if (!PIM_SERVICE.setWeather(changed)) LOG_ERR("PIM", "Weather settings not saved");
    loadPlaceInfo();
    if (pim::ui::fetchesOnDevice(changed)) started(pim_weather::startPlaceFetch(latitude, longitude), Waiting::Fetch);
  }
  showPlaces();
}

void WeatherPlacesScreen::choosePlaceAction(const size_t index) {
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  if (index >= weather.places.size()) return;
  // The popup copies the labels.
  const char* labels[] = {tr(STR_DEFAULT_VALUE), tr(STR_PIM_MOVE_UP), tr(STR_PIM_MOVE_DOWN), tr(STR_RENAME),
                          tr(STR_DELETE)};
  // Default is highlighted only on the default place.
  const int current = index == weather.defaultPlace ? 0 : -1;
  showOptions(weather.places[index].name.c_str(), labels, 5, current, [this, index](const int choice) {
    pim::ui::WeatherSettings changed = PIM_SERVICE.settings().weather;
    bool done = false;
    switch (choice) {
      case 0:
        done = pim::ui::setDefaultPlace(changed, index);
        break;
      case 1:
      case 2:
        done = pim::ui::movePlace(changed, index, choice == 1 ? -1 : 1);
        break;
      case 3:
        renamePlace(index);
        return;
      case 4:
        done = pim::ui::removePlace(changed, index);
        break;
      default:
        return;
    }
    if (done) saveWeather(changed);
  });
}

void WeatherPlacesScreen::renamePlace(const size_t index) {
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  if (index >= weather.places.size()) return;
  const pim::PString& name = weather.places[index].name;
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_RENAME),
                                                       std::string(name.c_str(), name.size()),
                                                       PimEditorActivity::Mode::Title, pim::ui::kPlaceNameMax);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: rename keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, index](const ActivityResult& result) {
    if (result.isCancelled || !PIM_SERVICE.isOpen()) return;
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    pim::ui::WeatherSettings changed = PIM_SERVICE.settings().weather;
    if (pim::ui::renamePlace(changed, index, text.c_str(), text.size())) saveWeather(changed);
  });
}

void WeatherPlacesScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<WeatherPlacesScreen*>(user);
  if (!self->rowsDrawn || event.value < 0) return;
  const auto index = static_cast<size_t>(event.value);
  if (self->query.empty()) {
    self->choosePlaceAction(index);
  } else if (self->note == nullptr) {
    self->savePlace(index);
  }
}

void WeatherPlacesScreen::onSearchEvent(const fui::ActionEvent& /*event*/, void* user) {
  auto* self = static_cast<WeatherPlacesScreen*>(user);
  if (self->query.empty() && PIM_SERVICE.settings().weather.places.size() >= pim::ui::kMaxWeatherPlaces) return;
  self->typeQuery();
}

#endif  // CROSSPDA_PIM
