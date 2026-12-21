#include "PimWeatherView.h"

#include <PimRecurrence.h>

#include <cctype>
#include <cstdio>
#include <cstring>

namespace pim::ui {

namespace {

constexpr int64_t kMinuteMs = 60 * 1000;
constexpr int64_t kHourMs = 60 * kMinuteMs;
constexpr int64_t kDayMs = 24 * kHourMs;

// a / b rounded half away from zero; b > 0.
long roundDiv(const long a, const long b) { return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b); }
long roundTenths(const long tenths) { return roundDiv(tenths, 10); }

// Whole degrees in `unit`; °F = °C * 9 / 5 + 32.
long wholeDegrees(const int16_t tenthsC, const TemperatureUnit unit) {
  if (unit == TemperatureUnit::Fahrenheit) return roundDiv(static_cast<long>(tenthsC) * 9 + 1600, 50);
  return roundTenths(tenthsC);
}

bool sameIgnoringCase(const char* a, const char* b, const size_t length) {
  for (size_t i = 0; i < length; ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
  }
  return true;
}

}  // namespace

WeatherSymbol weatherSymbol(const uint8_t code, const uint8_t isDay) {
  const bool night = isDay == 0;
  switch (weatherKind(code)) {
    case WeatherKind::Clear:
      return night ? WeatherSymbol::Moon : WeatherSymbol::Sun;
    case WeatherKind::PartlyCloudy:
      return night ? WeatherSymbol::CloudMoon : WeatherSymbol::CloudSun;
    case WeatherKind::Cloudy:
      return WeatherSymbol::Cloud;
    case WeatherKind::Fog:
      return WeatherSymbol::Fog;
    case WeatherKind::Drizzle:
      return WeatherSymbol::Drizzle;
    case WeatherKind::Rain:
      return WeatherSymbol::Rain;
    case WeatherKind::FreezingRain:
      return WeatherSymbol::FreezingRain;
    case WeatherKind::Snow:
      return WeatherSymbol::Snow;
    case WeatherKind::RainShowers:
      return night ? WeatherSymbol::ShowersNight : WeatherSymbol::Showers;
    case WeatherKind::SnowShowers:
      return WeatherSymbol::SnowShowers;
    case WeatherKind::Thunder:
      return WeatherSymbol::Thunder;
    case WeatherKind::Unknown:
      break;
  }
  return WeatherSymbol::None;
}

void formatTemperature(const int16_t tenthsC, const TemperatureUnit unit, const bool withUnit, char* out,
                       const size_t size) {
  if (tenthsC == kNoTemperature) {
    std::snprintf(out, size, "--");
    return;
  }
  const long whole = wholeDegrees(tenthsC, unit);
  const char* suffix = !withUnit ? "" : unit == TemperatureUnit::Fahrenheit ? "F" : "C";
  std::snprintf(out, size, "%ld\xC2\xB0%s", whole, suffix);
}

void formatHighLow(const int16_t high, const int16_t low, const TemperatureUnit unit, char* out, const size_t size) {
  char hi[12];
  char lo[12];
  formatTemperature(high, unit, false, hi, sizeof(hi));
  formatTemperature(low, unit, false, lo, sizeof(lo));
  std::snprintf(out, size, "%s/%s", hi, lo);
}

void formatWind(const uint16_t tenthsKmh, const WindUnit unit, char* out, const size_t size) {
  if (tenthsKmh == kNoValue16) {
    std::snprintf(out, size, "--");
    return;
  }
  long whole = roundTenths(tenthsKmh);
  const char* name = "km/h";
  if (unit == WindUnit::Mph) {
    whole = roundDiv(static_cast<long>(tenthsKmh) * 10000, 160934);  // 1 mile = 1.60934 km
    name = "mph";
  } else if (unit == WindUnit::MetresPerSecond) {
    whole = roundDiv(tenthsKmh, 36);  // 1 m/s = 3.6 km/h
    name = "m/s";
  }
  std::snprintf(out, size, "%ld %s", whole, name);
}

void formatRain(const uint16_t tenthsMm, char* out, const size_t size) {
  if (tenthsMm == kNoValue16) {
    std::snprintf(out, size, "--");
  } else if (tenthsMm < 100) {
    std::snprintf(out, size, "%u.%u mm", tenthsMm / 10u, tenthsMm % 10u);
  } else {
    std::snprintf(out, size, "%ld mm", roundTenths(tenthsMm));
  }
}

const char* compassPoint(const uint16_t degrees) {
  static const char* const kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  if (degrees == kNoValue16) return "";
  return kPoints[((degrees % 360) * 2 + 45) / 90 % 8];
}

void formatAge(const int64_t fetchedAtMs, const int64_t nowMs, char* out, const size_t size) {
  const int64_t age = nowMs > fetchedAtMs ? nowMs - fetchedAtMs : 0;
  if (age < kHourMs) {
    std::snprintf(out, size, "%u min", static_cast<unsigned>(age / kMinuteMs));
  } else if (age < 2 * kDayMs) {
    std::snprintf(out, size, "%u h", static_cast<unsigned>(age / kHourMs));
  } else {
    std::snprintf(out, size, "%lu d", static_cast<unsigned long>(age / kDayMs));
  }
}

void joinWithDot(const char* first, const char* second, char* out, const size_t size) {
  if (size == 0) return;
  const bool hasFirst = first != nullptr && first[0] != '\0';
  const bool hasSecond = second != nullptr && second[0] != '\0';
  size_t used = 0;
  out[0] = '\0';
  const auto append = [&](const char* text) {
    const size_t length = utf8Cut(text, std::strlen(text), size - 1 - used);
    std::memcpy(out + used, text, length);
    used += length;
    out[used] = '\0';
    return length == std::strlen(text);
  };
  if (hasFirst && !append(first)) return;
  if (hasFirst && hasSecond && !append(" \xC2\xB7 ")) return;
  if (hasSecond) append(second);
}

void formatForecastAge(const int64_t fetchedAtMs, const int64_t nowMs, const char* oldFormat, const char* status,
                       char* out, const size_t size) {
  if (size == 0) return;
  // A forecast fetched while the clock was unset has no age.
  char line[48] = "";
  if (fetchedAtMs > 0) {
    char age[16];
    formatAge(fetchedAtMs, nowMs, age, sizeof(age));
    char formatted[64];
    std::snprintf(formatted, sizeof(formatted), oldFormat, age);
    std::memcpy(line, formatted, utf8Cut(formatted, std::strlen(formatted), sizeof(line) - 1));
  }
  joinWithDot(line, status, out, size);
}

void formatDaySummary(const WeatherDay& day, const TemperatureUnit unit, char* out, const size_t size) {
  char temps[24];
  formatHighLow(day.high, day.low, unit, temps, sizeof(temps));
  if (day.rainChance != kNoValue8 && day.rainChance > 0) {
    std::snprintf(out, size, "%s %u%%", temps, day.rainChance);
  } else {
    std::snprintf(out, size, "%s", temps);
  }
}

int matchPlace(const WeatherSettings& settings, const char* location, size_t length) {
  while (length > 0 && std::isspace(static_cast<unsigned char>(*location))) {
    ++location;
    --length;
  }
  while (length > 0 && std::isspace(static_cast<unsigned char>(location[length - 1]))) --length;
  if (length == 0) return -1;
  for (size_t i = 0; i < settings.places.size(); ++i) {
    const PString& name = settings.places[i].name;
    if (name.size() == length && sameIgnoringCase(name.c_str(), location, length)) return static_cast<int>(i);
  }
  return -1;
}

bool weatherShownOn(const uint32_t today, const uint32_t date) {
  return today != 0 && date >= today && date <= addDays(today, 6);
}

RainAnswer rainAnswer(const Forecast& forecast, const QuickAnswers& answers, const int64_t nowMs) {
  RainAnswer answer;
  switch (answers.rain) {
    case QuickAnswers::Rain::Dry:
      return answer;
    case QuickAnswers::Rain::Later:
      answer.from = answers.rainStarts;
      break;
    case QuickAnswers::Rain::Now: {
      // The reading for this hour holds the rain since the hour began.
      const int hour = rainHour(forecast, nowMs);
      answer.from = hour >= 0 ? hourTime(forecast, hour) - kHourMs : nowMs;
      break;
    }
  }
  answer.kind = answers.rainStops != 0 ? RainAnswer::Kind::FromUntil : RainAnswer::Kind::From;
  answer.until = answers.rainStops;
  return answer;
}

void formatWhenAt(const int64_t ms, const LocalTime& time, const uint32_t today, const bool clock24h,
                  const DateNames& names, char* out, const size_t size) {
  uint32_t date = 0;
  uint16_t minute = 0;
  time.split(ms, date, minute);
  char clock[16];
  formatTime(clock, sizeof(clock), minute, clock24h, names);
  if (date == today) {
    std::snprintf(out, size, "%s", clock);
  } else {
    std::snprintf(out, size, "%s %s", names.weekdays[weekdayOf(date)], clock);
  }
}

void formatRainAnswer(const RainAnswer& answer, const LocalTime& time, const uint32_t today, const bool clock24h,
                      const DateNames& names, const char* dry, const char* fromFormat, const char* fromUntilFormat,
                      char* out, const size_t size) {
  if (answer.kind == RainAnswer::Kind::Dry) {
    std::snprintf(out, size, "%s", dry);
    return;
  }
  char from[24];
  formatWhenAt(answer.from, time, today, clock24h, names, from, sizeof(from));
  if (answer.kind == RainAnswer::Kind::From) {
    std::snprintf(out, size, fromFormat, from);
    return;
  }
  char until[24];
  formatWhenAt(answer.until, time, today, clock24h, names, until, sizeof(until));
  std::snprintf(out, size, fromUntilFormat, from, until);
}

}  // namespace pim::ui
