#pragma once

#if CROSSPDA_PIM

#include <FreeInkUIIcon.h>
#include <PimWeatherView.h>

// Weather pieces the organiser's screens share (spec pim-weather): the
// weather icons, defined once here, and the default place's cached
// forecast for the Calendar, event views and Today.
namespace pim_weather {

// The symbol's 20 px or 40 px icon; an empty BitmapRef for None.
freeink::ui::BitmapRef symbolIcon(pim::ui::WeatherSymbol symbol, bool large = false);

// The marks before weather details, 20 px; NoForecast is 40 px.
enum class WeatherMark : uint8_t {
  Sunrise,
  Sunset,
  Wind,
  Pressure,
  Humidity,
  DewPoint,
  FeelsLike,
  Visibility,
  Umbrella,
  Uv,
  Age,
  Cloud,
  NoForecast,
};
freeink::ui::BitmapRef markIcon(WeatherMark mark);

// Whether weather shows anywhere: a source is on and a place is saved.
bool weatherOn();
// Loop task (reads the card): the default place's cached forecast. False,
// and `out` cleared, when weather is off or nothing is cached.
bool loadDefaultForecast(pim::ui::Forecast& out);

}  // namespace pim_weather

#endif  // CROSSPDA_PIM
