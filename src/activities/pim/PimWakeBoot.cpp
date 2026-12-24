#include "PimWakeBoot.h"

#if CROSSPDA_PIM

#include <HalClock.h>
#include <Logging.h>
#include <PimWake.h>
#include <esp_sleep.h>
#include <esp_system.h>

#include <ctime>

#include "PimService.h"

// The ESP calls stay here rather than in HalGPIO (a WakeupReason::Timer) or
// HalPowerManager, so CrossPoint's shared code is unchanged (design D15).
namespace {
// RTC_DATA_ATTR: kept through deep sleep only, zeroed at power-on and after
// a crash or restart, so only a deep-sleep wake finds a record.
RTC_DATA_ATTR pim::ui::WakeRtc wakeRtc;

// The BM8563's UTC time in ms, read now; 0 without it.
int64_t rtcMs() {
  time_t seconds = 0;
  return halClock.utcNow(seconds) && seconds > 0 ? static_cast<int64_t>(seconds) * 1000 : 0;
}

// The hop clock: the BM8563 moved by the offset to the trusted clock saved
// at sleep (SNTP can move the trusted clock without writing the BM8563).
int64_t hopNowMs() {
  const int64_t rtc = rtcMs();
  return rtc > 0 ? rtc + wakeRtc.rtcOffset : 0;
}

// Saves the record for a sleep from now: the trusted clock, the RTC offset
// (no RTC: no timer), the seed and the next wake.
void saveRecord(const int64_t sleepStart) {
  const int64_t now = PIM_SERVICE.nowMs();
  const pim::ui::WakeTarget target = PIM_SERVICE.nextWake();
  const int64_t rtc = rtcMs();
  pim::ui::setWakeRtc(wakeRtc, sleepStart, PIM_SERVICE.sleepSeedMs(sleepStart), target, rtc > 0 ? now - rtc : 0,
                      rtc > 0);
  if (rtc <= 0) LOG_ERR("PIM", "RTC not read: no timer wake");
}

void armMs(const int64_t ms) {
  esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(ms) * 1000ULL);
  LOG_INF("PIM", "Timer wake in %lld s", static_cast<long long>(ms / 1000));
}
}  // namespace

namespace pim_wake {

BootWake atBoot() {
  if (esp_reset_reason() != ESP_RST_DEEPSLEEP || esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER) {
    return BootWake::None;  // the record stays, so missed alarms ring late
  }
  int64_t sleepMs = -1;
  switch (pim::ui::timerWakeStep(wakeRtc, hopNowMs(), sleepMs)) {
    case pim::ui::TimerWake::Sleep:
      armMs(sleepMs);
      LOG_INF("PIM", "Silent hop %u", static_cast<unsigned>(wakeRtc.hops));
      return BootWake::Hop;
    case pim::ui::TimerWake::Recheck:
      return BootWake::Recheck;
    case pim::ui::TimerWake::Boot:
      break;
  }
  LOG_INF("PIM", "Timer wake: due after %u hops", static_cast<unsigned>(wakeRtc.hops));
  return BootWake::Due;
}

bool recheckSleepsAgain() {
  if (!PIM_SERVICE.isOpen() || !pim::ui::validWakeRtc(wakeRtc)) return false;
  const int64_t sleepStart = wakeRtc.sleepStart;
  PIM_SERVICE.seedCursors(wakeRtc.seedFrom);  // anything missed is due now
  saveRecord(sleepStart);
  const int64_t ms = pim::ui::timerSleepMs(wakeRtc, PIM_SERVICE.nowMs());
  // Nothing to plan (no clock or RTC), or due within the minimum: boot and show it.
  if (ms <= pim::ui::kMinTimerSleepMs) {
    pim::ui::clearWakeRtc(wakeRtc);
    return false;
  }
  armMs(ms);
  return true;
}

void seedFromSleep() {
  if (!pim::ui::validWakeRtc(wakeRtc)) return;
  if (PIM_SERVICE.isOpen()) PIM_SERVICE.seedCursors(wakeRtc.seedFrom);
  pim::ui::clearWakeRtc(wakeRtc);
}

void noteSleep() {
  if (!PIM_SERVICE.isOpen()) {
    pim::ui::clearWakeRtc(wakeRtc);
    return;
  }
  saveRecord(PIM_SERVICE.nowMs());
}

void armTimer() {
  const int64_t ms = pim::ui::timerSleepMs(wakeRtc, PIM_SERVICE.nowMs());
  if (ms > 0) armMs(ms);
}

}  // namespace pim_wake

#endif  // CROSSPDA_PIM
