#if CROSSPDA_PIM

#include "PimWeatherShared.h"

#include "PimService.h"
#include "PimWeatherFetch.h"
#include "PimWeatherIcons.h"

namespace pim_weather {

namespace {

using pim::ui::WeatherSymbol;

// In WeatherSymbol order, None first.
const freeink::Icon* const kSmall[] = {
    nullptr,           &icon_wx_sun_20,     &icon_wx_moon_20,          &icon_wx_cloud_sun_20,    &icon_wx_cloud_moon_20,
    &icon_wx_cloud_20, &icon_wx_fog_20,     &icon_wx_drizzle_20,       &icon_wx_rain_20,         &icon_wx_hail_20,
    &icon_wx_snow_20,  &icon_wx_showers_20, &icon_wx_showers_night_20, &icon_wx_snow_showers_20, &icon_wx_thunder_20,
};
const freeink::Icon* const kLarge[] = {
    nullptr,           &icon_wx_sun_40,     &icon_wx_moon_40,          &icon_wx_cloud_sun_40,    &icon_wx_cloud_moon_40,
    &icon_wx_cloud_40, &icon_wx_fog_40,     &icon_wx_drizzle_40,       &icon_wx_rain_40,         &icon_wx_hail_40,
    &icon_wx_snow_40,  &icon_wx_showers_40, &icon_wx_showers_night_40, &icon_wx_snow_showers_40, &icon_wx_thunder_40,
};
static_assert(sizeof(kSmall) / sizeof(kSmall[0]) == pim::ui::kWeatherSymbols, "an icon per symbol");
static_assert(sizeof(kLarge) / sizeof(kLarge[0]) == pim::ui::kWeatherSymbols, "an icon per symbol");

}  // namespace

freeink::ui::BitmapRef markIcon(const WeatherMark mark) {
  // In WeatherMark order.
  static const freeink::Icon* const kMarks[] = {
      &icon_wx_sunrise_20, &icon_wx_sunset_20, &icon_wx_wind_20,       &icon_wx_pressure_20, &icon_wx_humidity_20,
      &icon_wx_dew_20,     &icon_wx_feels_20,  &icon_wx_visibility_20, &icon_wx_umbrella_20, &icon_wx_uv_20,
      &icon_wx_age_20,     &icon_wx_cloud_20,  &icon_wx_none_40,
  };
  static_assert(sizeof(kMarks) / sizeof(kMarks[0]) == static_cast<size_t>(WeatherMark::NoForecast) + 1,
                "an icon per mark");
  const auto index = static_cast<size_t>(mark);
  return index < sizeof(kMarks) / sizeof(kMarks[0]) ? freeink::ui::bitmapFromIcon(*kMarks[index])
                                                    : freeink::ui::BitmapRef{};
}

freeink::ui::BitmapRef symbolIcon(const WeatherSymbol symbol, const bool large) {
  const auto index = static_cast<uint8_t>(symbol);
  const freeink::Icon* icon = index < pim::ui::kWeatherSymbols ? (large ? kLarge : kSmall)[index] : nullptr;
  return icon != nullptr ? freeink::ui::bitmapFromIcon(*icon) : freeink::ui::BitmapRef{};
}

bool weatherOn() {
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  return weather.source != pim::ui::WeatherSource::Off && !weather.places.empty();
}

bool loadDefaultForecast(pim::ui::Forecast& out) {
  out = pim::ui::Forecast{};
  if (!weatherOn()) return false;
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  const size_t index = weather.defaultPlace < weather.places.size() ? weather.defaultPlace : 0;
  const pim::ui::WeatherPlace& place = weather.places[index];
  if (readCachedForecast(place.latitude, place.longitude, out)) return true;
  out = pim::ui::Forecast{};
  return false;
}

}  // namespace pim_weather

#endif  // CROSSPDA_PIM
