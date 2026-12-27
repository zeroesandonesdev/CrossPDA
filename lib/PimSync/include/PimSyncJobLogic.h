#pragma once

// The sync job's decisions that need no radio (hub-sync task 7.1): whether a
// job may start, which discovery reply names one of our pairings, and the
// "host:port" form of a hub address. The firmware's SyncJob
// (src/activities/pim/PimSyncJob.cpp) feeds them; host tests cover them.
#include <cstddef>
#include <cstdint>

#include "PimSync.h"
#include "PimSyncSession.h"
#include "PimSyncWire.h"

namespace pim {
namespace sync {

enum class Refusal : uint8_t {
  None,
  NotOpen,     // the store is closed or read-only
  NotPaired,   // a sync with no pairing
  Busy,        // a sync, News refresh or weather job is running
  RadioInUse,  // another screen has Wi-Fi (the web server, a Wi-Fi screen)
  LowBattery,
  NoWifi,    // no saved network and not joined
  NoMemory,  // too little internal heap for the worker's stack and TLS
};

enum class RadioMode : uint8_t { Off, Station, AccessPoint, Both };

struct GuardInputs {
  bool storeWritable = false;
  bool pairing = false;  // a pairing job: no pairing needed
  size_t pairings = 0;
  bool jobRunning = false;
  bool weatherBusy = false;
  bool newsBusy = false;  // a News refresh the caller could not stop
  bool wifiJoined = false;
  RadioMode radio = RadioMode::Off;
  int battery = -1;  // percent, -1 unknown
  size_t savedNetworks = 0;
  uint32_t freeHeap = 0;
  uint32_t largestBlock = 0;
};

constexpr int kMinBattery = 20;                  // %, as the weather job and News
constexpr uint32_t kWorkerStack = 20 * 1024;     // as NewsFetch
constexpr uint32_t kMinTlsFreeHeap = 40000;      // HttpDownloader::MIN_TLS_FREE_HEAP
constexpr uint32_t kMinTlsLargestBlock = 20000;  // HttpDownloader::MIN_TLS_MAX_ALLOC
constexpr uint32_t kTaskOverhead = 512;          // the task control block, with margin
// The worker's stack and TCB come first, then TLS needs its own headroom.
constexpr uint32_t kMinStartFreeHeap = kMinTlsFreeHeap + kWorkerStack + kTaskOverhead;
constexpr uint32_t kMinStartBlock =
    kWorkerStack + kTaskOverhead > kMinTlsLargestBlock ? kWorkerStack + kTaskOverhead : kMinTlsLargestBlock;

// A background sync goes on after its TLS handshake only with this much
// internal heap left for the loop task's screens (design D15).
constexpr uint32_t kMinBackgroundFreeHeap = kMinTlsLargestBlock;
constexpr uint32_t kMinBackgroundBlock = kMinTlsLargestBlock / 2;
bool heapAfterHandshakeOk(uint32_t freeHeap, uint32_t largestBlock);
// The first reason not to start, in the order the screen reports them.
Refusal checkGuards(const GuardInputs& in);

// The pairing whose discovery tag a kind 1 reply carries, or -1.
int matchReply(const DiscoveryReply& reply, const PVector<Pairing>& pairings, const uint8_t nonce[16]);

// "192.168.1.20" or "192.168.1.20:47321": the IPv4 address (at most
// hostSize - 1 bytes) and the port, `defaultPort` when none is given. False
// for a host name, a bad address or port, or text that doesn't fit.
bool splitAddress(const char* text, char* host, size_t hostSize, uint16_t& port, uint16_t defaultPort);

// Wait for computer (protocol "Waiting for the desktop"): what the job does
// once a wait or a Go-started session ends.
enum class AfterWait : uint8_t {
  WaitAgain,   // a new connection now
  RetryLater,  // "Computer not reachable": a new connection after kWaitRetryMs
  End,         // stop waiting and show the result
};
constexpr uint32_t kWaitRetryMs = 30000;  // STR_PIM_SYNC_UNREACHABLE and _RETRYING name this delay
AfterWait afterWait(const WaitResult& result);
AfterWait afterWaitSession(const SyncResult& result);

// Automatic sync (design D14; Settings > Sync > Automatic sync, area 14).
// Numbers are stored: never renumber.
enum class AutoSync : uint8_t {
  Off = 0,
  PluggedIn = 1,            // live while charging
  PluggedInAndBattery = 2,  // live while charging, and every interval on battery
  AlwaysLive = 3,           // live while awake
};
constexpr uint8_t kDefaultIntervalMinutes = 30;
constexpr uint32_t kEditQuietMs = 5000;         // Hello this long after the device's last edit
constexpr uint32_t kOnceRetryMs = 60000;        // battery: an edit sync no sooner after the last try
constexpr uint32_t kLiveRetryMs = 5 * 60000UL;  // a live job that failed starts again after this
// 15, 30 or 60; anything else reads as kDefaultIntervalMinutes.
uint8_t validInterval(uint8_t minutes);

constexpr uint32_t kPauseGraceMs = 45000;  // a soft pause stops a running job after this

// What the loop task knows on each pass. Times are millis() unless named UTC.
struct BackgroundInputs {
  AutoSync mode = AutoSync::Off;
  uint8_t intervalMinutes = kDefaultIntervalMinutes;
  uint32_t nowMs = 0;
  bool usb = false;  // UsbPower's filtered state
  // Stops a running job at once and starts none: a book is open, the Sync
  // screen shows, or the store is closed or read-only. (USB Drive, the web
  // server and the Wi-Fi screens stop the job themselves before they start.)
  bool paused = false;
  // Starts none, and stops a running job once it has lasted kPauseGraceMs
  // (softSinceMs): a News or weather refresh, the lock screen.
  bool softPaused = false;
  uint32_t softSinceMs = 0;
  bool foregroundJob = false;  // a job the Sync screen started
  bool synced = false;         // a pairing has had a session: the first sync stays on the Sync screen
  bool running = false;        // the background job
  bool live = false;           // ... and it is the waiting kind
  bool editsPending = false;   // StoreGate::editsPending()
  uint32_t lastEditMs = 0;
  uint32_t lastTryMs = 0;  // when the last background job started or ended (0: boot)
  bool lastFailed = false;
  // Woken from sleep and not synced since: a sync if the last session
  // (UTC, the newest pairing's lastSession) is an interval old or more, or
  // the clock is not trusted (nowUtcMs 0).
  bool woke = false;
  int64_t nowUtcMs = 0;
  int64_t lastSessionUtcMs = 0;
};

// A background job's end counts as failed for the back-off: a failure other
// than a cancel, a wait the hub refused (WaitCycleResult::End::Refused), or
// a last session that stands and was neither Done nor Cancelled (a refusal,
// a lost connection).
bool backgroundEndFailed(bool failedOtherThanCancel, bool sessionRan, bool waitRefused, bool lastSyncStands,
                         SyncResult::Outcome lastOutcome);

// USB power as automatic sync sees it (design D14, as built in 11.2). A
// change must hold kUsbStableMs before it counts. Where USB is only inferred
// from charging (X4 Pro: no VBUS pin, and charge termination reads as "not
// connected"), a drop to "unplugged" at kUsbLatchPercent or more is latched
// as plugged in until the percentage falls below where it latched or
// charging starts again. The latch is for live sync only: charging() (the
// debounced signal) decides the sleep timer. Not handled: a boot or wake
// while full on the charger reads as unplugged on the X4 Pro (its charge
// status pin reads the same for "full" and "unplugged").
constexpr uint32_t kUsbStableMs = 10000;
constexpr int kUsbLatchPercent = 95;
class UsbPower {
 public:
  // `inferred`: USB comes from the charge state; `percent` -1 if unknown.
  // Returns plugged().
  bool update(bool raw, uint32_t nowMs, bool inferred, int percent);
  bool plugged() const { return stable || latched; }
  bool charging() const { return stable; }

 private:
  bool started = false;
  bool stable = false;
  bool last = false;
  bool latched = false;
  int latchPercent = 0;
  uint32_t since = 0;
};

enum class BackgroundAction : uint8_t {
  None,
  StartLive,   // wait in the background (runWaitCycle)
  StartOnce,   // one sync, then Wi-Fi off
  AskToStart,  // a live job sends Hello itself (SyncHost::startWanted)
  Stop,        // end the background job
};

// Live (a background wait) is wanted now.
bool liveWanted(AutoSync mode, bool usb);
// The sleep timer does not sleep the device: plugged in with a live mode.
bool keepsAwake(AutoSync mode, bool usb);
BackgroundAction decideBackground(const BackgroundInputs& in);

}  // namespace sync
}  // namespace pim
