#include <PimWeatherView.h>
#include <gtest/gtest.h>

#include <string>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

const FixedOffsetTime kUtc;
int64_t at(uint32_t date, int hour, int minute = 0) {
  return kUtc.join(date, static_cast<uint16_t>(hour * 60 + minute));
}

std::string temperature(int16_t tenths, TemperatureUnit unit, bool withUnit = true) {
  char text[16];
  formatTemperature(tenths, unit, withUnit, text, sizeof(text));
  return text;
}

std::string wind(uint16_t tenths, WindUnit unit) {
  char text[16];
  formatWind(tenths, unit, text, sizeof(text));
  return text;
}

std::string rain(uint16_t tenths) {
  char text[16];
  formatRain(tenths, text, sizeof(text));
  return text;
}

std::string age(int64_t fetched, int64_t now) {
  char text[16];
  formatAge(fetched, now, text, sizeof(text));
  return text;
}

WeatherSettings places(std::initializer_list<const char*> names) {
  WeatherSettings settings;
  int32_t n = 0;
  for (const char* name : names) {
    WeatherPlace place;
    place.name = name;
    place.latitude = ++n;
    settings.places.push_back(place);
  }
  return settings;
}

}  // namespace

// Spec "Units are user settings": °C and mph by default; °F, km/h and m/s.
TEST(PimWeatherView, Temperatures) {
  EXPECT_EQ(temperature(123, TemperatureUnit::Celsius),
            "12\xC2\xB0"
            "C");
  EXPECT_EQ(temperature(125, TemperatureUnit::Celsius),
            "13\xC2\xB0"
            "C");
  EXPECT_EQ(temperature(-25, TemperatureUnit::Celsius),
            "-3\xC2\xB0"
            "C");
  EXPECT_EQ(temperature(-4, TemperatureUnit::Celsius),
            "0\xC2\xB0"
            "C");
  EXPECT_EQ(temperature(0, TemperatureUnit::Fahrenheit),
            "32\xC2\xB0"
            "F");
  EXPECT_EQ(temperature(370, TemperatureUnit::Fahrenheit),
            "99\xC2\xB0"
            "F");  // 98.6
  EXPECT_EQ(temperature(-400, TemperatureUnit::Fahrenheit),
            "-40\xC2\xB0"
            "F");
  EXPECT_EQ(temperature(-200, TemperatureUnit::Fahrenheit),
            "-4\xC2\xB0"
            "F");
  EXPECT_EQ(temperature(140, TemperatureUnit::Celsius, false), "14\xC2\xB0");
  EXPECT_EQ(temperature(kNoTemperature, TemperatureUnit::Celsius), "--");
  char text[24];
  formatHighLow(140, 62, TemperatureUnit::Celsius, text, sizeof(text));
  EXPECT_STREQ(text, "14\xC2\xB0/6\xC2\xB0");
}

TEST(PimWeatherView, WindAndRain) {
  EXPECT_EQ(wind(193, WindUnit::Mph), "12 mph");  // 19.3 km/h
  EXPECT_EQ(wind(193, WindUnit::KilometresPerHour), "19 km/h");
  EXPECT_EQ(wind(193, WindUnit::MetresPerSecond), "5 m/s");
  EXPECT_EQ(wind(0, WindUnit::Mph), "0 mph");
  EXPECT_EQ(wind(kNoValue16, WindUnit::Mph), "--");
  EXPECT_EQ(rain(4), "0.4 mm");
  EXPECT_EQ(rain(0), "0.0 mm");
  EXPECT_EQ(rain(99), "9.9 mm");
  EXPECT_EQ(rain(125), "13 mm");
  EXPECT_EQ(rain(kNoValue16), "--");
  EXPECT_STREQ(compassPoint(0), "N");
  EXPECT_STREQ(compassPoint(22), "N");
  EXPECT_STREQ(compassPoint(23), "NE");
  EXPECT_STREQ(compassPoint(225), "SW");
  EXPECT_STREQ(compassPoint(350), "N");
  EXPECT_STREQ(compassPoint(kNoValue16), "");
}

// Spec "Forecasts work offline from the last fetch": "5 hours old".
TEST(PimWeatherView, ForecastAge) {
  const int64_t fetched = at(20261211, 4);
  EXPECT_EQ(age(fetched, at(20261211, 9)), "5 h");
  EXPECT_EQ(age(fetched, at(20261211, 4, 40)), "40 min");
  EXPECT_EQ(age(fetched, at(20261212, 4)), "24 h");
  EXPECT_EQ(age(fetched, at(20261214, 5)), "3 d");
  EXPECT_EQ(age(fetched, at(20261211, 3)), "0 min");  // the clock went back
}

TEST(PimWeatherView, OfflineAgeLine) {
  const int64_t fetched = at(20261211, 4);
  char text[48];
  formatForecastAge(fetched, at(20261211, 9), "%s old", nullptr, text, sizeof(text));
  EXPECT_STREQ(text, "5 h old");
  formatForecastAge(fetched, at(20261211, 9), "%s old", "Offline", text, sizeof(text));
  EXPECT_STREQ(text, "5 h old \xC2\xB7 Offline");
  formatForecastAge(fetched, at(20261214, 5), "%s old", "", text, sizeof(text));
  EXPECT_STREQ(text, "3 d old");
  char small[8];
  formatForecastAge(fetched, at(20261211, 9), "%s old", "Offline", small, sizeof(small));
  EXPECT_STREQ(small, "5 h old");  // cut to fit
  char nine[10];
  formatForecastAge(fetched, at(20261211, 9), "%s old", "Offline", nine, sizeof(nine));
  EXPECT_STREQ(nine, "5 h old ");  // never half of the dot
  formatForecastAge(0, at(20261211, 9), "%s old", "Offline", text, sizeof(text));
  EXPECT_STREQ(text, "Offline");  // fetched with the clock unset: no age
  formatForecastAge(0, at(20261211, 9), "%s old", nullptr, text, sizeof(text));
  EXPECT_STREQ(text, "");
  joinWithDot(
      "4\xC2\xB0"
      "C",
      "", text, sizeof(text));
  EXPECT_STREQ(text,
               "4\xC2\xB0"
               "C");
}

TEST(PimWeatherView, DaySummaryForHeaders) {
  WeatherDay day;
  day.high = 140;
  day.low = 60;
  day.rainChance = 60;
  char text[32];
  formatDaySummary(day, TemperatureUnit::Celsius, text, sizeof(text));
  EXPECT_STREQ(text, "14\xC2\xB0/6\xC2\xB0 60%");
  day.rainChance = 0;
  formatDaySummary(day, TemperatureUnit::Celsius, text, sizeof(text));
  EXPECT_STREQ(text, "14\xC2\xB0/6\xC2\xB0");
  day.rainChance = kNoValue8;
  formatDaySummary(day, TemperatureUnit::Fahrenheit, text, sizeof(text));
  EXPECT_STREQ(text, "57\xC2\xB0/43\xC2\xB0");
}

// Spec "Weather for an event's location": "Club" matches "club ".
TEST(PimWeatherView, EventLocationMatchesASavedPlace) {
  const WeatherSettings settings = places({"Home", "Club", "Riverside Park"});
  const auto match = [&](const char* text) { return matchPlace(settings, text, std::char_traits<char>::length(text)); };
  EXPECT_EQ(match("Club"), 1);
  EXPECT_EQ(match("club"), 1);
  EXPECT_EQ(match("  CLUB "), 1);
  EXPECT_EQ(match("riverside park"), 2);
  EXPECT_EQ(match("Club house"), -1);
  EXPECT_EQ(match("Clu"), -1);
  EXPECT_EQ(match(""), -1);
  EXPECT_EQ(match("   "), -1);
  EXPECT_EQ(matchPlace(WeatherSettings{}, "Club", 4), -1);
  // Within the next 7 days only.
  EXPECT_TRUE(weatherShownOn(20261210, 20261210));
  EXPECT_TRUE(weatherShownOn(20261210, 20261216));
  EXPECT_FALSE(weatherShownOn(20261210, 20261217));
  EXPECT_FALSE(weatherShownOn(20261210, 20261209));
  EXPECT_FALSE(weatherShownOn(0, 20261210));
  EXPECT_TRUE(weatherShownOn(20261229, 20270104));  // across the year
}

// Every WMO kind has its symbol; night forms for clear, partly cloudy and showers.
TEST(PimWeatherView, SymbolForEachKind) {
  EXPECT_EQ(weatherSymbol(0), WeatherSymbol::Sun);
  EXPECT_EQ(weatherSymbol(0, 0), WeatherSymbol::Moon);
  EXPECT_EQ(weatherSymbol(0, kNoValue8), WeatherSymbol::Sun);
  EXPECT_EQ(weatherSymbol(2), WeatherSymbol::CloudSun);
  EXPECT_EQ(weatherSymbol(1, 0), WeatherSymbol::CloudMoon);
  EXPECT_EQ(weatherSymbol(3, 0), WeatherSymbol::Cloud);
  EXPECT_EQ(weatherSymbol(45), WeatherSymbol::Fog);
  EXPECT_EQ(weatherSymbol(53), WeatherSymbol::Drizzle);
  EXPECT_EQ(weatherSymbol(63), WeatherSymbol::Rain);
  EXPECT_EQ(weatherSymbol(66), WeatherSymbol::FreezingRain);
  EXPECT_EQ(weatherSymbol(75), WeatherSymbol::Snow);
  EXPECT_EQ(weatherSymbol(81), WeatherSymbol::Showers);
  EXPECT_EQ(weatherSymbol(81, 0), WeatherSymbol::ShowersNight);
  EXPECT_EQ(weatherSymbol(86), WeatherSymbol::SnowShowers);
  EXPECT_EQ(weatherSymbol(95), WeatherSymbol::Thunder);
  EXPECT_EQ(weatherSymbol(kNoValue8), WeatherSymbol::None);
  EXPECT_EQ(weatherSymbol(42), WeatherSymbol::None);
  // Each code from 0 to 99 maps inside the icon table.
  for (int code = 0; code < 256; ++code) {
    EXPECT_LT(static_cast<uint8_t>(weatherSymbol(static_cast<uint8_t>(code))), kWeatherSymbols);
  }
}

// Spec "Rain this afternoon": "Rain from 15:00 until 19:00"; the owner's
// "Dry" and "Rain from 10:00" (2026-12-12).
TEST(PimWeatherView, RainAnswerLines) {
  Forecast forecast;
  forecast.firstHour = at(20261211, 0) / 1000;
  forecast.hours.resize(48);
  const int64_t now = at(20261211, 10);
  const auto line = [&](const QuickAnswers& answers, int64_t when, bool clock24h = true) {
    char text[64];
    formatRainAnswer(rainAnswer(forecast, answers, when), kUtc, 20261211, clock24h, kEnglishDateNames, "Dry",
                     "Rain from %s", "Rain from %s until %s", text, sizeof(text));
    return std::string(text);
  };
  QuickAnswers answers;
  answers.rain = QuickAnswers::Rain::Later;
  answers.rainStarts = at(20261211, 15);
  answers.rainStops = at(20261211, 19);
  EXPECT_EQ(line(answers, now), "Rain from 15:00 until 19:00");
  EXPECT_EQ(line(answers, now, false), "Rain from 3:00 PM until 7:00 PM");
  // No end within 24 hours.
  answers.rainStops = 0;
  EXPECT_EQ(line(answers, now), "Rain from 15:00");
  // Raining now: from the start of the forecast hour now is in.
  answers.rain = QuickAnswers::Rain::Now;
  answers.rainStops = at(20261212, 2);
  EXPECT_EQ(line(answers, at(20261211, 10, 40)), "Rain from 10:00 until Sat 02:00");
  answers.rainStops = 0;
  EXPECT_EQ(line(answers, at(20261211, 10, 40)), "Rain from 10:00");
  EXPECT_EQ(rainAnswer(forecast, answers, at(20261211, 10, 40)).kind, RainAnswer::Kind::From);
  // A forecast on half hours (a UTC+5:30 place): its hour, not a UTC one.
  Forecast half = forecast;
  half.firstHour += 30 * 60;
  EXPECT_EQ(rainAnswer(half, answers, at(20261211, 10, 40)).from, at(20261211, 10, 30));
  EXPECT_EQ(rainAnswer(half, answers, at(20261211, 10, 20)).from, at(20261211, 9, 30));
  // Dry all day.
  answers.rain = QuickAnswers::Rain::Dry;
  EXPECT_EQ(line(answers, now), "Dry");
  EXPECT_EQ(rainAnswer(forecast, answers, now).kind, RainAnswer::Kind::Dry);
}
