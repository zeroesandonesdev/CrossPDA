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

}  // namespace sync
}  // namespace pim
