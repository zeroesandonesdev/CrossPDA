#pragma once

#include "PimSyncSession.h"

// The waiting cycle (protocol "Waiting for the desktop"; hub-desktop-redesign
// design D13, D14): connect, wait for Go (or the device's own start), run the
// session, then connect again. Wait for computer on the Sync screen, live
// background sync and the end-to-end test device all run this one loop.
namespace pim::sync {

enum class RetryReason : uint8_t {
  Unreachable,  // no hub, or the connection was lost
  NoWifi,       // Wi-Fi could not be joined
  StoreBusy,    // the store could not be had after Go
};

enum class ConnectResult : uint8_t {
  Connected,    // transport() is ready
  Unreachable,  // tried again after a pause
  NoWifi,       // the same
  Left,         // the user left or the device sleeps
  Failed,       // the host keeps why; the cycle ends
};

enum class HoldResult : uint8_t { Granted, Busy, Left };

// What the cycle needs from the job. Each Connected reach() is followed by
// one disconnect() before the next reach().
class WaitCycleHost {
 public:
  virtual ~WaitCycleHost() = default;
  virtual SyncHost& syncHost() = 0;
  // Joins Wi-Fi if needed, finds the hub and makes a secure connection.
  virtual ConnectResult reach() = 0;  // not connect(): the emulator #defines it
  virtual SyncTransport& transport() = 0;
  virtual void disconnect() = 0;
  // Waits out the delay before the next connect; false to end the cycle.
  virtual bool pauseBeforeRetry(RetryReason why) = 0;
  // True to end the cycle before the next connect.
  virtual bool leaving() = 0;
  // Around runDeviceWait (the waiting stage, modem sleep).
  virtual void waitBegins() {}
  virtual void waitEnds(const WaitResult& result) { (void)result; }
  // After Go or the device's own start: the store for the session.
  virtual HoldResult acquire() { return HoldResult::Granted; }
  // Runs the session on transport() (runDeviceSession with fromWaiting).
  virtual SyncResult session() = 0;
  // After each session, before disconnect(): gives the store back.
  virtual void sessionEnded(const SyncResult& result) { (void)result; }
};

struct WaitCycleResult {
  enum class End : uint8_t {
    Left,     // leaving(), a pause or a connect said to stop
    Failed,   // reach() failed; the host knows why
    OldHub,   // Abort 8 answered the first Wait
    Refused,  // an Abort ended a wait; `sync` holds it
    Session,  // a session ended in a way that is not retried
  };
  End end = End::Left;
  WaitResult::Outcome waitEnd = WaitResult::Outcome::Left;
  SyncResult sync;  // the last session's, or a refused wait's
  uint16_t syncs = 0;
  bool sessionRan = false;
  // `sync` is still the result to show: false once a later wait began
  // after a session that did not finish.
  bool lastSyncStands = true;
};

WaitCycleResult runWaitCycle(WaitCycleHost& host);

}  // namespace pim::sync
