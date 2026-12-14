// PlatformIO compiles PimUi for every board. Without this guard, the
// ArduinoJson code here replaces copies the reader shares and adds about
// 750 B to boards without the organiser, even though nothing calls it.
#if defined(CROSSPDA_PIM) || !defined(ARDUINO)

#include "PimWeather.h"

#include <ArduinoJson.h>
#include <PimItem.h>
#include <PimRecurrence.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "PimSettings.h"

namespace pim::ui {

namespace {

constexpr int64_t kHourMs = 3600000;
// Times outside these are damage or a hostile answer.
constexpr int64_t kEarliest = 946684800;   // 2000-01-01, seconds
constexpr int64_t kLatest = 4102444800;    // 2100-01-01
constexpr int32_t kMaxOffset = 18 * 3600;  // the widest UTC offset

bool saneTimes(const int64_t firstHour, const int32_t offset) {
  return firstHour >= kEarliest && firstHour < kLatest && offset >= -kMaxOffset && offset <= kMaxOffset;
}

int64_t floorDiv(const int64_t a, const int64_t b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0))); }

// The JSON document's memory, from PSRAM so parsing leaves internal RAM for
// TLS (D14). ArduinoJson needs reallocate, so each block keeps its size in
// front.
class PsramJsonAllocator final : public ArduinoJson::Allocator {
 public:
  void* allocate(size_t size) override {
    auto* block = static_cast<uint8_t*>(psramTryAlloc(size + kHeader));
    if (block == nullptr) return nullptr;
    std::memcpy(block, &size, sizeof(size));
    used += size;
    peak = std::max(peak, used);
    return block + kHeader;
  }
  void deallocate(void* pointer) override {
    if (pointer == nullptr) return;
    uint8_t* block = static_cast<uint8_t*>(pointer) - kHeader;
    used -= sizeOf(pointer);
    psramFree(block);
  }
  void* reallocate(void* pointer, size_t size) override {
    if (pointer == nullptr) return allocate(size);
    const size_t old = sizeOf(pointer);
    // Shrinking keeps the block: ArduinoJson's shrinkToFit expects it to
    // succeed. The header keeps the real size, so frees stay counted right.
    if (size <= old) return pointer;
    void* moved = allocate(size);
    if (moved == nullptr) return nullptr;
    std::memcpy(moved, pointer, old);
    deallocate(pointer);
    return moved;
  }
  size_t used = 0;
  size_t peak = 0;  // the most held at once, for logs and tests

 private:
  static constexpr size_t kHeader = sizeof(size_t) > 8 ? sizeof(size_t) : 8;
  static size_t sizeOf(void* pointer) {
    size_t size = 0;
    std::memcpy(&size, static_cast<uint8_t*>(pointer) - kHeader, sizeof(size));
    return size;
  }
};

int16_t tenths16(JsonVariantConst value) {
  if (value.isNull()) return kNoTemperature;
  const double v = std::round(value.as<double>() * 10);
  return static_cast<int16_t>(std::clamp(v, -32767.0, 32767.0));
}
uint16_t scaledU16(JsonVariantConst value, double scale) {
  if (value.isNull()) return kNoValue16;
  const double v = std::round(value.as<double>() * scale);
  return static_cast<uint16_t>(std::clamp(v, 0.0, 65534.0));
}
uint8_t scaledU8(JsonVariantConst value, double scale) {
  if (value.isNull()) return kNoValue8;
  const double v = std::round(value.as<double>() * scale);
  return static_cast<uint8_t>(std::clamp(v, 0.0, 254.0));
}

// "YYYY-MM-DD" or "YYYY-MM-DDTHH:MM" (Open-Meteo's local ISO text).
bool parseLocal(const char* text, uint32_t& date, uint16_t& minute) {
  if (text == nullptr || !std::isdigit(static_cast<unsigned char>(text[0]))) return false;
  unsigned y = 0, mo = 0, d = 0, h = 0, mi = 0;
  const int n = std::sscanf(text, "%4u-%2u-%2uT%2u:%2u", &y, &mo, &d, &h, &mi);
  if (n != 3 && n != 5) return false;
  if (y < 2000 || y >= 2100 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59) return false;
  date = y * 10000 + mo * 100 + d;
  minute = static_cast<uint16_t>(h * 60 + mi);
  return true;
}

// A time value as seconds since 1970, UTC: Unix seconds, or local text
// moved by the place's offset.
bool utcSeconds(JsonVariantConst value, int32_t utcOffset, int64_t& seconds) {
  if (value.is<int64_t>()) {
    seconds = value.as<int64_t>();
    return true;
  }
  uint32_t date = 0;
  uint16_t minute = 0;
  if (!parseLocal(value.as<const char*>(), date, minute)) return false;
  seconds = static_cast<int64_t>(dayNumber(date)) * 86400 + minute * 60 - utcOffset;
  return true;
}

// A daily time value as the place's local date. Unix midnights are rounded
// to the nearest day, since the offset at fetch time is an hour out after a
// daylight-saving change.
bool localDate(JsonVariantConst value, int32_t utcOffset, uint32_t& date) {
  if (value.is<int64_t>()) {
    const int64_t day = floorDiv(value.as<int64_t>() + utcOffset + 43200, 86400);
    if (day < 0 || day > 50000) return false;
    date = dateFromDay(static_cast<int32_t>(day));
    return true;
  }
  uint16_t minute = 0;
  return parseLocal(value.as<const char*>(), date, minute);
}

// Walks parallel arrays together: each [i] on an ArduinoJson array walks a
// linked list, so indexing every field of every hour would be quadratic.
template <size_t N>
class Columns {
 public:
  Columns(JsonObjectConst object, const char* const (&keys)[N]) {
    for (size_t i = 0; i < N; ++i) {
      JsonArrayConst array = object[keys[i]];
      at[i] = array.begin();
      end[i] = array.end();
    }
  }
  bool done() const { return at[0] == end[0]; }
  JsonVariantConst operator[](size_t column) const {
    return at[column] == end[column] ? JsonVariantConst() : *at[column];
  }
  void next() {
    for (size_t i = 0; i < N; ++i) {
      if (at[i] != end[i]) ++at[i];
    }
  }

 private:
  JsonArrayConst::iterator at[N];
  JsonArrayConst::iterator end[N];
};

constexpr const char* kHourly[] = {"time",
                                   "temperature_2m",
                                   "apparent_temperature",
                                   "weather_code",
                                   "is_day",
                                   "precipitation_probability",
                                   "precipitation",
                                   "wind_speed_10m",
                                   "wind_direction_10m",
                                   "wind_gusts_10m",
                                   "uv_index",
                                   "pressure_msl",
                                   "relative_humidity_2m",
                                   "dew_point_2m",
                                   "visibility",
                                   "cloud_cover"};
constexpr const char* kDaily[] = {"time",
                                  "weather_code",
                                  "temperature_2m_max",
                                  "temperature_2m_min",
                                  "precipitation_probability_max",
                                  "precipitation_sum",
                                  "wind_speed_10m_max",
                                  "wind_gusts_10m_max",
                                  "wind_direction_10m_dominant",
                                  "uv_index_max",
                                  "sunrise",
                                  "sunset"};

bool readForecast(const JsonDocument& doc, const int64_t fetchedAtMs, Forecast& forecast) {
  const int32_t offset = doc["utc_offset_seconds"] | 0;
  Columns<std::size(kHourly)> hourly(doc["hourly"], kHourly);
  if (hourly.done()) return false;
  int64_t first = 0;
  if (!utcSeconds(hourly[0], offset, first) || !saneTimes(first, offset)) return false;

  Forecast out;
  out.fetchedAt = fetchedAtMs;
  out.utcOffset = offset;
  out.firstHour = first;
  out.hours.reserve(std::min(doc["hourly"]["time"].size(), kMaxForecastHours));
  for (; !hourly.done() && out.hours.size() < kMaxForecastHours; hourly.next()) {
    // Hours must run one apart; a gap (or a daylight-saving change in ISO
    // text) ends the hours kept.
    int64_t at = 0;
    if (!utcSeconds(hourly[0], offset, at) || at != first + static_cast<int64_t>(out.hours.size()) * 3600) break;
    WeatherHour h;
    h.temperature = tenths16(hourly[1]);
    h.feelsLike = tenths16(hourly[2]);
    h.code = scaledU8(hourly[3], 1);
    h.isDay = scaledU8(hourly[4], 1);
    h.rainChance = scaledU8(hourly[5], 1);
    h.rain = scaledU16(hourly[6], 10);
    h.wind = scaledU16(hourly[7], 10);
    h.windDirection = scaledU16(hourly[8], 1);
    h.gusts = scaledU16(hourly[9], 10);
    h.uvIndex = scaledU8(hourly[10], 10);
    h.pressure = scaledU16(hourly[11], 10);
    h.humidity = scaledU8(hourly[12], 1);
    h.dewPoint = tenths16(hourly[13]);
    h.visibility = scaledU16(hourly[14], 0.1);
    h.cloudCover = scaledU8(hourly[15], 1);
    out.hours.push_back(h);
  }

  Columns<std::size(kDaily)> daily(doc["daily"], kDaily);
  out.days.reserve(std::min(doc["daily"]["time"].size(), kMaxForecastDays));
  for (; !daily.done() && out.days.size() < kMaxForecastDays; daily.next()) {
    WeatherDay d;
    if (!localDate(daily[0], offset, d.date)) break;
    d.code = scaledU8(daily[1], 1);
    d.high = tenths16(daily[2]);
    d.low = tenths16(daily[3]);
    d.rainChance = scaledU8(daily[4], 1);
    d.rain = scaledU16(daily[5], 10);
    d.windMax = scaledU16(daily[6], 10);
    d.gustsMax = scaledU16(daily[7], 10);
    d.windDirection = scaledU16(daily[8], 1);
    d.uvIndex = scaledU8(daily[9], 10);
    if (!daily[10].isNull()) utcSeconds(daily[10], offset, d.sunrise);
    if (!daily[11].isNull()) utcSeconds(daily[11], offset, d.sunset);
    out.days.push_back(d);
  }
  if (out.hours.empty()) return false;
  forecast = std::move(out);
  return true;
}

}  // namespace

int32_t roundCoordinate(const double degrees) { return static_cast<int32_t>(std::lround(degrees * 100)); }

void weatherCacheName(const int32_t latitude, const int32_t longitude, char* out, const size_t size) {
  std::snprintf(out, size, "w_%ld_%ld.bin", static_cast<long>(latitude), static_cast<long>(longitude));
}

bool parseForecast(const char* json, const size_t length, const int64_t fetchedAtMs, Forecast& forecast,
                   size_t* jsonPeak) {
  PsramJsonAllocator allocator;
  bool ok = false;
  {
    // The filter keeps only the arrays above; everything else is skipped.
    JsonDocument filter(&allocator);
    filter["utc_offset_seconds"] = true;
    for (const char* key : kHourly) filter["hourly"][key] = true;
    for (const char* key : kDaily) filter["daily"][key] = true;
    JsonDocument doc(&allocator);
    if (!deserializeJson(doc, json, length, DeserializationOption::Filter(filter))) {
      ok = readForecast(doc, fetchedAtMs, forecast);
    }
  }
  if (jsonPeak != nullptr) *jsonPeak = allocator.peak;
  return ok;
}

// ---- Requests ----

void coordinateText(const int32_t hundredths, char* out, const size_t size) {
  const int64_t value = hundredths;
  const int64_t magnitude = value < 0 ? -value : value;
  std::snprintf(out, size, "%s%ld.%02ld", value < 0 ? "-" : "", static_cast<long>(magnitude / 100),
                static_cast<long>(magnitude % 100));
}

namespace {

constexpr bool startsWithTime(const char* key) {
  return key[0] == 't' && key[1] == 'i' && key[2] == 'm' && key[3] == 'e' && key[4] == '\0';
}
static_assert(startsWithTime(kHourly[0]) && startsWithTime(kDaily[0]), "appendFields skips the time column");

void appendFields(std::string& out, const char* name, const char* const* keys, const size_t count) {
  out += '&';
  out += name;
  out += '=';
  // The first key is "time", which Open-Meteo always sends.
  for (size_t i = 1; i < count; ++i) {
    if (i > 1) out += ',';
    out += keys[i];
  }
}

}  // namespace

void forecastUrl(const int32_t latitude, const int32_t longitude, std::string& out) {
  char lat[16];
  char lon[16];
  coordinateText(latitude, lat, sizeof(lat));
  coordinateText(longitude, lon, sizeof(lon));
  out = "https://api.open-meteo.com/v1/forecast?latitude=";
  out += lat;
  out += "&longitude=";
  out += lon;
  appendFields(out, "hourly", kHourly, std::size(kHourly));
  appendFields(out, "daily", kDaily, std::size(kDaily));
  out += "&forecast_days=7&timezone=auto&timeformat=unixtime";
}

void placeSearchUrl(const char* name, size_t length, std::string& out) {
  length = utf8Cut(name, length, kMaxPlaceQuery);
  out = "https://geocoding-api.open-meteo.com/v1/search?name=";
  static constexpr char kHex[] = "0123456789ABCDEF";
  for (size_t i = 0; i < length; ++i) {
    const auto c = static_cast<unsigned char>(name[i]);
    if (std::isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~') {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += kHex[c >> 4];
      out += kHex[c & 0x0F];
    }
  }
  out += "&count=10&format=json";
}

bool parsePlaceResults(const char* json, const size_t length, PVector<PlaceResult>& out) {
  out.clear();
  PsramJsonAllocator allocator;
  JsonDocument filter(&allocator);
  filter["generationtime_ms"] = true;
  JsonObject entry = filter["results"].add<JsonObject>();
  for (const char* key : {"name", "latitude", "longitude", "admin1", "country"}) entry[key] = true;
  JsonDocument doc(&allocator);
  if (deserializeJson(doc, json, length, DeserializationOption::Filter(filter))) return false;
  if (!doc.is<JsonObjectConst>()) return false;
  JsonArrayConst results = doc["results"];
  if (results.isNull()) return doc["generationtime_ms"].is<double>();  // a reply with nothing found
  for (JsonObjectConst result : results) {
    if (out.size() >= kMaxPlaceResults) break;
    const char* name = result["name"];
    if (name == nullptr || *name == '\0' || !result["latitude"].is<double>() || !result["longitude"].is<double>()) {
      continue;
    }
    PlaceResult place;
    place.name.assign(name);
    const char* admin = result["admin1"];
    const char* country = result["country"];
    if (admin != nullptr && *admin != '\0') place.region.assign(admin);
    if (country != nullptr && *country != '\0') {
      if (!place.region.empty()) place.region.append(", ");
      place.region.append(country);
    }
    place.latitude = roundCoordinate(result["latitude"].as<double>());
    place.longitude = roundCoordinate(result["longitude"].as<double>());
    if (place.latitude < -9000 || place.latitude > 9000 || place.longitude < -18000 || place.longitude > 18000) {
      continue;
    }
    out.push_back(std::move(place));
  }
  return true;
}

bool forecastStale(const int64_t fetchedAtMs, const int64_t nowMs, const uint8_t staleHours) {
  if (fetchedAtMs <= 0 || fetchedAtMs > nowMs) return true;
  return nowMs - fetchedAtMs >= static_cast<int64_t>(staleHours) * kHourMs;
}

// ---- Cache file ----

namespace {

constexpr uint8_t kMagic[3] = {'P', 'W', 'F'};
constexpr uint8_t kCacheVersion = 1;
constexpr size_t kHourSize = 24;
constexpr size_t kDaySize = 35;
constexpr size_t kHeaderSize = 4 + 8 + 4 + 4 + 4 + 8 + 2 + 2;

class Writer {
 public:
  explicit Writer(PVector<uint8_t>& out) : out(out) {}
  void u8(uint8_t v) { out.push_back(v); }
  void u16(uint16_t v) {
    u8(v & 0xFF);
    u8(v >> 8);
  }
  void u32(uint32_t v) {
    u16(v & 0xFFFF);
    u16(v >> 16);
  }
  void u64(uint64_t v) {
    u32(static_cast<uint32_t>(v));
    u32(static_cast<uint32_t>(v >> 32));
  }

 private:
  PVector<uint8_t>& out;
};

class Reader {
 public:
  explicit Reader(const uint8_t* data) : data(data) {}
  uint8_t u8() { return data[at++]; }
  uint16_t u16() {
    const uint16_t lo = u8();
    return static_cast<uint16_t>(lo | (u8() << 8));
  }
  uint32_t u32() {
    const uint32_t lo = u16();
    return lo | (static_cast<uint32_t>(u16()) << 16);
  }
  uint64_t u64() {
    const uint64_t lo = u32();
    return lo | (static_cast<uint64_t>(u32()) << 32);
  }

 private:
  const uint8_t* data;
  size_t at = 0;
};

}  // namespace

void encodeForecast(const Forecast& f, PVector<uint8_t>& out) {
  const size_t hours = std::min(f.hours.size(), kMaxForecastHours);
  const size_t days = std::min(f.days.size(), kMaxForecastDays);
  out.clear();
  out.reserve(kHeaderSize + hours * kHourSize + days * kDaySize);
  Writer w(out);
  for (uint8_t b : kMagic) w.u8(b);
  w.u8(kCacheVersion);
  w.u64(static_cast<uint64_t>(f.fetchedAt));
  w.u32(static_cast<uint32_t>(f.latitude));
  w.u32(static_cast<uint32_t>(f.longitude));
  w.u32(static_cast<uint32_t>(f.utcOffset));
  w.u64(static_cast<uint64_t>(f.firstHour));
  w.u16(static_cast<uint16_t>(hours));
  w.u16(static_cast<uint16_t>(days));
  for (size_t i = 0; i < hours; ++i) {
    const WeatherHour& h = f.hours[i];
    w.u16(static_cast<uint16_t>(h.temperature));
    w.u16(static_cast<uint16_t>(h.feelsLike));
    w.u16(static_cast<uint16_t>(h.dewPoint));
    w.u16(h.rain);
    w.u16(h.wind);
    w.u16(h.gusts);
    w.u16(h.windDirection);
    w.u16(h.pressure);
    w.u16(h.visibility);
    w.u8(h.code);
    w.u8(h.isDay);
    w.u8(h.rainChance);
    w.u8(h.humidity);
    w.u8(h.cloudCover);
    w.u8(h.uvIndex);
  }
  for (size_t i = 0; i < days; ++i) {
    const WeatherDay& d = f.days[i];
    w.u32(d.date);
    w.u64(static_cast<uint64_t>(d.sunrise));
    w.u64(static_cast<uint64_t>(d.sunset));
    w.u16(static_cast<uint16_t>(d.high));
    w.u16(static_cast<uint16_t>(d.low));
    w.u16(d.rain);
    w.u16(d.windMax);
    w.u16(d.gustsMax);
    w.u16(d.windDirection);
    w.u8(d.code);
    w.u8(d.rainChance);
    w.u8(d.uvIndex);
  }
}

bool decodeForecast(const uint8_t* data, const size_t size, Forecast& f) {
  if (size < kHeaderSize || std::memcmp(data, kMagic, sizeof(kMagic)) != 0) return false;
  if (data[3] != kCacheVersion) return false;  // a cache is only a copy: fetch again
  Reader r(data + 4);
  Forecast out;
  out.fetchedAt = static_cast<int64_t>(r.u64());
  out.latitude = static_cast<int32_t>(r.u32());
  out.longitude = static_cast<int32_t>(r.u32());
  out.utcOffset = static_cast<int32_t>(r.u32());
  out.firstHour = static_cast<int64_t>(r.u64());
  const uint16_t hourCount = r.u16();
  const uint16_t dayCount = r.u16();
  if (!saneTimes(out.firstHour, out.utcOffset) || hourCount > kMaxForecastHours || dayCount > kMaxForecastDays) {
    return false;
  }
  if (size != kHeaderSize + hourCount * kHourSize + dayCount * kDaySize) return false;
  out.hours.reserve(hourCount);
  for (uint16_t i = 0; i < hourCount; ++i) {
    WeatherHour h;
    h.temperature = static_cast<int16_t>(r.u16());
    h.feelsLike = static_cast<int16_t>(r.u16());
    h.dewPoint = static_cast<int16_t>(r.u16());
    h.rain = r.u16();
    h.wind = r.u16();
    h.gusts = r.u16();
    h.windDirection = r.u16();
    h.pressure = r.u16();
    h.visibility = r.u16();
    h.code = r.u8();
    h.isDay = r.u8();
    h.rainChance = r.u8();
    h.humidity = r.u8();
    h.cloudCover = r.u8();
    h.uvIndex = r.u8();
    out.hours.push_back(h);
  }
  out.days.reserve(dayCount);
  for (uint16_t i = 0; i < dayCount; ++i) {
    WeatherDay d;
    d.date = r.u32();
    d.sunrise = static_cast<int64_t>(r.u64());
    d.sunset = static_cast<int64_t>(r.u64());
    d.high = static_cast<int16_t>(r.u16());
    d.low = static_cast<int16_t>(r.u16());
    d.rain = r.u16();
    d.windMax = r.u16();
    d.gustsMax = r.u16();
    d.windDirection = r.u16();
    d.code = r.u8();
    d.rainChance = r.u8();
    d.uvIndex = r.u8();
    out.days.push_back(d);
  }
  f = std::move(out);
  return true;
}

// ---- Using the forecast ----

WeatherKind weatherKind(const uint8_t code) {
  switch (code) {
    case 0:
      return WeatherKind::Clear;
    case 1:
    case 2:
      return WeatherKind::PartlyCloudy;
    case 3:
      return WeatherKind::Cloudy;
    case 45:
    case 48:
      return WeatherKind::Fog;
    case 51:
    case 53:
    case 55:
      return WeatherKind::Drizzle;
    case 56:
    case 57:
    case 66:
    case 67:
      return WeatherKind::FreezingRain;
    case 61:
    case 63:
    case 65:
      return WeatherKind::Rain;
    case 71:
    case 73:
    case 75:
    case 77:
      return WeatherKind::Snow;
    case 80:
    case 81:
    case 82:
      return WeatherKind::RainShowers;
    case 85:
    case 86:
      return WeatherKind::SnowShowers;
    case 95:
    case 96:
    case 99:
      return WeatherKind::Thunder;
    default:
      return WeatherKind::Unknown;
  }
}

int64_t hourTime(const Forecast& forecast, const int index) {
  return forecast.firstHour * 1000 + static_cast<int64_t>(index) * kHourMs;
}

int nearestHour(const Forecast& forecast, const int64_t atMs) {
  const int64_t from = atMs - forecast.firstHour * 1000 + kHourMs / 2;
  if (from < 0) return -1;
  const int64_t index = from / kHourMs;
  return index < static_cast<int64_t>(forecast.hours.size()) ? static_cast<int>(index) : -1;
}

int rainHour(const Forecast& forecast, const int64_t atMs) {
  const int64_t index = floorDiv(atMs - forecast.firstHour * 1000, kHourMs) + 1;
  return index >= 0 && index < static_cast<int64_t>(forecast.hours.size()) ? static_cast<int>(index) : -1;
}

const WeatherDay* weatherDay(const Forecast& forecast, const uint32_t date) {
  for (const WeatherDay& d : forecast.days) {
    if (d.date == date) return &d;
  }
  return nullptr;
}

void hoursOfDay(const Forecast& forecast, const LocalTime& time, const uint32_t date, int& first, int& count) {
  first = 0;
  count = 0;
  for (size_t i = 0; i < forecast.hours.size(); ++i) {
    uint32_t d = 0;
    uint16_t minute = 0;
    time.split(hourTime(forecast, static_cast<int>(i)), d, minute);
    if (d < date) continue;
    if (d > date) break;
    if (count == 0) first = static_cast<int>(i);
    ++count;
  }
}

bool isWet(const WeatherHour& hour, const RainRule& rule) {
  return (hour.rainChance != kNoValue8 && hour.rainChance >= rule.chance) ||
         (hour.rain != kNoValue16 && hour.rain >= rule.amount);
}

bool quickAnswers(const Forecast& forecast, const LocalTime& time, const int64_t nowMs, const RainRule& rule,
                  QuickAnswers& answers) {
  answers = QuickAnswers{};
  const int now = rainHour(forecast, nowMs);
  if (now < 0) return false;
  // Reading i covers the hour before it, so its rain starts an hour earlier.
  const int end = std::min(now + 24, static_cast<int>(forecast.hours.size()));
  bool wet = false;
  for (int i = now; i < end; ++i) {
    if (!wet && isWet(forecast.hours[i], rule)) {
      wet = true;
      answers.rain = i == now ? QuickAnswers::Rain::Now : QuickAnswers::Rain::Later;
      if (i != now) answers.rainStarts = hourTime(forecast, i) - kHourMs;
    } else if (wet && !isWet(forecast.hours[i], rule)) {
      answers.rainStops = hourTime(forecast, i) - kHourMs;
      break;
    }
  }
  uint32_t today = 0;
  uint16_t minute = 0;
  time.split(nowMs, today, minute);
  const WeatherDay* day = weatherDay(forecast, today);
  if (day != nullptr && day->high != kNoTemperature) {
    answers.high = day->high;
    int first = 0;
    int count = 0;
    hoursOfDay(forecast, time, today, first, count);
    for (int i = first; i < first + count; ++i) {
      const int16_t t = forecast.hours[i].temperature;
      if (t != kNoTemperature && t >= day->high) {
        answers.highAt = hourTime(forecast, i);
        break;
      }
    }
  }
  return true;
}

void rainWarnings(PimStore& store, const Forecast& forecast, const EventTimes& times, const uint8_t threshold,
                  const int64_t nowMs, PVector<RainWarning>& out) {
  const LocalTime& time = times.device();
  out.clear();
  const int64_t endMs = nowMs + 48 * kHourMs;
  uint32_t today = 0;
  uint32_t lastDay = 0;
  uint16_t minute = 0;
  time.split(nowMs, today, minute);
  time.split(endMs, lastDay, minute);
  Item item;
  for (const PimStore::Occurrence& o : deviceOccurrences(store, today, lastDay, times)) {
    RainWarning w;
    w.item = o.item;
    w.occurrence = o.eventDate;
    w.startTime = o.startTime;
    if (o.startTime == ItemSummary::kNoTime) {
      // An all-day event warns on its wettest day inside the 48 hours.
      bool found = false;
      for (uint32_t date = std::max(o.date, today); date <= std::min(o.endDate, lastDay); date = addDays(date, 1)) {
        const WeatherDay* day = weatherDay(forecast, date);
        if (day == nullptr || day->rainChance == kNoValue8) continue;
        if (!found || day->rainChance > w.chance) {
          w.chance = day->rainChance;
          w.date = date;
          found = true;
        }
      }
      if (!found) continue;
    } else {
      w.date = o.date;
      const int64_t start = time.join(o.date, o.startTime);
      if (start < nowMs || start >= endMs) continue;
      const int hour = rainHour(forecast, start);
      if (hour < 0 || forecast.hours[hour].rainChance == kNoValue8) continue;
      w.chance = forecast.hours[hour].rainChance;
    }
    if (w.chance < threshold) continue;
    // Outdoor means it has a location; read the card only for wet events.
    if (!store.getItem(o.item, item) || item.location.empty()) continue;
    out.push_back(w);
  }
  std::sort(out.begin(), out.end(), [](const RainWarning& a, const RainWarning& b) {
    if (a.date != b.date) return a.date < b.date;
    // All-day ones first: kNoTime is the largest value.
    const int at = a.startTime == ItemSummary::kNoTime ? -1 : a.startTime;
    const int bt = b.startTime == ItemSummary::kNoTime ? -1 : b.startTime;
    if (at != bt) return at < bt;
    return a.item < b.item;
  });
}

#if CROSSPDA_DEV_WEATHER
bool shiftForecastToDate(Forecast& forecast, const uint32_t today) {
  if (forecast.days.empty()) return false;
  const int32_t days = dayNumber(today) - dayNumber(forecast.days[0].date);
  const int64_t seconds = static_cast<int64_t>(days) * 86400;
  if (!forecast.hours.empty()) forecast.firstHour += seconds;
  for (WeatherDay& day : forecast.days) {
    day.date = addDays(day.date, days);
    if (day.sunrise != 0) day.sunrise += seconds;
    if (day.sunset != 0) day.sunset += seconds;
  }
  return true;
}
#endif

}  // namespace pim::ui

#endif  // CROSSPDA_PIM || !ARDUINO
