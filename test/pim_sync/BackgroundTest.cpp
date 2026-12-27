// Background sync (hub-desktop-redesign task 11.2, design D14, D15): when the
// loop task starts, asks for or stops the background job, on a fake clock,
// USB and book state; and the store gate's timed steps.
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

#include "PimStoreGate.h"
#include "PimSyncJobLogic.h"

using namespace pim::sync;

namespace {

BackgroundInputs inputs(AutoSync mode, bool usb, uint32_t nowMs = 1000) {
  BackgroundInputs in;
  in.mode = mode;
  in.usb = usb;
  in.nowMs = nowMs;
  in.synced = true;
  return in;
}

constexpr uint32_t kMinute = 60000;

}  // namespace

TEST(BackgroundSync, OffOrNeverSyncedStartsNothing) {
  EXPECT_EQ(decideBackground(inputs(AutoSync::Off, true)), BackgroundAction::None);
  BackgroundInputs in = inputs(AutoSync::AlwaysLive, true);
  in.synced = false;  // the first sync after pairing stays on the Sync screen
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.running = true;
  EXPECT_EQ(decideBackground(in), BackgroundAction::Stop);
}

// Scenario "Live while plugged in".
TEST(BackgroundSync, LiveWhilePluggedIn) {
  for (AutoSync mode : {AutoSync::PluggedIn, AutoSync::PluggedInAndBattery, AutoSync::AlwaysLive}) {
    BackgroundInputs in = inputs(mode, true);
    EXPECT_EQ(decideBackground(in), BackgroundAction::StartLive);
    in.running = in.live = true;
    EXPECT_EQ(decideBackground(in), BackgroundAction::None);
    EXPECT_TRUE(keepsAwake(mode, true));
  }
  EXPECT_FALSE(keepsAwake(AutoSync::Off, true));
}

// Scenario "Unplugged": the connection closes and nothing more syncs (When plugged in).
TEST(BackgroundSync, UnpluggedStopsLiveAndSyncsNoMore) {
  BackgroundInputs in = inputs(AutoSync::PluggedIn, false, 100 * kMinute);
  in.running = in.live = true;
  EXPECT_EQ(decideBackground(in), BackgroundAction::Stop);
  in.running = in.live = false;
  for (uint32_t t = 0; t < 300; ++t) {
    in.nowMs = t * kMinute;
    in.editsPending = true;
    EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  }
  EXPECT_FALSE(keepsAwake(AutoSync::PluggedIn, false));
  // Always live stays live on battery, but lets the device sleep.
  EXPECT_EQ(decideBackground(inputs(AutoSync::AlwaysLive, false)), BackgroundAction::StartLive);
  EXPECT_FALSE(keepsAwake(AutoSync::AlwaysLive, false));
}

// Scenario "Interval on battery".
TEST(BackgroundSync, IntervalOnBattery) {
  for (uint8_t minutes : {15, 30, 60}) {
    BackgroundInputs in = inputs(AutoSync::PluggedInAndBattery, false, 0);
    in.intervalMinutes = minutes;
    in.lastTryMs = 0;
    in.nowMs = minutes * kMinute - 1;
    EXPECT_EQ(decideBackground(in), BackgroundAction::None);
    in.nowMs = minutes * kMinute;
    EXPECT_EQ(decideBackground(in), BackgroundAction::StartOnce);
    in.running = true;  // a one-off sync runs to its end
    EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  }
  BackgroundInputs bad = inputs(AutoSync::PluggedInAndBattery, false, 30 * kMinute);
  bad.intervalMinutes = 7;  // read as 30
  EXPECT_EQ(decideBackground(bad), BackgroundAction::StartOnce);
  EXPECT_EQ(validInterval(7), kDefaultIntervalMinutes);
}

TEST(BackgroundSync, OnBatteryAWakeAndAnEditSync) {
  BackgroundInputs in = inputs(AutoSync::PluggedInAndBattery, false, 2000);
  in.woke = true;
  EXPECT_EQ(decideBackground(in), BackgroundAction::StartOnce);
  in.woke = false;
  in.editsPending = true;
  in.lastEditMs = 2 * kMinute;
  in.lastTryMs = 0;
  in.nowMs = 2 * kMinute + kEditQuietMs - 1;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);  // still typing
  in.nowMs = 2 * kMinute + kEditQuietMs;
  EXPECT_EQ(decideBackground(in), BackgroundAction::StartOnce);
  in.lastTryMs = in.nowMs - 1000;  // a try just failed: not again at once
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.nowMs = in.lastTryMs + kOnceRetryMs;
  EXPECT_EQ(decideBackground(in), BackgroundAction::StartOnce);
  // When plugged in only: nothing on battery.
  in.mode = AutoSync::PluggedIn;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
}

TEST(BackgroundSync, ALiveJobSendsHelloAFewSecondsAfterTheLastEdit) {
  BackgroundInputs in = inputs(AutoSync::AlwaysLive, false, 10000);
  in.running = in.live = true;
  in.editsPending = true;
  in.lastEditMs = 8000;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.nowMs = 8000 + kEditQuietMs;
  EXPECT_EQ(decideBackground(in), BackgroundAction::AskToStart);
}

// Scenario "Reading pauses the connection"; News, weather and USB too.
TEST(BackgroundSync, APauseStopsTheJobAndItStartsAgainAfter) {
  BackgroundInputs in = inputs(AutoSync::PluggedIn, true);
  in.running = in.live = true;
  in.paused = true;
  EXPECT_EQ(decideBackground(in), BackgroundAction::Stop);
  in.running = in.live = false;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.paused = false;
  EXPECT_EQ(decideBackground(in), BackgroundAction::StartLive);
}

// Scenario "Manual sync still blocks": the Sync screen's job ends the background one.
TEST(BackgroundSync, AForegroundJobStopsTheBackgroundOne) {
  BackgroundInputs in = inputs(AutoSync::AlwaysLive, true);
  in.foregroundJob = true;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.running = true;
  EXPECT_EQ(decideBackground(in), BackgroundAction::Stop);
}

TEST(BackgroundSync, AFailedLiveJobWaitsBeforeStartingAgain) {
  BackgroundInputs in = inputs(AutoSync::PluggedIn, true, 10 * kMinute);
  in.lastFailed = true;
  in.lastTryMs = 10 * kMinute - 1000;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.nowMs = in.lastTryMs + kLiveRetryMs;
  EXPECT_EQ(decideBackground(in), BackgroundAction::StartLive);
}

TEST(BackgroundSync, TheHeapGuardAfterTheHandshake) {
  EXPECT_TRUE(heapAfterHandshakeOk(kMinBackgroundFreeHeap, kMinBackgroundBlock));
  EXPECT_FALSE(heapAfterHandshakeOk(kMinBackgroundFreeHeap - 1, kMinBackgroundBlock));
  EXPECT_FALSE(heapAfterHandshakeOk(kMinBackgroundFreeHeap, kMinBackgroundBlock - 1));
}

// Owner decision 2026-12-27: a News or weather refresh or the lock screen
// stops a running job only after a grace period; a book stops it at once.
TEST(BackgroundSync, ASoftPauseStopsTheJobAfterItsGrace) {
  BackgroundInputs in = inputs(AutoSync::PluggedIn, true, 100000);
  in.running = in.live = true;
  in.softPaused = true;
  in.softSinceMs = 100000;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.nowMs = 100000 + kPauseGraceMs - 1;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.nowMs = 100000 + kPauseGraceMs;
  EXPECT_EQ(decideBackground(in), BackgroundAction::Stop);
  in.running = in.live = false;
  in.nowMs = 100001;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);  // and none starts meanwhile
  in.softPaused = false;
  in.paused = true;  // a book
  in.running = in.live = true;
  EXPECT_EQ(decideBackground(in), BackgroundAction::Stop);
}

TEST(BackgroundSync, AWakeSyncsOnlyWhenTheLastSessionIsAnIntervalOld) {
  BackgroundInputs in = inputs(AutoSync::PluggedInAndBattery, false, 2000);
  in.woke = true;
  in.nowUtcMs = 1000LL * 3600 * 24 * 365 * 50;
  in.lastSessionUtcMs = in.nowUtcMs - 29 * kMinute;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.lastSessionUtcMs = in.nowUtcMs - 30 * kMinute;
  EXPECT_EQ(decideBackground(in), BackgroundAction::StartOnce);
  in.nowUtcMs = 0;  // the clock is not trusted: sync
  in.lastSessionUtcMs = 0;
  EXPECT_EQ(decideBackground(in), BackgroundAction::StartOnce);
}

TEST(BackgroundSync, AfterAFailureOnBatteryEditsWaitForTheInterval) {
  BackgroundInputs in = inputs(AutoSync::PluggedInAndBattery, false, 10 * kMinute);
  in.lastFailed = true;
  in.lastTryMs = 10 * kMinute;
  in.editsPending = true;
  in.lastEditMs = 0;
  in.nowMs = in.lastTryMs + kOnceRetryMs;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.nowMs = in.lastTryMs + 30 * kMinute;
  EXPECT_EQ(decideBackground(in), BackgroundAction::StartOnce);
}

TEST(BackgroundSync, AfterAFailureAWakeWaitsForTheIntervalToo) {
  BackgroundInputs in = inputs(AutoSync::PluggedInAndBattery, false, 10 * kMinute);
  in.lastFailed = true;
  in.lastTryMs = 10 * kMinute;
  in.woke = true;
  in.nowUtcMs = 0;  // an untrusted clock would let any wake sync
  in.nowMs = in.lastTryMs + kMinute;
  EXPECT_EQ(decideBackground(in), BackgroundAction::None);
  in.lastFailed = false;
  EXPECT_EQ(decideBackground(in), BackgroundAction::StartOnce);
}

TEST(BackgroundSync, RefusedOrLostSessionsCountAsFailedForTheBackOff) {
  using O = SyncResult::Outcome;
  EXPECT_TRUE(backgroundEndFailed(true, false, false, true, O::Done));
  EXPECT_FALSE(backgroundEndFailed(false, false, false, true, O::Lost));  // no session ran
  EXPECT_FALSE(backgroundEndFailed(false, true, false, true, O::Done));
  EXPECT_FALSE(backgroundEndFailed(false, true, false, true, O::Cancelled));
  EXPECT_TRUE(backgroundEndFailed(false, true, false, true, O::HubRefused));
  EXPECT_TRUE(backgroundEndFailed(false, true, false, true, O::DeviceRefused));
  EXPECT_TRUE(backgroundEndFailed(false, true, false, true, O::Lost));
  EXPECT_FALSE(backgroundEndFailed(false, true, false, false, O::Lost));      // a later wait went on fine
  EXPECT_TRUE(backgroundEndFailed(false, false, true, true, O::HubRefused));  // a refused wait, no session
}

TEST(UsbPower, AChangeCountsAfterTenStableSeconds) {
  UsbPower usb;
  EXPECT_FALSE(usb.update(false, 0, false, 50));
  EXPECT_FALSE(usb.update(true, 1000, false, 50));
  EXPECT_FALSE(usb.update(false, 5000, false, 50));  // a flicker starts the wait again
  EXPECT_FALSE(usb.update(true, 6000, false, 50));
  EXPECT_FALSE(usb.update(true, 6000 + kUsbStableMs - 1, false, 50));
  EXPECT_TRUE(usb.update(true, 6000 + kUsbStableMs, false, 50));
  EXPECT_TRUE(usb.update(false, 20000, false, 100));
  EXPECT_FALSE(usb.update(false, 20000 + kUsbStableMs, false, 100));  // a real VBUS line: unplugged
}

TEST(UsbPower, ChargeTerminationOnAFullBatteryStaysPluggedIn) {
  UsbPower usb;
  EXPECT_TRUE(usb.update(true, 0, true, 90));
  EXPECT_TRUE(usb.update(false, 1000, true, 100));  // charging stopped at full
  EXPECT_TRUE(usb.update(false, 1000 + 10 * kUsbStableMs, true, kUsbLatchPercent));
  EXPECT_FALSE(usb.update(false, 1000 + 11 * kUsbStableMs, true, kUsbLatchPercent - 1));  // unplugged, draining
}

TEST(UsbPower, TheLatchIsForLiveSyncAndEndsOnAnyDrop) {
  UsbPower usb;
  usb.update(true, 0, true, 99);
  usb.update(false, 1, true, 100);  // charging stopped at full
  EXPECT_TRUE(usb.update(false, 1 + kUsbStableMs, true, 100));
  EXPECT_TRUE(usb.plugged());
  EXPECT_FALSE(usb.charging());  // the sleep timer sees the real signal
  EXPECT_TRUE(usb.update(false, 2 * kUsbStableMs, true, 100));
  EXPECT_FALSE(usb.update(false, 3 * kUsbStableMs, true, 99));   // one point down: off the charger
  EXPECT_FALSE(usb.update(false, 4 * kUsbStableMs, true, 100));  // a noisy read doesn't latch again
  UsbPower pin;                                                  // a real USB pin: never latched
  pin.update(true, 0, false, 100);
  pin.update(false, 1, false, 100);
  EXPECT_FALSE(pin.update(false, 1 + kUsbStableMs, false, 100));
}

// --- The store gate ---

namespace {

class HostLock final : public StoreLock {
 public:
  bool take(uint32_t waitMs) override { return m.try_lock_for(std::chrono::milliseconds(waitMs)); }
  void give() override { m.unlock(); }

 private:
  std::recursive_timed_mutex m;
};

}  // namespace

TEST(StoreGate, AStepWaitsForTheLoopPassThenHoldsTheGate) {
  HostLock lock;
  StoreGate gate(lock);
  std::atomic<bool> loopHolds{true};
  std::thread loop([&] {
    GateHold pass(gate);
    loopHolds.store(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    loopHolds.store(false);
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  ASSERT_TRUE(takeForStep(gate, gate.generation(), [] { return false; }, 10));
  EXPECT_FALSE(loopHolds.load());
  gate.lock().give();
  loop.join();
}

TEST(StoreGate, AStepGivesUpOnStopOrANewGenerationHoldingNothing) {
  HostLock lock;
  StoreGate gate(lock);
  const uint32_t began = gate.generation();
  std::atomic<bool> stop{false};
  std::atomic<bool> done{false};
  bool got = true;
  {
    GateHold pass(gate);  // the loop task holds the gate throughout
    std::thread worker([&] {
      got = takeForStep(gate, began, [&] { return stop.load(); }, 10);
      done.store(true);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(done.load());
    stop.store(true);  // a sleep: the worker never waits for the loop
    worker.join();
  }
  EXPECT_FALSE(got);
  // A restore while no step runs: the next step is refused, the gate stays free.
  gate.endBackgroundSessions();
  EXPECT_FALSE(takeForStep(gate, began, [] { return false; }, 10));
  GateHold after(gate, 0);
  EXPECT_TRUE(after.ok());
}

TEST(StoreGate, TheGateIsRecursiveForTheLoopTask) {
  HostLock lock;
  StoreGate gate(lock);
  GateHold pass(gate);
  GateHold sleepPath(gate, 0);  // enterDeepSleep inside a loop pass
  EXPECT_TRUE(pass.ok());
  EXPECT_TRUE(sleepPath.ok());
}

TEST(StoreGate, EditsArePendingUntilAHelloMarksThemSent) {
  HostLock lock;
  StoreGate gate(lock);
  EXPECT_FALSE(gate.editsPending());
  gate.noteEdit();
  EXPECT_TRUE(gate.editsPending());
  const uint32_t atHello = gate.editCount();
  gate.noteEdit();  // typed during the session: still pending after it
  gate.markEditsSent(atHello);
  EXPECT_TRUE(gate.editsPending());
  gate.markEditsSent(gate.editCount());
  EXPECT_FALSE(gate.editsPending());
  const uint32_t before = gate.changes();
  gate.noteChange();
  EXPECT_NE(gate.changes(), before);
}
