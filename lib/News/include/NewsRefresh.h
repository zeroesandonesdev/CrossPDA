#pragma once

// A refresh as plugin.js runs it (refreshAll, refreshFeed), for the built-in
// app: the network, the card and the clock come in through interfaces, so
// the PC tests run whole refreshes on memory and fixtures.
#include <cstdint>
#include <string_view>

#include "NewsStore.h"

namespace news {

constexpr uint32_t kRunLimitMs = 8 * 60 * 1000;  // FORMAT.md "Refresh lock"
constexpr uint32_t kFeedLimitMs = 3 * 60 * 1000;
constexpr uint32_t kRequestLimitMs = 45000;  // each request, cut to the time left
constexpr uint32_t kMinRequestMs = 500;
// Index writes while a feed's articles are saved (FORMAT.md "Index").
constexpr uint16_t kIndexEvery = 5;
// A clock before 2025 is unset: dates and the lock's age need a real one.
constexpr int64_t kEarliestClockMs = 1735689600000LL;

enum class FetchStatus : uint8_t {
  Ok,
  Failed,     // no answer, or not 2xx (`status` says which)
  TooLarge,   // past the cap
  Redirect,   // https redirected to http: refused
  NoMemory,   // too little internal heap for TLS
  Cancelled,  // cancelled or out of time
};

// The network. Called on one task, one request at a time.
class Net {
 public:
  virtual ~Net() = default;
  // Brings Wi-Fi up; false when no saved network could be joined.
  virtual bool connect() = 0;
  // GETs `url` into `body` (emptied first; at most `cap` bytes), sending
  // `feed`'s login only to the feed's own origin. `contentType` gets the
  // response's Content-Type, `status` its HTTP status (0: none).
  virtual FetchStatus get(std::string_view url, const FeedEntry& feed, size_t cap, uint32_t timeoutMs, Str& body,
                          Str& contentType, int& status) = 0;
};

// Time, cancelling and progress.
class Host {
 public:
  virtual ~Host() = default;
  // Wall clock in ms since 1970 (before kEarliestClockMs: unset).
  virtual int64_t nowMs() = 0;
  // Monotonic ms since the refresh started.
  virtual uint32_t elapsedMs() = 0;
  virtual bool cancelled() = 0;
  // Before each feed.
  virtual void onFeed(size_t /*index*/, size_t /*count*/) {}
  // The device's zone offset from UTC, for the status page's time.
  virtual int64_t localOffsetMs() { return 0; }
  // An article keeping must not delete this run (the book the reader
  // reopens on wake), as a full path; empty for none.
  virtual std::string_view sparedPath() { return {}; }
};

enum class FeedError : uint8_t {
  None,
  Fetch,      // no answer, or an HTTP error (FeedResult::status)
  TooLarge,   // the feed is past 512 KB
  Redirect,   // redirected from https to http
  NotFeed,    // not RSS, RDF or Atom
  Index,      // its index can't be read or is newer: left alone
  OtherFeed,  // its folder's index names another feed
  Write,      // the card refused a file
  NoMemory,
  TimeLimit,  // not reached, or not finished, in time
  Cancelled,
  IndexFull,  // kMaxIndexEntries reached: newer items wait (keep fewer articles)
};

struct FeedResult {
  Str name;
  uint16_t added = 0;
  uint16_t removed = 0;
  FeedError error = FeedError::None;
  int status = 0;  // the HTTP status, for Fetch
  // The newest titles on the card after the feed, for the status page; set
  // when plugin.js would set them (the index was read and saved).
  bool hasLatest = false;
  Vec<Str> latest;
};

enum class RunError : uint8_t {
  None,
  FeedsUnreadable,  // feeds.json isn't JSON
  FeedsNewer,       // feeds.json has a newer format
  NoFeeds,
  NoWifi,
  ClockUnset,
  Locked,  // another refresh holds refresh.lock
  NoMemory,
  Cancelled,
};

struct RunResult {
  RunError error = RunError::None;
  uint32_t added = 0;
  Vec<FeedResult> feeds;  // in feeds.json order
};

// Buffers kept across feeds: the feed (512 KB) and page (1 MB) bodies are
// reserved once, in PSRAM.
struct Buffers {
  Str feed;
  Str page;
  Str contentType;
};

// One feed's refresh from its fetched bytes: parse, save new articles
// (pages fetched through `net` for fullText), keep and prune, writing the
// index every few articles and once more however it ends. Stops at
// `deadlineMs` (Host::elapsedMs) or on cancel.
FeedResult processFeed(const FeedEntry& feed, uint16_t keep, std::string_view body, std::string_view contentType,
                       Fs& fs, Net& net, Host& host, Buffers& buffers, uint32_t deadlineMs);

// Refresh at sleep (news-reader D7 step 1): true when `hours` isn't Off, the
// clock is set, `hours` have passed since `lastMs` (0: never) and an hour
// since `lastAttemptMs` (a try that failed: no network, locked, memory), so
// a failure isn't retried at every sleep. Times dated in the future (the
// clock was wrong then) don't hold it back.
bool sleepRefreshDue(uint8_t hours, int64_t lastMs, int64_t nowMs, int64_t lastAttemptMs = 0);
// Worth joining Wi-Fi at sleep for: feeds.json loads, is a format this
// version knows, and lists a feed.
bool hasFeedsToRefresh(Fs& fs, const Str& pluginDir);
// A refresh at sleep counts as done (its time saved) when at least one feed
// ended other than Cancelled or TimeLimit, so a run that reached nothing in
// its minute is tried again at the next sleep after the retry hour.
bool sleepRunReachedFeeds(const RunResult& run);

// The whole refresh: feeds.json, Wi-Fi, the lock (`token` identifies this
// refresh in it), every feed in order.
void runRefresh(Fs& fs, Net& net, Host& host, std::string_view token, Buffers& buffers, RunResult& out);

}  // namespace news
