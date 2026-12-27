#if CROSSPDA_NEWS

#if !CROSSPDA_PIM
#error "CROSSPDA_NEWS needs CROSSPDA_PIM (the clock and the weather job's radio use)"
#endif

#include "NewsFetch.h"

#include <Arduino.h>
#include <FetchOrigin.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <SecureHttpClient.h>
#include <WiFi.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <strings.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>

#include "CrossPointState.h"
#include "WifiCredentialStore.h"
#include "activities/pim/PimService.h"
#include "activities/pim/PimWeatherFetch.h"
#include "network/HttpDownloader.h"
#include "network/RadioOwner.h"
#include "network/SavedWifiJoin.h"
#include "network/WifiPowerSaveGuard.h"
#include "util/BookCacheUtils.h"
#include "util/PluginLocations.h"

namespace {

constexpr bool sameText(const char* a, const char* b) { return *a == *b && (*a == '\0' || sameText(a + 1, b + 1)); }
static_assert(news::kPluginRootCount == PluginLocations::ROOT_COUNT &&
                  sameText(news::kPluginRoots[0], PluginLocations::ROOTS[0]) &&
                  sameText(news::kPluginRoots[1], PluginLocations::ROOTS[1]) &&
                  sameText(news::kPluginRoots[2], PluginLocations::ROOTS[2]),
              "lib/News must look for feeds.json in the firmware's plugin roots, in order");

using news_fetch::State;

// The TLS handshake and the parsers' small walk stacks run on this stack;
// the high-water mark is logged.
constexpr uint32_t kStackBytes = 20 * 1024;
constexpr uint16_t kMinBattery = 20;           // %, as for the weather job and the sleep join
constexpr unsigned long kClockWaitMs = 10000;  // for the sync the join starts, when the clock is unset
constexpr uint32_t kReadTimeoutMs = 10000;     // each connect or read wait
constexpr int kMaxRedirects = 5;
// Refresh at sleep (news-reader D7 step 1): 60 s in all, joining included.
// Work stops 10 s early, so a read waiting at that moment still ends in time.
constexpr unsigned long kSleepLimitMs = 60000;
constexpr unsigned long kSleepWorkMs = kSleepLimitMs - kReadTimeoutMs;

std::atomic<bool> running{false};
std::atomic<bool> cancelFlag{false};
// Set when stop() stopped waiting: the radio may have a new owner by then.
std::atomic<bool> abandoned{false};
std::atomic<uint8_t> endState{static_cast<uint8_t>(State::Idle)};
std::atomic<uint16_t> feedNow{0};
std::atomic<uint16_t> feedCount{0};
// The run started by refreshAtSleep(): it stops at kSleepWorkMs.
std::atomic<bool> sleepRun{false};
unsigned long sleepStart = 0;  // set by sleepRefreshDue()
// Set before the worker starts.
unsigned long jobStart = 0;
bool wasConnected = false;
int64_t zoneOffsetMs = 0;  // the device zone's offset, for the status page
// The book the reader reopens (APP_STATE's last open book): keeping spares
// it. A function's static, copied on the loop task before the worker starts.
std::string& sparedBook() {
  static std::string path;
  return path;
}
// Written by the worker before `running` clears; read on the loop task
// after. A function's static, so builds that never refresh carry none of it.
news::RunResult& result() {
  static news::RunResult last;
  return last;
}

void setState(const State next) { endState.store(static_cast<uint8_t>(next)); }

bool jobCancelled() { return cancelFlag.load() || (sleepRun.load() && millis() - sleepStart >= kSleepWorkMs); }

bool heapAllowsTls() {
  return ESP.getFreeHeap() >= HttpDownloader::MIN_TLS_FREE_HEAP &&
         ESP.getMaxAllocHeap() >= HttpDownloader::MIN_TLS_MAX_ALLOC;
}

// The SD card. Storage serialises access with the other tasks. The
// worker's copy writes nothing once sleep has stopped waiting for it, as
// the card is being prepared for sleep then.
class CardFs final : public news::Fs {
 public:
  explicit CardFs(const bool worker = false) : worker(worker) {}
  news::Result read(const char* path, size_t cap, news::Str& out) override {
    HalFile f;
    if (!Storage.openFileForRead("NEWS", path, f)) return news::Result::Invalid;
    const size_t size = f.fileSize();
    if (size > cap) return news::Result::Invalid;
    out.clear();
    if (!news::tryReserve(out, size)) return news::Result::NoMemory;
    out.resize(size);  // within the reserve: no allocation
    if (size > 0 && f.read(&out[0], size) != static_cast<int>(size)) return news::Result::Invalid;
    return news::Result::Ok;
  }
  bool exists(const char* path) override { return Storage.exists(path); }
  bool mkdir(const char* path) override { return Storage.exists(path) || (writable() && Storage.mkdir(path)); }
  bool remove(const char* path) override { return writable() && Storage.remove(path); }
  bool rmdir(const char* path) override { return writable() && Storage.rmdir(path); }
  bool list(const char* dir, news::Vec<news::Str>& names) override {
    names.clear();
    HalFile d = Storage.open(dir);
    if (!d || !d.isDirectory()) return false;
    char name[256];
    for (HalFile f = d.openNextFile(); f; f = d.openNextFile()) {
      f.getName(name, sizeof(name));
      names.emplace_back(name);
    }
    return true;
  }
  bool create(const char* path) override { return writable() && Storage.openFileForWrite("NEWS", path, file); }
  bool write(const uint8_t* data, size_t size) override {
    return writable() && file.isOpen() && file.write(data, size) == size;
  }
  bool close() override { return file.isOpen() && file.close(); }
  bool replace(const char* from, const char* to) override { return writable() && Storage.replaceFile(from, to); }
  // With its reader cache and clippings, as Files deletes a book.
  bool removeArticle(const char* path) override { return writable() && removeBookFile(path); }

 private:
  bool writable() const { return !worker || !abandoned.load(); }

  HalFile file;
  bool worker;
};

// HTTP(S) through wolfSSL, one request at a time.
class CardNet final : public news::Net {
 public:
  bool connect() override {
    if (!wasConnected && !savedwifi::join(&jobCancelled)) return false;
    // The join starts a clock sync; dates and the lock need the time.
    const unsigned long waitStart = millis();
    while (PIM_SERVICE.nowMs() < news::kEarliestClockMs && millis() - waitStart < kClockWaitMs && !jobCancelled()) {
      delay(200);
    }
    return true;
  }

  news::FetchStatus get(std::string_view url, const news::FeedEntry& feed, size_t cap, uint32_t timeoutMs,
                        news::Str& body, news::Str& contentType, int& status) override {
    body.clear();
    contentType.clear();
    status = 0;
    const std::string feedOrigin = freeink::fetchOrigin(std::string(feed.url.data(), feed.url.size()));
    const unsigned long started = millis();
    const auto outOfTime = [&] { return jobCancelled() || millis() - started >= timeoutMs; };
    std::string current(url);
    // Redirects followed here, so each hop is checked: https to http is
    // refused, and the login goes only to the feed's own origin.
    for (int hop = 0;; hop++) {
      if (outOfTime()) return news::FetchStatus::Cancelled;
      if (!heapAllowsTls()) {
        LOG_INF("NEWS", "Too little heap for TLS (%u free, %u largest)", static_cast<unsigned>(ESP.getFreeHeap()),
                static_cast<unsigned>(ESP.getMaxAllocHeap()));
        return news::FetchStatus::NoMemory;
      }
      WifiPowerSaveGuard psGuard;
      freeink::SecureHttpClient http;
      if (!http.begin(current)) return news::FetchStatus::Failed;
      // Each wait is short, so cancel and the time limit act within seconds
      // even when a server stalls (the whole request is cut by outOfTime).
      http.setTimeout(std::min(timeoutMs, kReadTimeoutMs));
      http.setInsecure();
      http.setUserAgent("CrossPoint-ESP32-" CROSSPOINT_VERSION);
      if (!feed.user.empty() && freeink::fetchOrigin(current) == feedOrigin) {
        http.setBasicAuth(std::string(feed.user.data(), feed.user.size()),
                          std::string(feed.password.data(), feed.password.size()));
      }
      bool tooLarge = false;
      body.clear();
      const int code = http.GET(
          [&](const uint8_t* data, size_t size) {
            const int st = http.getStatus();
            if (st < 200 || st >= 300) return true;  // a redirect or error body: drained
            if (body.size() + size > cap) {
              tooLarge = true;
              return false;
            }
            body.append(reinterpret_cast<const char*>(data), size);  // within the reserve
            return true;
          },
          outOfTime);
      status = code > 0 ? code : 0;
      if (tooLarge) return news::FetchStatus::TooLarge;
      if (code < 0) return outOfTime() ? news::FetchStatus::Cancelled : news::FetchStatus::Failed;
      if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
        std::string next;
        const std::string location = http.getHeader("location");
        if (hop >= kMaxRedirects || location.empty() ||
            !freeink::SecureHttpClient::resolveUrl(current, location, next)) {
          return news::FetchStatus::Failed;
        }
        const bool downgrade =
            strncasecmp(current.c_str(), "https://", 8) == 0 && strncasecmp(next.c_str(), "https://", 8) != 0;
        if (downgrade) return news::FetchStatus::Redirect;
        current = std::move(next);
        continue;
      }
      if (code < 200 || code >= 300 || !http.responseComplete()) return news::FetchStatus::Failed;
      const std::string type = http.getHeader("content-type");
      contentType.assign(type.data(), type.size());
      return news::FetchStatus::Ok;
    }
  }
};

class CardHost final : public news::Host {
 public:
  int64_t nowMs() override { return PIM_SERVICE.nowMs(); }
  uint32_t elapsedMs() override { return millis() - jobStart; }
  bool cancelled() override {
    // Polled between items and feeds: a tick lets the idle task (and its
    // watchdog) run between long parses.
    vTaskDelay(1);
    return jobCancelled();
  }
  void onFeed(size_t index, size_t count) override {
    feedNow.store(static_cast<uint16_t>(index));
    feedCount.store(static_cast<uint16_t>(count));
  }
  int64_t localOffsetMs() override { return zoneOffsetMs; }
  std::string_view sparedPath() override { return sparedBook(); }
};

// Loop task: the device zone's offset from UTC. With the clock unset (it is
// set by the worker's Wi-Fi join) the offset at a fixed date is used, which
// may be an hour off across a daylight-saving change.
int64_t zoneOffsetNow() {
  const int64_t now = PIM_SERVICE.nowMs();
  const int64_t at = now >= news::kEarliestClockMs ? now : news::kEarliestClockMs;
  uint32_t date = 0;
  uint32_t seconds = 0;
  PimService::localTime(at, date, seconds);
  return news::zoneOffsetMs(at, date, seconds);
}

// The token our refresh writes into refresh.lock, made on the loop task
// before the worker starts.
char lockToken[24] = {};

// Loop task: the worker didn't stop in time and may write nothing more
// (CardFs refuses), so its lock is removed here, else the plugin would
// refuse to refresh for 10 minutes.
void abandonWorker() {
  abandoned.store(true);
  news::Fs& fs = news_fetch::loopFs();
  if (news::releaseOwnLock(fs, news::findPluginDir(fs), lockToken)) {
    LOG_INF("NEWS", "Removed the stopped refresh's lock");
  }
}

// app.json's last refresh, for Refresh at sleep. Only the worker writes it
// while a refresh runs (the app refuses the setting then).
void noteRefreshed(news::Fs& fs, const int64_t nowMs) {
  const news::Str dir = news::findPluginDir(fs);
  news::AppState state;
  if (news::loadAppState(fs, dir, state) == news::Load::NoMemory) return;
  state.lastRefreshMs = nowMs;
  if (!news::saveAppState(fs, dir, state)) LOG_ERR("NEWS", "Last refresh time not saved");
}

const char* feedErrorName(const news::FeedError e) {
  switch (e) {
    case news::FeedError::None:
      return "ok";
    case news::FeedError::Fetch:
      return "fetch failed";
    case news::FeedError::TooLarge:
      return "too large";
    case news::FeedError::Redirect:
      return "redirect to http";
    case news::FeedError::NotFeed:
      return "not a feed";
    case news::FeedError::Index:
      return "index unreadable";
    case news::FeedError::OtherFeed:
      return "folder holds another feed";
    case news::FeedError::Write:
      return "write failed";
    case news::FeedError::NoMemory:
      return "out of memory";
    case news::FeedError::TimeLimit:
      return "time limit";
    case news::FeedError::Cancelled:
      return "cancelled";
    case news::FeedError::IndexFull:
      return "index full";
  }
  return "?";
}

void worker(void*) {
  news::RunResult run;
  {
    CardFs fs(true);
    CardNet net;
    CardHost host;
    news::Buffers buffers;  // freed at the end of this block
    news::runRefresh(fs, net, host, lockToken, buffers, run);
    // A refresh that reached the feeds and ended, or at sleep ran to its
    // limit (else a long list would retry at every sleep).
    // At sleep, only a run that finished a feed counts; one that ran out of
    // time on all of them is tried again after the retry hour.
    const bool counts =
        !run.feeds.empty() &&
        (sleepRun.load()
             ? !cancelFlag.load() && (run.error == news::RunError::None || run.error == news::RunError::Cancelled) &&
                   news::sleepRunReachedFeeds(run)
             : run.error == news::RunError::None);
    if (counts) noteRefreshed(fs, host.nowMs());
  }
  // Wi-Fi is turned off only by the last job using it (RadioOwner.h), if a
  // job joined it and nobody gave up waiting for it.
  if (radio_owner::release(radio_owner::kNews, !abandoned.load()) && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
  LOG_INF("NEWS",
          "Refresh done in %lu ms: run error %u, %u new; lowest heap %u, lowest PSRAM %u; stack %u bytes unused",
          millis() - jobStart, static_cast<unsigned>(run.error), static_cast<unsigned>(run.added),
          static_cast<unsigned>(ESP.getMinFreeHeap()), static_cast<unsigned>(ESP.getMinFreePsram()),
          static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
  for (const news::FeedResult& f : run.feeds) {
    LOG_INF("NEWS", "  %s: %u new, %u removed, %s (%d)", f.name.c_str(), static_cast<unsigned>(f.added),
            static_cast<unsigned>(f.removed), feedErrorName(f.error), f.status);
  }
  result() = std::move(run);
  setState(State::Done);
  running.store(false);
  vTaskDelete(nullptr);
}

// Loop task. Starts the worker; Running when it started.
State begin(const bool atSleep) {
  if (running.load() || pim_weather::busy()) return State::Busy;
  wasConnected = WiFi.status() == WL_CONNECTED;
  // Another screen has the radio (the web server, a Wi-Fi screen): leave it.
  // An access point (the web server's hotspot) counts even when joined.
  const wifi_mode_t mode = WiFi.getMode();
  if ((!wasConnected && mode != WIFI_MODE_NULL) || mode == WIFI_MODE_AP || mode == WIFI_MODE_APSTA) {
    LOG_INF("NEWS", "Wi-Fi in use elsewhere; no refresh");
    return State::Busy;
  }
  uint16_t battery = 0;
  if (powerManager.readBatteryPercentage(battery) && battery < kMinBattery) {
    LOG_INF("NEWS", "Battery %u%% is below %u%%; no refresh", battery, kMinBattery);
    return State::LowBattery;
  }
  if (!wasConnected) {
    WIFI_STORE.loadFromFile();
    if (WIFI_STORE.getCredentialCount() == 0) return State::NoWifi;
  }
  // The worker's stack comes out of the internal heap TLS needs.
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP + kStackBytes ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    LOG_INF("NEWS", "Too little internal heap (%u free, %u largest); no refresh",
            static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMaxAllocHeap()));
    return State::NoMemory;
  }
  result() = news::RunResult();
  zoneOffsetMs = zoneOffsetNow();
  sparedBook() = APP_STATE.openEpubPath;
  std::snprintf(lockToken, sizeof(lockToken), "app%08lx%08lx", static_cast<unsigned long>(esp_random()),
                static_cast<unsigned long>(esp_random()));
  cancelFlag.store(false);
  abandoned.store(false);
  sleepRun.store(atSleep);
  feedNow.store(0);
  feedCount.store(0);
  jobStart = millis();
  setState(State::Running);
  running.store(true);
  radio_owner::take(radio_owner::kNews, wasConnected);
  // On the loop task's core, at its priority: the two take turns, and the
  // other core's idle task (and its watchdog) is never starved.
  if (xTaskCreatePinnedToCore(&worker, "NewsFetch", kStackBytes, nullptr, 1, nullptr, ARDUINO_RUNNING_CORE) != pdPASS) {
    radio_owner::release(radio_owner::kNews, false);
    running.store(false);
    setState(State::Idle);
    LOG_ERR("NEWS", "Worker not started");
    return State::NoMemory;
  }
  return State::Running;
}

}  // namespace

namespace news_fetch {

State start() { return begin(false); }

bool sleepRefreshDue() {
  if (running.load()) return false;
  news::Fs& fs = loopFs();
  const news::Str dir = news::findPluginDir(fs);
  news::AppState state;
  if (dir.empty() || news::loadAppState(fs, dir, state) != news::Load::Ok) return false;
  const int64_t now = PIM_SERVICE.nowMs();
  if (!news::sleepRefreshDue(state.sleepHours, state.lastRefreshMs, now, state.lastAttemptMs)) return false;
  if (!news::hasFeedsToRefresh(fs, dir)) return false;  // no Wi-Fi join for nothing
  // A try from here on (joining, or the run) waits an hour if it fails.
  state.lastAttemptMs = now;
  if (!news::saveAppState(fs, dir, state)) LOG_ERR("NEWS", "Sleep refresh attempt time not saved");
  sleepStart = millis();
  return true;
}

bool sleepExpired() { return millis() - sleepStart >= kSleepWorkMs; }

void refreshAtSleep() {
  const State started = sleepExpired() ? State::Busy : begin(true);
  if (started != State::Running) {
    LOG_INF("NEWS", "Sleep refresh not started (state %u)", static_cast<unsigned>(started));
    return;
  }
  while (running.load() && millis() - sleepStart < kSleepLimitMs) delay(20);
  if (running.load()) {
    // Sleep is never held past the limit; the radio goes down under it.
    cancelFlag.store(true);
    abandonWorker();
    LOG_ERR("NEWS", "Sleep refresh still running at %lu ms; sleeping anyway", kSleepLimitMs);
    return;
  }
  const news::RunResult& run = result();
  LOG_INF("NEWS", "Sleep refresh in %lu ms: run error %u, %u new, %u feeds", millis() - sleepStart,
          static_cast<unsigned>(run.error), static_cast<unsigned>(run.added), static_cast<unsigned>(run.feeds.size()));
}

void cancel() { cancelFlag.store(true); }

bool stop(const unsigned long waitMs) {
  if (!running.load()) return true;
  cancelFlag.store(true);
  const unsigned long waitStart = millis();
  while (running.load() && millis() - waitStart < waitMs) delay(20);
  if (!running.load()) return true;
  abandonWorker();
  LOG_ERR("NEWS", "Refresh still running after %lu ms", waitMs);
  return false;
}

State state() { return running.load() ? State::Running : static_cast<State>(endState.load()); }

bool busy() { return running.load(); }

Progress progress() {
  Progress p;
  p.feed = feedNow.load();
  p.feeds = feedCount.load();
  return p;
}

const news::RunResult& lastResult() { return result(); }

void clear() {
  if (running.load()) return;
  result() = news::RunResult();
  setState(State::Idle);
}

news::Fs& loopFs() {
  static CardFs fs;
  return fs;
}

}  // namespace news_fetch

#endif  // CROSSPDA_NEWS
