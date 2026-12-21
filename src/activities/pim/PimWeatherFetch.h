#pragma once

#if CROSSPDA_PIM

#include <PimWeather.h>

#include <cstddef>
#include <cstdint>

// Weather requests (spec pim-home "Device weather fetches only when stale",
// pim-weather "Saved places"; design D14). Forecasts are fetched on the way
// into sleep, on the loop task, after the book sync and over its Wi-Fi
// connection. While the weather places screen is open, Refresh, a newly
// saved place and the place search run as a job on a worker task instead, so
// the screen keeps taking input. Either way the work stops after 20 seconds,
// joining included. Requests carry only rounded positions or the typed place
// name (PimWeather.h).
namespace pim_weather {

constexpr const char* kCacheDir = "/CrossPDA/cache/weather";

// Loop task (sleep, and the places screen's exit). Cancels a running job
// and waits up to `waitMs` for it to end; false if it is still running.
// Cancelling is polled between and during requests, but a Wi-Fi scan, a DNS
// lookup or a TCP connect can hold the job longer. A job still running when
// the wait ends leaves Wi-Fi on: sleep or the next Wi-Fi screen owns it.
bool stopJob(unsigned long waitMs);
// Sleep, loop task: true with the Device or Both source and a saved place
// whose forecast is missing or stale. Starts the 20-second limit.
bool sleepFetchDue();
// True once the 20 seconds are over or the job was cancelled. Any task.
bool jobExpired();
// Sleep, loop task, with Wi-Fi connected: fetches and caches the stale forecasts.
void fetchAtSleep();

// The places screen's job. Loop task.
enum class JobState : uint8_t {
  Idle,
  Busy,     // not started: another job runs
  Running,  // started; ends in one of the states below
  Done,
  NoWifi,    // no saved network, or none joined
  NoMemory,  // too little heap for a TLS request
  Failed,    // the request failed (or the battery is below 20%)
};
// Every saved place, stale or not.
JobState startRefresh();
// One place, as it is saved.
JobState startPlaceFetch(int32_t latitude, int32_t longitude);
// The request carries the typed name (at most kMaxPlaceQuery bytes).
JobState startSearch(const char* name, size_t length);
JobState jobState();
bool busy();
// After a search ends Done: moves the results out.
void takeSearchResults(pim::PVector<pim::ui::PlaceResult>& out);
// Back to Idle, dropping any results. Nothing while a job runs.
void clearJob();

// Clears the Offline status mark once Wi-Fi is up, however it was joined.
// Loop task; cheap enough to call every second.
void clearOfflineIfOnline();

// A place's cached forecast; false if there is none or it is damaged. Reads
// the card: not on the render task. In CROSSPDA_DEV_WEATHER builds (the
// emulator) a /CrossPDA/dev/forecast.json on the card stands in for every
// place's forecast, moved to start today (design D40).
bool readCachedForecast(int32_t latitude, int32_t longitude, pim::ui::Forecast& out);

}  // namespace pim_weather

#endif  // CROSSPDA_PIM
