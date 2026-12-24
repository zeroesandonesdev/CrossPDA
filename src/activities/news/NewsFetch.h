#pragma once

#if CROSSPDA_NEWS

#include <NewsRefresh.h>

#include <cstddef>
#include <cstdint>

// The News app's refresh (openspec news-reader, task 2.2): a worker task
// that joins a saved Wi-Fi network, fetches every feed in feeds.json and
// saves new articles as EPUBs under /News, as the News plugin does
// (plugins/news/FORMAT.md). It honours the plugin's refresh.lock, stops
// after 8 minutes (3 per feed) or when cancelled, and never runs below 20%
// battery. Feed and page bodies are capped at 512 KB and 1 MB, in PSRAM.
namespace news_fetch {

enum class State : uint8_t {
  Idle,
  Running,
  Done,  // lastResult() says how it went
  // Not started:
  Busy,        // a refresh or a weather job is running, or another screen has the radio
  LowBattery,  // below 20%
  NoWifi,      // no saved network
  NoMemory,    // too little internal heap for the worker and TLS
};

struct Progress {
  uint16_t feed = 0;   // the feed being fetched, from 0
  uint16_t feeds = 0;  // 0 until feeds.json is read
};

// Loop task. Starts a refresh; Running when it started. A refresh that
// reaches the feeds and ends notes its time in app.json.
State start();

// Refresh at sleep (news-reader D7 step 1), on the loop task in
// enterDeepSleep(), after the weather. True when the setting's interval has
// passed (and the clock is set), the last try was over an hour ago and
// feeds.json lists a feed; then notes the try in app.json and starts the
// 60-second limit, joining included.
bool sleepRefreshDue();
// True once the time for joining and fetching is over. Any task.
bool sleepExpired();
// With Wi-Fi joined: runs the refresh on the worker and waits for it, never
// past the limit. Logs one line with the result.
void refreshAtSleep();
// Any task. Asks a running refresh to stop; it ends at the next check
// (between requests and while reading).
void cancel();
// Loop task (sleep). Cancels and waits up to `waitMs`; false if it is
// still running (it then leaves Wi-Fi on for whoever owns it next).
bool stop(unsigned long waitMs);
State state();
bool busy();
Progress progress();
// After Done, on the loop task: the run's outcome and each feed's result.
const news::RunResult& lastResult();
// Back to Idle (drops the last result). Nothing while running.
void clear();
// Loop task: the SD card for the app's own reads and writes (the worker
// has its own).
news::Fs& loopFs();

}  // namespace news_fetch

#endif  // CROSSPDA_NEWS
