#include <PimRecurrence.h>
#include <PimWeather.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

const FixedOffsetTime kUtc;
int64_t at(uint32_t date, int hour, int minute = 0) {
  return kUtc.join(date, static_cast<uint16_t>(hour * 60 + minute));
}

std::string fixture(const char* name) {
  std::ifstream in(std::string(PIM_WEATHER_FIXTURES) + "/" + name);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

bool parse(const std::string& json, Forecast& f, size_t* peak = nullptr) {
  return parseForecast(json.data(), json.size(), 1234, f, peak);
}

Forecast parsed(const char* name) {
  const std::string json = fixture(name);
  EXPECT_FALSE(json.empty()) << name;
  Forecast f;
  EXPECT_TRUE(parse(json, f)) << name;
  return f;
}

// A response with every D14 field for `days` days, as Open-Meteo sends it.
std::string fullResponse(int days) {
  static const char* const kHourly[] = {
      "temperature_2m", "apparent_temperature", "weather_code",       "is_day",         "precipitation_probability",
      "precipitation",  "wind_speed_10m",       "wind_direction_10m", "wind_gusts_10m", "uv_index",
      "pressure_msl",   "relative_humidity_2m", "dew_point_2m",       "visibility",     "cloud_cover"};
  const int64_t start = at(20261211, 0) / 1000;
  std::string s = "{\"latitude\":52.78,\"utc_offset_seconds\":0,\"hourly_units\":{\"time\":\"unixtime\"},\"hourly\":{";
  s += "\"time\":[";
  for (int i = 0; i < days * 24; ++i) s += (i ? "," : "") + std::to_string(start + i * 3600);
  s += "]";
  for (const char* key : kHourly) {
    s += std::string(",\"") + key + "\":[";
    for (int i = 0; i < days * 24; ++i) s += i ? ",12.3" : "12.3";
    s += "]";
  }
  s += "},\"daily\":{\"time\":[";
  for (int d = 0; d < days; ++d) s += (d ? "," : "") + std::to_string(start + d * 86400);
  s += "],\"temperature_2m_max\":[";
  for (int d = 0; d < days; ++d) s += d ? ",9.5" : "9.5";
  s += "]}}";
  return s;
}

}  // namespace

TEST(PimWeather, ParsesUnixTimes) {
  const Forecast f = parsed("forecast-unixtime.json");
  EXPECT_EQ(f.fetchedAt, 1234);
  EXPECT_EQ(f.utcOffset, 0);
  EXPECT_EQ(f.firstHour * 1000, at(20261211, 0));
  ASSERT_EQ(f.hours.size(), 48u);
  const WeatherHour& h = f.hours[14];
  EXPECT_EQ(h.temperature, 94);
  EXPECT_EQ(h.feelsLike, 69);
  EXPECT_EQ(h.code, 2);
  EXPECT_EQ(h.isDay, 1);
  EXPECT_EQ(h.rainChance, 10);
  EXPECT_EQ(h.rain, 0);
  EXPECT_EQ(h.wind, 144);
  EXPECT_EQ(h.windDirection, 250);
  EXPECT_EQ(h.gusts, 317);
  EXPECT_EQ(h.uvIndex, 8);
  EXPECT_EQ(h.pressure, 10123);
  EXPECT_EQ(h.humidity, 87);
  EXPECT_EQ(h.dewPoint, 21);
  EXPECT_EQ(h.visibility, 2414);
  EXPECT_EQ(h.cloudCover, 60);
  EXPECT_EQ(f.hours[16].rain, 12);
  EXPECT_EQ(f.hours[16].rainChance, 80);

  ASSERT_EQ(f.days.size(), 3u);
  EXPECT_EQ(f.days[0].date, 20261211u);
  EXPECT_EQ(f.days[1].date, 20261212u);
  EXPECT_EQ(f.days[0].high, 94);
  EXPECT_EQ(f.days[0].low, 40);
  EXPECT_EQ(f.days[0].rain, 48);
  // Spec "Tomorrow's header": Saturday's rain chance is there to show.
  EXPECT_EQ(f.days[1].rainChance, 80);
  // Spec "Sunset".
  EXPECT_EQ(f.days[0].sunrise * 1000, at(20261211, 8, 10));
  EXPECT_EQ(f.days[0].sunset * 1000, at(20261211, 15, 52));
  // Nulls are kept as missing.
  EXPECT_EQ(f.days[2].low, kNoTemperature);
  EXPECT_EQ(f.days[2].rainChance, kNoValue8);
}

TEST(PimWeather, ParsesLocalIsoTimes) {
  const Forecast f = parsed("forecast-iso.json");
  EXPECT_EQ(f.utcOffset, 3600);
  // 00:00 in Paris is 23:00 UTC the day before.
  EXPECT_EQ(f.firstHour * 1000, at(20261210, 23));
  ASSERT_EQ(f.hours.size(), 24u);
  EXPECT_EQ(f.hours[3].visibility, kNoValue16);
  // Spec "Fog": 200 m and the cloud cover at 08:00.
  EXPECT_EQ(f.hours[8].visibility, 20);
  EXPECT_EQ(f.hours[8].cloudCover, 100);
  ASSERT_EQ(f.days.size(), 3u);
  EXPECT_EQ(f.days[2].date, 20261213u);
  EXPECT_EQ(f.days[0].sunrise * 1000, at(20261211, 7, 30));
}

TEST(PimWeather, DaysAcrossADaylightSavingChange) {
  // Fetched at UTC+1; from 30 March local midnight is 22:00 UTC. Each day
  // keeps its own date: none is repeated or skipped.
  const Forecast f = parsed("forecast-dst.json");
  EXPECT_EQ(f.utcOffset, 3600);
  EXPECT_EQ(f.hours.size(), 120u);
  ASSERT_EQ(f.days.size(), 5u);
  const uint32_t dates[] = {20260327, 20260328, 20260329, 20260330, 20260331};
  for (size_t i = 0; i < 5; ++i) EXPECT_EQ(f.days[i].date, dates[i]) << i;
  // Sunrise is 07:00 local each day: 06:00 UTC before the change, 05:00 after.
  EXPECT_EQ(f.days[0].sunrise * 1000, at(20260327, 6));
  EXPECT_EQ(f.days[4].sunrise * 1000, at(20260331, 5));
}

TEST(PimWeather, RejectsWhatIsNotAForecast) {
  for (const char* text : {"", "not json", "{}", "{\"hourly\":{\"time\":[]}}", "[1,2,3]",
                           "{\"hourly\":{\"time\":[\"yesterday\"]}}", "{\"hourly\":{\"time\":[\"-2026-12-11T00:00\"]}}",
                           "{\"hourly\":{\"time\":[100]}}",         // 1970: not a real forecast
                           "{\"hourly\":{\"time\":[9999999999]}}",  // after 2100
                           "{\"utc_offset_seconds\":90000,\"hourly\":{\"time\":[1797033600]}}"}) {
    Forecast f;
    size_t peak = 99;
    EXPECT_FALSE(parse(text, f, &peak)) << text;
    EXPECT_NE(peak, 99u) << text;  // set on every return
  }
}

TEST(PimWeather, StopsAtAGapInTheHours) {
  Forecast f;
  ASSERT_TRUE(parse("{\"hourly\":{\"time\":[1797033600,1797037200,1797044400],\"temperature_2m\":[1,2,3]}}", f));
  EXPECT_EQ(f.hours.size(), 2u);
  ASSERT_TRUE(parse("{\"hourly\":{\"time\":[\"2026-12-11T00:00\",\"2026-12-11T01:00\",\"2026-12-11T03:00\"]}}", f));
  EXPECT_EQ(f.hours.size(), 2u);
}

TEST(PimWeather, AWeekStaysSmall) {
  const std::string json = fullResponse(7);
  Forecast f;
  size_t peak = 0;
  ASSERT_TRUE(parse(json, f, &peak));
  EXPECT_EQ(f.hours.size(), 168u);
  EXPECT_EQ(f.days.size(), 7u);
  EXPECT_EQ(f.hours[167].temperature, 123);  // the last column value of the last hour
  EXPECT_EQ(sizeof(WeatherHour), 24u);
  std::printf("7-day response %zu B, JSON document peak %zu B\n", json.size(), peak);
  EXPECT_LT(peak, 96u * 1024);
  // More than 16 days is cut to 16.
  ASSERT_TRUE(parse(fullResponse(20), f));
  EXPECT_EQ(f.hours.size(), kMaxForecastHours);
  EXPECT_EQ(f.days.size(), kMaxForecastDays);
}

TEST(PimWeather, RoundsCoordinatesAndNamesTheCache) {
  // Spec "Rounded request".
  EXPECT_EQ(roundCoordinate(52.76543), 5277);
  EXPECT_EQ(roundCoordinate(-1.21987), -122);
  EXPECT_EQ(roundCoordinate(0.004), 0);
  char name[32];
  weatherCacheName(5277, -122, name, sizeof(name));
  EXPECT_STREQ(name, "w_5277_-122.bin");
  weatherCacheName(-3386, 15121, name, sizeof(name));
  EXPECT_STREQ(name, "w_-3386_15121.bin");
}

TEST(PimWeather, CacheRoundTrips) {
  Forecast f = parsed("forecast-iso.json");
  f.latitude = 4886;
  f.longitude = 235;
  PVector<uint8_t> bytes;
  encodeForecast(f, bytes);
  EXPECT_EQ(bytes.size(), 36u + 24 * 24 + 3 * 35);
  Forecast back;
  ASSERT_TRUE(decodeForecast(bytes.data(), bytes.size(), back));
  EXPECT_EQ(back.fetchedAt, f.fetchedAt);
  EXPECT_EQ(back.latitude, 4886);
  EXPECT_EQ(back.longitude, 235);
  EXPECT_EQ(back.utcOffset, 3600);
  EXPECT_EQ(back.firstHour, f.firstHour);
  ASSERT_EQ(back.hours.size(), f.hours.size());
  EXPECT_EQ(std::memcmp(back.hours.data(), f.hours.data(), f.hours.size() * sizeof(WeatherHour)), 0);
  ASSERT_EQ(back.days.size(), f.days.size());
  for (size_t i = 0; i < f.days.size(); ++i) {
    EXPECT_EQ(back.days[i].date, f.days[i].date);
    EXPECT_EQ(back.days[i].sunset, f.days[i].sunset);
    EXPECT_EQ(back.days[i].low, f.days[i].low);
    EXPECT_EQ(back.days[i].uvIndex, f.days[i].uvIndex);
  }
}

TEST(PimWeather, CacheRejectsDamage) {
  const Forecast f = parsed("forecast-unixtime.json");
  PVector<uint8_t> bytes;
  encodeForecast(f, bytes);
  Forecast out;
  EXPECT_FALSE(decodeForecast(bytes.data(), bytes.size() - 1, out));  // cut short
  PVector<uint8_t> other = bytes;
  other.push_back(0);
  EXPECT_FALSE(decodeForecast(other.data(), other.size(), out));  // extra bytes
  EXPECT_FALSE(decodeForecast(bytes.data(), 10, out));
  other = bytes;
  other[3] = 2;  // another version: fetch again
  EXPECT_FALSE(decodeForecast(other.data(), other.size(), out));
  other = bytes;
  other[0] = 'X';
  EXPECT_FALSE(decodeForecast(other.data(), other.size(), out));
  other = bytes;
  other[24 + 7] = 0x7F;  // firstHour far in the future
  EXPECT_FALSE(decodeForecast(other.data(), other.size(), out));
  other = bytes;
  other[20 + 3] = 0x40;  // a UTC offset of years
  EXPECT_FALSE(decodeForecast(other.data(), other.size(), out));
}

TEST(PimWeather, CacheKeepsToTheLimits) {
  Forecast f = parsed("forecast-unixtime.json");
  f.hours.resize(kMaxForecastHours + 10);
  f.days.resize(kMaxForecastDays + 2);
  PVector<uint8_t> bytes;
  encodeForecast(f, bytes);
  Forecast back;
  ASSERT_TRUE(decodeForecast(bytes.data(), bytes.size(), back));
  EXPECT_EQ(back.hours.size(), kMaxForecastHours);
  EXPECT_EQ(back.days.size(), kMaxForecastDays);
}

TEST(PimWeather, NearestHourAndRainHour) {
  // Spec "Widget and app agree": at 10:40 both use the 11:00 reading.
  const Forecast f = parsed("forecast-unixtime.json");
  EXPECT_EQ(nearestHour(f, at(20261211, 10, 40)), 11);
  EXPECT_EQ(nearestHour(f, at(20261211, 10, 29)), 10);
  EXPECT_EQ(nearestHour(f, at(20261211, 10, 30)), 11);
  EXPECT_EQ(hourTime(f, 11), at(20261211, 11));
  EXPECT_EQ(nearestHour(f, at(20261210, 23, 29)), -1);  // before the forecast
  EXPECT_EQ(nearestHour(f, at(20261210, 23, 31)), 0);
  EXPECT_EQ(nearestHour(f, at(20261212, 23, 20)), 47);
  EXPECT_EQ(nearestHour(f, at(20261212, 23, 31)), -1);  // after it
  // Rain readings cover the hour before them.
  EXPECT_EQ(rainHour(f, at(20261211, 10)), 11);
  EXPECT_EQ(rainHour(f, at(20261211, 10, 59)), 11);
  EXPECT_EQ(rainHour(f, at(20261210, 23)), 0);
  EXPECT_EQ(rainHour(f, at(20261210, 22, 59)), -1);
  EXPECT_EQ(rainHour(f, at(20261212, 22, 30)), 47);
  EXPECT_EQ(rainHour(f, at(20261212, 23)), -1);
}

TEST(PimWeather, DaysAndTheirHours) {
  const Forecast f = parsed("forecast-unixtime.json");
  const WeatherDay* saturday = weatherDay(f, 20261212);
  ASSERT_NE(saturday, nullptr);
  EXPECT_EQ(saturday->high, 80);
  EXPECT_EQ(weatherKind(saturday->code), WeatherKind::Rain);
  EXPECT_EQ(weatherDay(f, 20261220), nullptr);
  // Spec "Saturday detail": Saturday's hours.
  int first = 0;
  int count = 0;
  hoursOfDay(f, kUtc, 20261212, first, count);
  EXPECT_EQ(first, 24);
  EXPECT_EQ(count, 24);
  // Hours are shown in the device's zone: at UTC+1 the Paris forecast's
  // first hour is 11 Dec 00:00.
  const Forecast paris = parsed("forecast-iso.json");
  hoursOfDay(paris, FixedOffsetTime(60), 20261211, first, count);
  EXPECT_EQ(first, 0);
  EXPECT_EQ(count, 24);
}

TEST(PimWeather, WeatherKinds) {
  EXPECT_EQ(weatherKind(0), WeatherKind::Clear);
  EXPECT_EQ(weatherKind(2), WeatherKind::PartlyCloudy);
  EXPECT_EQ(weatherKind(48), WeatherKind::Fog);
  EXPECT_EQ(weatherKind(55), WeatherKind::Drizzle);
  EXPECT_EQ(weatherKind(66), WeatherKind::FreezingRain);
  EXPECT_EQ(weatherKind(81), WeatherKind::RainShowers);
  EXPECT_EQ(weatherKind(86), WeatherKind::SnowShowers);
  EXPECT_EQ(weatherKind(99), WeatherKind::Thunder);
  EXPECT_EQ(weatherKind(kNoValue8), WeatherKind::Unknown);
}

TEST(PimWeather, QuickAnswersRainThisAfternoon) {
  // Spec "Rain this afternoon": the 16:00-19:00 readings are wet, so it is
  // dry until 15:00 and rains until 19:00.
  const Forecast f = parsed("forecast-unixtime.json");
  QuickAnswers q;
  ASSERT_TRUE(quickAnswers(f, kUtc, at(20261211, 10), RainRule{}, q));
  EXPECT_EQ(q.rain, QuickAnswers::Rain::Later);
  EXPECT_EQ(q.rainStarts, at(20261211, 15));
  EXPECT_EQ(q.rainStops, at(20261211, 19));
  // The high is the daily forecast's, at the first hour that reaches it.
  EXPECT_EQ(q.high, 94);
  EXPECT_EQ(q.highAt, at(20261211, 14));

  ASSERT_TRUE(quickAnswers(f, kUtc, at(20261211, 15, 10), RainRule{}, q));
  EXPECT_EQ(q.rain, QuickAnswers::Rain::Now);
  EXPECT_EQ(q.rainStops, at(20261211, 19));
  ASSERT_TRUE(quickAnswers(f, kUtc, at(20261211, 14, 59), RainRule{}, q));
  EXPECT_EQ(q.rain, QuickAnswers::Rain::Later);

  // From 20:00 the next 24 hours hold Saturday's 13:00-14:00 shower.
  ASSERT_TRUE(quickAnswers(f, kUtc, at(20261211, 20), RainRule{}, q));
  EXPECT_EQ(q.rain, QuickAnswers::Rain::Later);
  EXPECT_EQ(q.rainStarts, at(20261212, 13));
  EXPECT_EQ(q.rainStops, at(20261212, 14));
  EXPECT_FALSE(quickAnswers(f, kUtc, at(20261215, 9), RainRule{}, q));
}

TEST(PimWeather, WetHourRule) {
  // The quick answers' own threshold, separate from the warnings': a
  // stricter chance sees no rain; an amount alone is enough.
  Forecast f = parsed("forecast-unixtime.json");
  QuickAnswers q;
  ASSERT_TRUE(quickAnswers(f, kUtc, at(20261211, 20), RainRule{90, 50}, q));
  EXPECT_EQ(q.rain, QuickAnswers::Rain::Dry);
  WeatherHour h;
  h.rainChance = 10;
  h.rain = 5;
  EXPECT_TRUE(isWet(h, RainRule{}));
  h.rain = 4;
  EXPECT_FALSE(isWet(h, RainRule{}));
  h.rain = kNoValue16;
  h.rainChance = kNoValue8;
  EXPECT_FALSE(isWet(h, RainRule{}));
}

TEST(PimWeather, RainThatOutlastsTheDay) {
  Forecast f = parsed("forecast-unixtime.json");
  for (WeatherHour& h : f.hours) h.rainChance = 90;
  QuickAnswers q;
  ASSERT_TRUE(quickAnswers(f, kUtc, at(20261211, 10), RainRule{}, q));
  EXPECT_EQ(q.rain, QuickAnswers::Rain::Now);
  EXPECT_EQ(q.rainStops, 0);
}

TEST(PimWeather, RainWarningsForOutdoorEvents) {
  // Spec "Wet training": Saturday 13:00 training at a location, 80% rain
  // chance, seen on Friday. Outdoor means the event has a location.
  store_test::Device device;
  device.clock.now = at(20261211, 9);
  store_test::Device::Session s{device};
  const auto event = [&](const char* title, uint32_t date, int startMinute, const char* location,
                         uint32_t endDate = 0) {
    Item e = store_test::withRoles(title, kRoleEvent);
    e.startDate = date;
    if (endDate != 0) e.endDate = endDate;
    if (startMinute < 0) {
      e.allDay = true;
    } else {
      e.startTime = static_cast<uint16_t>(startMinute);
      e.endTime = static_cast<uint16_t>(startMinute + 60);
    }
    e.location = location;
    EXPECT_TRUE(s.store.createItem(e));
    return e.id;
  };
  const RecordId training = event("Training", 20261212, 13 * 60, "Club");
  const RecordId match = event("Junior match", 20261211, 16 * 60, "Riverside Park");
  event("Dry kickabout", 20261211, 11 * 60, "Club");   // 10% chance
  event("Meeting", 20261211, 16 * 60, "");             // no location: indoors
  event("Morning session", 20261211, 8 * 60, "Club");  // already started
  event("Next week", 20261218, 13 * 60, "Club");       // past 48 hours
  const RecordId tournament = event("Tournament", 20261212, -1, "Club");
  // Three days, Friday 70% and Saturday 80%: warned on Saturday.
  const RecordId camp = event("Camp", 20261211, -1, "Woods", 20261213);

  const Forecast f = parsed("forecast-unixtime.json");
  PVector<RainWarning> warnings;
  rainWarnings(s.store, f, EventTimes(kUtc, nullptr), 50, at(20261211, 10), warnings);
  ASSERT_EQ(warnings.size(), 4u);
  EXPECT_EQ(warnings[0].item, match);
  EXPECT_EQ(warnings[0].chance, 80);
  // Saturday's all-day ones, in record ID order.
  const bool campFirst = camp < tournament;
  EXPECT_EQ(warnings[1].item, campFirst ? camp : tournament);
  EXPECT_EQ(warnings[2].item, campFirst ? tournament : camp);
  // The camp is opened at its occurrence, which starts on Friday.
  EXPECT_EQ(warnings[campFirst ? 1 : 2].occurrence, 20261211u);
  EXPECT_EQ(warnings[campFirst ? 2 : 1].occurrence, 20261212u);
  EXPECT_EQ(warnings[0].occurrence, 20261211u);
  for (int i : {1, 2}) {
    EXPECT_EQ(warnings[i].date, 20261212u);
    EXPECT_EQ(warnings[i].startTime, ItemSummary::kNoTime);
    EXPECT_EQ(warnings[i].chance, 80);
  }
  EXPECT_EQ(warnings[3].item, training);
  EXPECT_EQ(warnings[3].date, 20261212u);
  EXPECT_EQ(warnings[3].startTime, 13 * 60);

  // The warning threshold is its own setting.
  rainWarnings(s.store, f, EventTimes(kUtc, nullptr), 85, at(20261211, 10), warnings);
  EXPECT_TRUE(warnings.empty());
  rainWarnings(s.store, f, EventTimes(kUtc, nullptr), 75, at(20261211, 10), warnings);
  EXPECT_EQ(warnings.size(), 4u);
  // On Saturday at 14:00 the training has started; the camp is still on.
  rainWarnings(s.store, f, EventTimes(kUtc, nullptr), 50, at(20261212, 14), warnings);
  ASSERT_EQ(warnings.size(), 2u);
  EXPECT_NE(warnings[0].item, training);
  EXPECT_NE(warnings[1].item, training);
}

// Spec "Coordinates are rounded", "Weather requests carry no personal data".
TEST(PimWeather, RequestsCarryOnlyRoundedPositionsAndFields) {
  char text[16];
  coordinateText(5277, text, sizeof(text));
  EXPECT_STREQ(text, "52.77");
  coordinateText(-122, text, sizeof(text));
  EXPECT_STREQ(text, "-1.22");
  coordinateText(-5, text, sizeof(text));
  EXPECT_STREQ(text, "-0.05");
  coordinateText(0, text, sizeof(text));
  EXPECT_STREQ(text, "0.00");

  std::string url;
  forecastUrl(roundCoordinate(52.76543), roundCoordinate(-1.21987), url);
  EXPECT_EQ(url,
            "https://api.open-meteo.com/v1/forecast?latitude=52.77&longitude=-1.22"
            "&hourly=temperature_2m,apparent_temperature,weather_code,is_day,precipitation_probability,"
            "precipitation,wind_speed_10m,wind_direction_10m,wind_gusts_10m,uv_index,pressure_msl,"
            "relative_humidity_2m,dew_point_2m,visibility,cloud_cover"
            "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,"
            "precipitation_sum,wind_speed_10m_max,wind_gusts_10m_max,wind_direction_10m_dominant,uv_index_max,"
            "sunrise,sunset"
            "&forecast_days=7&timezone=auto&timeformat=unixtime");

  placeSearchUrl("Riverside Park", 14, url);
  EXPECT_EQ(url, "https://geocoding-api.open-meteo.com/v1/search?name=Riverside%20Park&count=10&format=json");
  placeSearchUrl("a&b=c\xC3\xA9", 7, url);
  EXPECT_EQ(url, "https://geocoding-api.open-meteo.com/v1/search?name=a%26b%3Dc%C3%A9&count=10&format=json");
  const std::string longName(100, 'x');
  placeSearchUrl(longName.data(), longName.size(), url);
  EXPECT_NE(url.find(std::string(kMaxPlaceQuery, 'x') + "&count"), std::string::npos);
  // The cut does not split a character: é across the 64th byte is left out.
  const std::string accented = std::string(kMaxPlaceQuery - 1, 'x') + "\xC3\xA9";
  placeSearchUrl(accented.data(), accented.size(), url);
  EXPECT_NE(url.find(std::string(kMaxPlaceQuery - 1, 'x') + "&count"), std::string::npos);
  EXPECT_EQ(url.find("%C3"), std::string::npos);
}

// Spec "Saved places": "Adding the club". Hand-made reply in Open-Meteo's
// geocoding shape.
TEST(PimWeather, PlaceSearchResults) {
  const std::string json = R"({"results":[
    {"id":1,"name":"Riverside Park","latitude":52.95123,"longitude":-1.15678,"elevation":30,
     "feature_code":"PRK","country_code":"GB","admin1":"England","country":"United Kingdom","timezone":"Europe/London"},
    {"id":2,"name":"Riverside Park","latitude":40.8,"longitude":-73.97,"country":"United States"},
    {"id":3,"name":"","latitude":1,"longitude":1},
    {"id":4,"name":"Nowhere"}],"generationtime_ms":0.5})";
  PVector<PlaceResult> places;
  ASSERT_TRUE(parsePlaceResults(json.data(), json.size(), places));
  ASSERT_EQ(places.size(), 2u);
  EXPECT_EQ(places[0].name, "Riverside Park");
  EXPECT_EQ(places[0].region, "England, United Kingdom");
  EXPECT_EQ(places[0].latitude, 5295);
  EXPECT_EQ(places[0].longitude, -116);
  EXPECT_EQ(places[1].region, "United States");

  const std::string none = R"({"generationtime_ms":0.3})";
  EXPECT_TRUE(parsePlaceResults(none.data(), none.size(), places));
  EXPECT_TRUE(places.empty());
  const std::string error = R"({"error":true,"reason":"bad"})";
  EXPECT_FALSE(parsePlaceResults(error.data(), error.size(), places));
  EXPECT_FALSE(parsePlaceResults("not json", 8, places));
}

// pim-home "Device weather fetches only when stale": "Recent forecast".
TEST(PimWeather, StaleAfterTheChosenHours) {
  const int64_t now = at(20261211, 12);
  EXPECT_FALSE(forecastStale(now - 3600000, now, 3));     // 1 hour old
  EXPECT_TRUE(forecastStale(now - 3 * 3600000, now, 3));  // 3 hours old
  EXPECT_TRUE(forecastStale(0, now, 3));                  // never fetched
  EXPECT_TRUE(forecastStale(now + 60000, now, 3));        // from the future
}

// Dummy weather (design D40): the sample parses as 7 days and moves whole
// days so the first is today, sun times and hours with it.
TEST(PimWeather, DevForecastShiftsToToday) {
  Forecast f = parsed("dev-forecast.json");
  ASSERT_EQ(f.days.size(), 7u);
  EXPECT_EQ(f.hours.size(), 168u);
  EXPECT_EQ(f.days[0].date, 20261214u);
  const int64_t firstHour = f.firstHour;
  const int64_t sunrise = f.days[0].sunrise;
  ASSERT_TRUE(shiftForecastToDate(f, 20270102));  // 19 days on, into a new year
  EXPECT_EQ(f.days[0].date, 20270102u);
  EXPECT_EQ(f.days[6].date, 20270108u);
  EXPECT_EQ(f.firstHour, firstHour + 19 * 86400);
  EXPECT_EQ(f.days[0].sunrise, sunrise + 19 * 86400);
  ASSERT_TRUE(shiftForecastToDate(f, 20261201));  // and back
  EXPECT_EQ(f.days[0].date, 20261201u);
  Forecast empty;
  EXPECT_FALSE(shiftForecastToDate(empty, 20261214));
}
