#include "PimWakeLock.h"

#include <algorithm>

namespace pim::ui {

bool lockMayBeDue(const LockRtc& rtc, const bool sleepWake, const bool silentReboot) {
  const bool valid = validLockRtc(rtc);
  if (silentReboot) return valid && rtc.locked != 0;
  if (!valid) return !sleepWake;
  return rtc.locked != 0 || rtc.armed != 0;
}

bool lockDueNow(const LockRtc& rtc, const TypingSettings& typing, const bool storeOpen, const int64_t nowMs) {
  if (!storeOpen || !typing.pin.isSet()) return false;
  const bool valid = validLockRtc(rtc);
  if (valid && rtc.locked != 0) return true;
  return lockDueAtWake(typing.wakeLock, typing.lockMinutes, valid ? rtc.savedAtMs : 0, nowMs);
}

bool restorePinWait(const LockRtc& rtc, const int64_t nowMs, const uint32_t millisNow, PinWait& out) {
  out = PinWait{};
  if (!validLockRtc(rtc)) return false;
  out.failures = rtc.pinFailures;
  const uint32_t wait = pinWaitMs(out.failures);
  const uint32_t left = std::min(wait, pinWaitAfterSleep(rtc.pinWaitLeftMs, rtc.savedAtMs, nowMs));
  out.lastFailureMs = millisNow - (wait - left);  // wraps like millis()
  return true;
}

}  // namespace pim::ui
