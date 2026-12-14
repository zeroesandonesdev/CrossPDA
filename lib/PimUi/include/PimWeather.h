#pragma once

// Dummy weather (design D40) is on in the emulator, which has no network;
// a device build can set -DCROSSPDA_DEV_WEATHER=1. Release builds never do.
#if !defined(CROSSPDA_DEV_WEATHER) && defined(CROSSPOINT_EMULATOR)
#define CROSSPDA_DEV_WEATHER 1
#endif

// Weather from Open-Meteo (spec pim-weather, design D14): the forecast as
// parsed from a /v1/forecast response, its cache file, and the answers the
// screens and Today work out from it. Fetching, showing units, saved places,
// the Current place, and the forecast's age and staleness are elsewhere.
//
// PimWeather.cpp uses ArduinoJson. PlatformIO compiles PimUi for every
// board, so any PimUi file that includes ArduinoJson must be compiled only
// for organiser builds (#if defined(CROSSPDA_PIM) || !defined(ARDUINO)):
// otherwise its ArduinoJson code costs flash on boards without the
// organiser, even unused.
#include <PimStore.h>

#include <cstddef>
#include <cstdint>
#include <string>

#include "PimEventTime.h"
#include "PimTimeline.h"

namespace pim::ui {

// Values a reading did not have (Open-Meteo sends null).
constexpr int16_t kNoTemperature = INT16_MIN;
constexpr uint16_t kNoValue16 = 0xFFFF;
constexpr uint8_t kNoValue8 = 0xFF;

// One hourly reading. Fixed point keeps a week of hours near 4 KB.
// Temperatures and the like are at the hour; rain, rain chance and gusts
// describe the hour before it (Open-Meteo's "preceding hour" fields).
struct WeatherHour {
  int16_t temperature = kNoTemperature;  // 0.1 °C
  int16_t feelsLike = kNoTemperature;    // 0.1 °C
  int16_t dewPoint = kNoTemperature;     // 0.1 °C
  uint16_t rain = kNoValue16;            // 0.1 mm in the hour before
  uint16_t wind = kNoValue16;            // 0.1 km/h
  uint16_t gusts = kNoValue16;           // 0.1 km/h
  uint16_t windDirection = kNoValue16;   // degrees
  uint16_t pressure = kNoValue16;        // 0.1 hPa
  uint16_t visibility = kNoValue16;      // 10 m
  uint8_t code = kNoValue8;              // WMO weather code
  uint8_t isDay = kNoValue8;             // 1 day, 0 night
  uint8_t rainChance = kNoValue8;        // % in the hour before
  uint8_t humidity = kNoValue8;          // %
  uint8_t cloudCover = kNoValue8;        // %
  uint8_t uvIndex = kNoValue8;           // 0.1
};

// One day, from the daily arrays. Dates are the place's local dates, so a
// place in another time zone has days offset from the device's.
struct WeatherDay {
  uint32_t date = 0;    // YYYYMMDD
  int64_t sunrise = 0;  // seconds since 1970, UTC; 0 = none
  int64_t sunset = 0;
  int16_t high = kNoTemperature;  // 0.1 °C
  int16_t low = kNoTemperature;
  uint16_t rain = kNoValue16;           // 0.1 mm in the day
  uint16_t windMax = kNoValue16;        // 0.1 km/h
  uint16_t gustsMax = kNoValue16;       // 0.1 km/h
  uint16_t windDirection = kNoValue16;  // dominant, degrees
  uint8_t code = kNoValue8;
  uint8_t rainChance = kNoValue8;  // the day's highest, %
  uint8_t uvIndex = kNoValue8;     // the day's highest, 0.1
};

struct Forecast {
  int64_t fetchedAt = 0;  // milliseconds since 1970, UTC
  // The rounded request position (roundCoordinate), set by the fetcher.
  int32_t latitude = 0;
  int32_t longitude = 0;
  int32_t utcOffset = 0;       // the place's offset from UTC at fetch time, seconds
  int64_t firstHour = 0;       // time of hours[0], seconds since 1970, UTC
  PVector<WeatherHour> hours;  // one per hour from firstHour
  PVector<WeatherDay> days;
};

constexpr size_t kMaxForecastHours = 16 * 24;  // Open-Meteo gives at most 16 days
constexpr size_t kMaxForecastDays = 16;

// Coordinates are rounded to 2 decimal places before every request (spec
// "Coordinates are rounded"): returns hundredths of a degree.
int32_t roundCoordinate(double degrees);

// The cache file's name for a rounded position, e.g. "w_5277_-122.bin". A
// place's forecast is found by where it is, so renaming a place or the
// Current place moving keeps or finds the right file.
void weatherCacheName(int32_t latitude, int32_t longitude, char* out, size_t size);

// Requests (spec "Weather requests carry no personal data"): a URL holds
// only the rounded position, or the typed place name, and fixed fields.
// "52.77", "-0.05": hundredths as a decimal, as the request sends them.
void coordinateText(int32_t hundredths, char* out, size_t size);
// The /v1/forecast request of design D14 for a rounded position.
void forecastUrl(int32_t latitude, int32_t longitude, std::string& out);
// Open-Meteo's place search for `name`, cut to kMaxPlaceQuery bytes at a
// character boundary.
constexpr size_t kMaxPlaceQuery = 64;
void placeSearchUrl(const char* name, size_t length, std::string& out);

// A place search result. The position is already rounded.
struct PlaceResult {
  PString name;
  PString region;  // e.g. "England, United Kingdom"; may be empty
  int32_t latitude = 0;
  int32_t longitude = 0;
};
constexpr size_t kMaxPlaceResults = 10;
// Parses a place search response (no "results": none found). False if the
// text is not a place search response.
bool parsePlaceResults(const char* json, size_t length, PVector<PlaceResult>& out);

// With the Device source, a forecast older than `staleHours` is fetched
// again; one from the future (the clock was wrong) is stale too.
bool forecastStale(int64_t fetchedAtMs, int64_t nowMs, uint8_t staleHours);

// Parses a /v1/forecast response with the hourly and daily fields of D14,
// held whole in memory. Times should be Unix seconds (`timeformat=unixtime`).
// Open-Meteo's local ISO text is a fallback: hours stop at the first gap (a
// daylight-saving change), and sunrise and sunset after such a change are an
// hour out. Only the needed arrays are kept while parsing, in PSRAM; a
// 7-day response peaked at about 50 KB on the 64-bit PC (the device, with
// smaller JSON slots, is still to be measured). False if the text is not a
// forecast. `jsonPeak`, if given, gets the most PSRAM the parse held at once.
bool parseForecast(const char* json, size_t length, int64_t fetchedAtMs, Forecast& forecast,
                   size_t* jsonPeak = nullptr);

#if CROSSPDA_DEV_WEATHER
// Dummy weather (design D40): moves every time and date by whole days so
// the first day is `today` (YYYYMMDD). False if the forecast has no days.
bool shiftForecastToDate(Forecast& forecast, uint32_t today);
#endif

// The cache file (docs/pim-record-format.md, "Weather cache").
void encodeForecast(const Forecast& forecast, PVector<uint8_t>& out);
bool decodeForecast(const uint8_t* data, size_t size, Forecast& forecast);

// Groups of WMO weather codes, for symbols and words.
enum class WeatherKind : uint8_t {
  Unknown,
  Clear,
  PartlyCloudy,
  Cloudy,
  Fog,
  Drizzle,
  Rain,
  FreezingRain,
  Snow,
  RainShowers,
  SnowShowers,
  Thunder,
};
WeatherKind weatherKind(uint8_t code);

// The reading nearest to `atMs` (spec "'Now' uses the nearest hourly
// reading"): 10:40 gives 11:00. -1 if the forecast does not cover it.
int nearestHour(const Forecast& forecast, int64_t atMs);
// The reading for the hour that contains `atMs`, for rain: 10:40 gives
// 11:00, whose rain fell from 10:00 to 11:00. -1 if not covered.
int rainHour(const Forecast& forecast, int64_t atMs);
int64_t hourTime(const Forecast& forecast, int index);  // milliseconds

// The day with this local date; null if the forecast has none.
const WeatherDay* weatherDay(const Forecast& forecast, uint32_t date);

// The hours whose time falls on `date` in `time`'s zone (the device's), as
// a range of indexes.
void hoursOfDay(const Forecast& forecast, const LocalTime& time, uint32_t date, int& first, int& count);

// A "wet hour" for the quick answers: rain chance or amount reaches these.
struct RainRule {
  uint8_t chance = 50;  // %
  uint16_t amount = 5;  // 0.1 mm
};
bool isWet(const WeatherHour& hour, const RainRule& rule);

// The Now screen's and Today's plain-language answers for the next 24
// hours. Rain times are where the wet hours begin and end: a wet reading at
// 15:00 means rain from 14:00.
struct QuickAnswers {
  enum class Rain : uint8_t { Dry, Later, Now };
  Rain rain = Rain::Dry;   // Dry: no wet hour in the next 24
  int64_t rainStarts = 0;  // Later: ms
  int64_t rainStops = 0;   // Later or Now: ms; 0 = not within 24 hours
  // Today's high from the daily forecast, as the 7-day view and headers
  // show it, and the first hour of today that reaches it (0 if none).
  int16_t high = kNoTemperature;
  int64_t highAt = 0;
};
// False if the forecast does not cover `nowMs`.
bool quickAnswers(const Forecast& forecast, const LocalTime& time, int64_t nowMs, const RainRule& rule,
                  QuickAnswers& answers);

// Outdoor events (spec "Rain warnings for outdoor events", owner's choice):
// events with a location.
struct RainWarning {
  RecordId item;
  uint32_t date = 0;                          // the day it is wettest, local
  uint32_t occurrence = 0;                    // the occurrence's start date in its own zone, to open it
  uint16_t startTime = ItemSummary::kNoTime;  // minutes; kNoTime for all day
  uint8_t chance = 0;
};

// Outdoor events starting in the next 48 hours whose rain chance reaches
// `threshold`: a timed event's in the hour from its start, an all-day
// event's on its wettest day inside the 48 hours. In time order. Reads
// each such event from the card to see its location.
void rainWarnings(PimStore& store, const Forecast& forecast, const EventTimes& times, uint8_t threshold, int64_t nowMs,
                  PVector<RainWarning>& out);

}  // namespace pim::ui
