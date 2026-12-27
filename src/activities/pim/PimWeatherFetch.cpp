#if CROSSPDA_PIM

// Dummy weather (design D40): CROSSPDA_DEV_WEATHER is set in PimWeather.h.

#include "PimWeatherFetch.h"

#include <Arduino.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <PimMemory.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>

#if CROSSPDA_DEV_WEATHER
#include <PimRecurrence.h>
#endif

#include "PimService.h"
#include "WifiCredentialStore.h"
#include "network/HttpDownloader.h"
#include "network/RadioOwner.h"
#include "network/SavedWifiJoin.h"

#if CROSSPDA_NEWS
#include "activities/news/NewsFetch.h"
#endif

namespace {

using pim::ui::Forecast;
using pim::ui::PlaceResult;
using pim_weather::JobState;

constexpr unsigned long kJobLimitMs = 20000;  // D14: the whole job, joining included
constexpr unsigned long kMinRequestMs = 500;  // the shortest socket wait given to a request
constexpr size_t kForecastCap = 64 * 1024;    // a 7-day reply is about 15 KB
constexpr size_t kSearchCap = 32 * 1024;      // 10 results are about 4 KB
constexpr size_t kCacheCap = 64 * 1024;
// The TLS handshake runs on this stack; the high-water mark is logged.
constexpr uint32_t kStackBytes = 16 * 1024;
constexpr uint16_t kMinBattery = 20;  // %, as for the Wi-Fi join at sleep

// A job's inputs, copied on the loop task so the worker reads no settings.
// Positions only: names stay on the loop task.
struct Job {
  bool search = false;
  char query[pim::ui::kMaxPlaceQuery + 1] = "";
  size_t queryLength = 0;
  int32_t latitude[pim::ui::kMaxWeatherPlaces] = {};
  int32_t longitude[pim::ui::kMaxWeatherPlaces] = {};
  size_t placeCount = 0;
  uint8_t staleHours = 0;  // 0: every place, stale or not
  bool wasConnected = false;
};

std::atomic<bool> running{false};
std::atomic<bool> cancel{false};
// Set when stopJob stopped waiting: the radio may have a new owner by then.
std::atomic<bool> abandoned{false};
std::atomic<uint8_t> state{static_cast<uint8_t>(JobState::Idle)};
// Set before a job starts (and before its task is created).
unsigned long jobStart = 0;
// Written by the worker before it sets Done; read by the loop task after.
pim::PVector<PlaceResult> found;

void setState(const JobState next) { state.store(static_cast<uint8_t>(next)); }

unsigned long remainingMs() {
  const unsigned long used = millis() - jobStart;
  return used < kJobLimitMs ? kJobLimitMs - used : 0;
}

void cachePath(const int32_t latitude, const int32_t longitude, char* out, const size_t size) {
  char name[40];
  pim::ui::weatherCacheName(latitude, longitude, name, sizeof(name));
  std::snprintf(out, size, "%s/%s", pim_weather::kCacheDir, name);
}

// TLS needs its share of internal RAM (HttpDownloader), checked again after
// the join, which uses some.
bool heapAllowsTls(const char* when) {
  const uint32_t free = ESP.getFreeHeap();
  const uint32_t largest = ESP.getMaxAllocHeap();
  LOG_INF("WTH", "Heap %s: %u free, %u largest", when, static_cast<unsigned>(free), static_cast<unsigned>(largest));
  return free >= HttpDownloader::MIN_TLS_FREE_HEAP && largest >= HttpDownloader::MIN_TLS_MAX_ALLOC;
}

// Fetches `url` into `buffer`, ending at the job's limit or on cancel.
// HttpDownloader logs the whole URL (position or typed name) at debug level only.
bool fetchBody(const std::string& url, pim::PsramBuffer& buffer, size_t& length) {
  length = 0;
  bool full = false;
  HttpDownloader::FetchOptions options;
  options.shouldAbort = pim_weather::jobExpired;
  options.timeoutMs = std::max(remainingMs(), kMinRequestMs);
  const bool ok = HttpDownloader::fetchUrl(
      url,
      [&](const uint8_t* data, const size_t size) {
        if (length + size > buffer.size()) {
          full = true;
          return false;
        }
        std::memcpy(buffer.data() + length, data, size);
        length += size;
        return true;
      },
      options);
  if (!ok) {
    LOG_INF("WTH", "Request failed (status %d%s%s)", HttpDownloader::lastStatus(), full ? ", too long" : "",
            pim_weather::jobExpired() ? ", out of time" : "");
  }
  return ok;
}

bool readCacheFile(const int32_t latitude, const int32_t longitude, Forecast& out) {
  char path[96];
  cachePath(latitude, longitude, path, sizeof(path));
  HalFile file;
  if (!Storage.exists(path) || !Storage.openFileForRead("WTH", path, file)) return false;
  const size_t size = file.fileSize();
  if (size == 0 || size > kCacheCap) return false;
  pim::PsramBuffer bytes(size);
  if (!bytes.ok() || file.read(bytes.data(), size) != static_cast<int>(size)) return false;
  return pim::ui::decodeForecast(bytes.data(), size, out);
}

bool writeCache(const Forecast& forecast) {
  pim::PVector<uint8_t> bytes;
  pim::ui::encodeForecast(forecast, bytes);
  char path[96];
  cachePath(forecast.latitude, forecast.longitude, path, sizeof(path));
  char temp[100];
  std::snprintf(temp, sizeof(temp), "%s.tmp", path);
  Storage.mkdir(pim_weather::kCacheDir);
  {
    HalFile file;
    if (!Storage.openFileForWrite("WTH", temp, file)) return false;
    if (file.write(bytes.data(), bytes.size()) != bytes.size()) return false;
  }
  return Storage.replaceFile(temp, path);
}

// One place's forecast, fetched, parsed and cached. No position in the log.
bool fetchPlace(const int32_t latitude, const int32_t longitude, pim::PsramBuffer& buffer) {
  std::string url;
  pim::ui::forecastUrl(latitude, longitude, url);
  size_t length = 0;
  if (!fetchBody(url, buffer, length)) return false;
  Forecast forecast;
  size_t peak = 0;
  // The join starts a clock sync. If the clock is still unset, fetchedAt is
  // 0: the age is unknown and the forecast counts as stale.
  const int64_t now = PIM_SERVICE.nowMs();
  if (!pim::ui::parseForecast(reinterpret_cast<const char*>(buffer.data()), length, now, forecast, &peak)) {
    LOG_ERR("WTH", "Not a forecast (%u bytes)", static_cast<unsigned>(length));
    return false;
  }
  forecast.latitude = latitude;
  forecast.longitude = longitude;
  const bool saved = writeCache(forecast);
  LOG_INF("WTH", "Forecast: %u bytes, JSON peak %u, %u hours%s%s", static_cast<unsigned>(length),
          static_cast<unsigned>(peak), static_cast<unsigned>(forecast.hours.size()), now == 0 ? ", clock unset" : "",
          saved ? "" : ", not cached");
  return saved;
}

#if CROSSPDA_DEV_WEATHER
constexpr const char* kDevForecast = "/CrossPDA/dev/forecast.json";

// Loop task. With the dev file on the card, a place's cache is the file's
// forecast moved to start today (the date at the file's UTC offset),
// written again when the cached one starts on another day. While a job runs
// the forecast is only returned, so the worker alone writes cache files.
// No file: nothing changes.
bool devForecast(const int32_t latitude, const int32_t longitude, Forecast& out) {
  const int64_t now = PIM_SERVICE.nowMs();
  if (now <= 0 || !Storage.exists(kDevForecast)) return false;
  const auto todayAt = [now](const int32_t utcOffset) {
    return pim::dateFromDay(static_cast<int32_t>((now / 1000 + utcOffset) / 86400));
  };
  if (readCacheFile(latitude, longitude, out) && !out.days.empty() && out.days[0].date == todayAt(out.utcOffset)) {
    return true;
  }
  HalFile file;
  if (!Storage.openFileForRead("WTH", kDevForecast, file)) return false;
  const size_t size = file.fileSize();
  if (size == 0 || size > kForecastCap) return false;
  pim::PsramBuffer json(size);
  if (!json.ok() || file.read(json.data(), size) != static_cast<int>(size)) return false;
  Forecast forecast;
  if (!pim::ui::parseForecast(reinterpret_cast<const char*>(json.data()), size, now, forecast) ||
      !pim::ui::shiftForecastToDate(forecast, todayAt(forecast.utcOffset))) {
    LOG_ERR("WTH", "Dummy weather: %s is not a forecast", kDevForecast);
    return false;
  }
  forecast.latitude = latitude;
  forecast.longitude = longitude;
  if (!running.load() && !writeCache(forecast)) LOG_ERR("WTH", "Dummy weather not cached");
  LOG_INF("WTH", "Dummy weather from %s", kDevForecast);
  out = std::move(forecast);
  return true;
}
#endif

// The Offline status mark (spec pim-appearance): on when a request found no
// network, off once a request joined one (Failed is past the join) or Wi-Fi
// is up (clearOfflineIfOnline). RAM only, so a wake from deep sleep starts
// without it. Any task.
void markNetwork(const JobState end) {
  if (end == JobState::NoWifi) PIM_SERVICE.setStatusMark(pim::ui::StatusMark::Offline, true);
  if (end == JobState::Done || end == JobState::Failed) {
    PIM_SERVICE.setStatusMark(pim::ui::StatusMark::Offline, false);
  }
}

// The places of `job` to fetch, by index: all, or with staleHours set, those
// whose cached forecast is missing or stale.
size_t placesToFetch(const Job& job, size_t* out) {
  if (job.staleHours == 0) {
    for (size_t i = 0; i < job.placeCount; ++i) out[i] = i;
    return job.placeCount;
  }
  const int64_t now = PIM_SERVICE.nowMs();
  size_t count = 0;
  for (size_t i = 0; i < job.placeCount; ++i) {
    Forecast cached;
    const bool have = readCacheFile(job.latitude[i], job.longitude[i], cached);
    if (!have || pim::ui::forecastStale(cached.fetchedAt, now, job.staleHours)) out[count++] = i;
  }
  return count;
}

JobState runForecasts(const Job& job) {
  size_t chosen[pim::ui::kMaxWeatherPlaces];
  const size_t count = placesToFetch(job, chosen);
  if (count == 0) {
    LOG_DBG("WTH", "Every forecast is recent");
    return JobState::Done;
  }
  pim::PsramBuffer buffer(kForecastCap);
  if (!buffer.ok()) {
    LOG_ERR("WTH", "OOM: forecast buffer");
    return JobState::NoMemory;
  }
  if (!job.wasConnected && !savedwifi::join(&pim_weather::jobExpired)) return JobState::NoWifi;
  if (!heapAllowsTls("after join")) return JobState::NoMemory;
  bool allFetched = true;
  for (size_t i = 0; i < count; ++i) {
    if (pim_weather::jobExpired()) {
      allFetched = false;
      break;
    }
    allFetched &= fetchPlace(job.latitude[chosen[i]], job.longitude[chosen[i]], buffer);
  }
  return allFetched ? JobState::Done : JobState::Failed;
}

JobState runSearch(const Job& job) {
  pim::PsramBuffer buffer(kSearchCap);
  if (!buffer.ok()) return JobState::NoMemory;
  if (!job.wasConnected && !savedwifi::join(&pim_weather::jobExpired)) return JobState::NoWifi;
  if (!heapAllowsTls("after join")) return JobState::NoMemory;
  // The request carries the typed name: Open-Meteo sees what was searched for.
  std::string url;
  pim::ui::placeSearchUrl(job.query, job.queryLength, url);
  size_t length = 0;
  pim::PVector<PlaceResult> results;
  if (!fetchBody(url, buffer, length) ||
      !pim::ui::parsePlaceResults(reinterpret_cast<const char*>(buffer.data()), length, results)) {
    return JobState::Failed;
  }
  found.swap(results);
  return JobState::Done;
}

void worker(void* param) {
  std::unique_ptr<Job> job(static_cast<Job*>(param));
  JobState end = job->search ? runSearch(*job) : runForecasts(*job);
  // Wi-Fi is turned off only by the last job using it (RadioOwner.h), if a
  // job joined it and nobody gave up waiting for it; otherwise sleep or the
  // next Wi-Fi screen owns the radio.
  if (radio_owner::release(radio_owner::kWeather, !abandoned.load()) && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
  if (cancel.load()) {
    pim::PVector<PlaceResult>().swap(found);
    end = JobState::Idle;
  }
  markNetwork(end);
  LOG_INF("WTH", "Job done in %lu ms: lowest heap %u; stack %u bytes unused", millis() - jobStart,
          static_cast<unsigned>(ESP.getMinFreeHeap()), static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
  job.reset();
  setState(end);
  running.store(false);
  vTaskDelete(nullptr);
}

// Loop task: checks the radio, battery and memory, then starts the worker.
JobState start(std::unique_ptr<Job> job) {
  if (!job) return JobState::NoMemory;
  if (running.load()) return JobState::Busy;
#if CROSSPDA_NEWS
  // A News refresh owns the radio until it ends.
  if (news_fetch::busy()) return JobState::Busy;
#endif
  job->wasConnected = WiFi.status() == WL_CONNECTED;
  if (!job->wasConnected) {
    // Another screen has the radio (the web server, a Wi-Fi screen): leave it.
    if (WiFi.getMode() != WIFI_MODE_NULL) {
      LOG_INF("WTH", "Wi-Fi in use elsewhere; no request");
      return JobState::Failed;
    }
    uint16_t battery = 0;
    if (powerManager.readBatteryPercentage(battery) && battery < kMinBattery) {
      LOG_INF("WTH", "Battery %u%% is below %u%%; no request", battery, kMinBattery);
      return JobState::Failed;
    }
    WIFI_STORE.loadFromFile();
    if (WIFI_STORE.getCredentialCount() == 0) {
      LOG_INF("WTH", "No saved Wi-Fi network; no request");
      markNetwork(JobState::NoWifi);
      return JobState::NoWifi;
    }
  }
  // The worker's stack comes out of the same internal heap.
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP + kStackBytes ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    LOG_INF("WTH", "Too little internal heap (%u free, %u largest); no request",
            static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMaxAllocHeap()));
    return JobState::NoMemory;
  }
  pim::PVector<PlaceResult>().swap(found);
  cancel.store(false);
  abandoned.store(false);
  jobStart = millis();
  setState(JobState::Running);
  running.store(true);
  const bool joined = job->wasConnected;
  Job* raw = job.release();
  radio_owner::take(radio_owner::kWeather, joined);
  if (xTaskCreate(&worker, "PimWeather", kStackBytes, raw, 1, nullptr) != pdPASS) {
    radio_owner::release(radio_owner::kWeather, false);
    delete raw;
    running.store(false);
    setState(JobState::Idle);
    LOG_ERR("WTH", "Worker not started");
    return JobState::NoMemory;
  }
  return JobState::Running;
}

// The saved places, the default first so it is fetched if time runs short.
// Loop task.
bool fillPlaces(Job& job) {
  if (!PIM_SERVICE.isOpen()) return false;
  const pim::ui::WeatherSettings& weather = PIM_SERVICE.settings().weather;
  const size_t count = weather.places.size();
  for (size_t n = 0; n < count; ++n) {
    const size_t i = (weather.defaultPlace + n) % count;
    job.latitude[job.placeCount] = weather.places[i].latitude;
    job.longitude[job.placeCount] = weather.places[i].longitude;
    ++job.placeCount;
  }
  return job.placeCount > 0;
}

}  // namespace

namespace pim_weather {

bool stopJob(const unsigned long waitMs) {
  if (!running.load()) return true;
  cancel.store(true);
  const unsigned long waitStart = millis();
  while (running.load() && millis() - waitStart < waitMs) delay(20);
  if (!running.load()) return true;
  abandoned.store(true);
  LOG_ERR("WTH", "Weather job still running after %lu ms", waitMs);
  return false;
}

bool sleepFetchDue() {
  if (running.load() || !PIM_SERVICE.isOpen() || !pim::ui::fetchesOnDevice(PIM_SERVICE.settings().weather)) {
    return false;
  }
  Job job;
  job.staleHours = PIM_SERVICE.settings().weather.staleHours;
  size_t chosen[pim::ui::kMaxWeatherPlaces];
  if (!fillPlaces(job) || placesToFetch(job, chosen) == 0) return false;
  cancel.store(false);
  jobStart = millis();
  return true;
}

bool jobExpired() { return cancel.load() || millis() - jobStart >= kJobLimitMs; }

void fetchAtSleep() {
  Job job;
  job.staleHours = PIM_SERVICE.settings().weather.staleHours;
  job.wasConnected = true;
  if (!fillPlaces(job)) return;
  const JobState end = runForecasts(job);
  LOG_INF("WTH", "Sleep fetch %s in %lu ms", end == JobState::Done ? "done" : "incomplete", millis() - jobStart);
}

JobState startRefresh() {
  std::unique_ptr<Job> job(new (std::nothrow) Job());
  if (job && !fillPlaces(*job)) return JobState::Done;
  return start(std::move(job));
}

JobState startPlaceFetch(const int32_t latitude, const int32_t longitude) {
  std::unique_ptr<Job> job(new (std::nothrow) Job());
  if (job) {
    job->latitude[0] = latitude;
    job->longitude[0] = longitude;
    job->placeCount = 1;
  }
  return start(std::move(job));
}

JobState startSearch(const char* name, const size_t length) {
  std::unique_ptr<Job> job(new (std::nothrow) Job());
  if (job) {
    job->search = true;
    // Cut on a character boundary, as placeSearchUrl does.
    job->queryLength = pim::ui::utf8Cut(name, length, pim::ui::kMaxPlaceQuery);
    std::memcpy(job->query, name, job->queryLength);
    job->query[job->queryLength] = '\0';
  }
  return start(std::move(job));
}

JobState jobState() {
  // The worker sets its end state just before `running` clears.
  return running.load() ? JobState::Running : static_cast<JobState>(state.load());
}

bool busy() { return running.load(); }

void takeSearchResults(pim::PVector<PlaceResult>& out) {
  if (running.load() || jobState() != JobState::Done) return;
  out.swap(found);
  pim::PVector<PlaceResult>().swap(found);
}

void clearJob() {
  if (running.load()) return;
  pim::PVector<PlaceResult>().swap(found);
  setState(JobState::Idle);
}

void clearOfflineIfOnline() {
  const uint8_t offline = pim::ui::markBit(pim::ui::StatusMark::Offline);
  if ((PIM_SERVICE.statusMarks() & offline) != 0 && WiFi.status() == WL_CONNECTED) {
    PIM_SERVICE.setStatusMark(pim::ui::StatusMark::Offline, false);
  }
}

bool readCachedForecast(const int32_t latitude, const int32_t longitude, Forecast& out) {
#if CROSSPDA_DEV_WEATHER
  if (devForecast(latitude, longitude, out)) return true;
#endif
  return readCacheFile(latitude, longitude, out);
}

}  // namespace pim_weather

#endif  // CROSSPDA_PIM
