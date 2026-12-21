#pragma once

// What the weather screens and the other organiser screens show of a
// forecast (spec pim-weather): the symbol for a reading, values in the
// user's units, the forecast's age, the plain rain answer, and which saved
// place an event's location names. Text that needs translating comes in
// as format strings.
#include <cstddef>
#include <cstdint>

#include "PimDateFormat.h"
#include "PimSettings.h"
#include "PimWeather.h"

namespace pim::ui {

// One symbol per kind, with night forms where they differ; the screens map
// each to an icon.
enum class WeatherSymbol : uint8_t {
  None,  // no reading
  Sun,
  Moon,
  CloudSun,
  CloudMoon,
  Cloud,
  Fog,
  Drizzle,
  Rain,
  FreezingRain,
  Snow,
  Showers,
  ShowersNight,
  SnowShowers,
  Thunder,
};
constexpr uint8_t kWeatherSymbols = static_cast<uint8_t>(WeatherSymbol::Thunder) + 1;
// `isDay`: 1 day, 0 night; kNoValue8 (days) reads as day.
WeatherSymbol weatherSymbol(uint8_t code, uint8_t isDay = 1);

// Values in the user's units, rounded half away from zero. kNoTemperature
// and kNoValue16 give "--".
// "14°C", or "14°" without the unit.
void formatTemperature(int16_t tenthsC, TemperatureUnit unit, bool withUnit, char* out, size_t size);
// "14°/6°".
void formatHighLow(int16_t high, int16_t low, TemperatureUnit unit, char* out, size_t size);
// "12 mph", "19 km/h", "5 m/s".
void formatWind(uint16_t tenthsKmh, WindUnit unit, char* out, size_t size);
// "0.4 mm" below 10 mm, then "12 mm".
void formatRain(uint16_t tenthsMm, char* out, size_t size);
// "N", "NE" ... "NW" for the direction the wind comes from; "" for none.
const char* compassPoint(uint16_t degrees);
// How old a forecast is: "40 min" below an hour, "5 h" below two days,
// then "3 d". A clock set back reads "0 min".
void formatAge(int64_t fetchedAtMs, int64_t nowMs, char* out, size_t size);
// "first · second", or whichever is not empty; cut to fit without splitting
// a UTF-8 character.
void joinWithDot(const char* first, const char* second, char* out, size_t size);
// The age line for offline states (spec pim-offline): `oldFormat` ("%s old")
// around formatAge's text, then " · " and `status` ("Offline") if given. No
// age when `fetchedAtMs` is 0 (fetched with the clock unset).
void formatForecastAge(int64_t fetchedAtMs, int64_t nowMs, const char* oldFormat, const char* status, char* out,
                       size_t size);
// A day's line for headers: "14°/6°", then " 60%" if it may rain.
void formatDaySummary(const WeatherDay& day, TemperatureUnit unit, char* out, size_t size);

// The saved place whose name is the event's location, ignoring case and
// spaces at either end (spec "Weather for an event's location"); -1 if none.
int matchPlace(const WeatherSettings& settings, const char* location, size_t length);
// Days that show weather: today and the six after it.
bool weatherShownOn(uint32_t today, uint32_t date);

// The rain line of the quick answers, on the forecast's hours: "Dry" with
// no wet hour in the next 24, "Rain from 10:00" when the rain doesn't stop
// within them, otherwise "Rain from 15:00 until 19:00". Rain falling now
// starts at the beginning of the forecast hour `nowMs` falls in.
struct RainAnswer {
  enum class Kind : uint8_t { Dry, From, FromUntil };
  Kind kind = Kind::Dry;
  int64_t from = 0;   // ms
  int64_t until = 0;  // ms; FromUntil only
};
RainAnswer rainAnswer(const Forecast& forecast, const QuickAnswers& answers, int64_t nowMs);
// "15:00" on `today`, otherwise "Sat 15:00".
void formatWhenAt(int64_t ms, const LocalTime& time, uint32_t today, bool clock24h, const DateNames& names, char* out,
                  size_t size);
// The answer as `dry` ("Dry"), through `fromFormat` ("Rain from %s") or
// through `fromUntilFormat` ("Rain from %s until %s").
void formatRainAnswer(const RainAnswer& answer, const LocalTime& time, uint32_t today, bool clock24h,
                      const DateNames& names, const char* dry, const char* fromFormat, const char* fromUntilFormat,
                      char* out, size_t size);

}  // namespace pim::ui
