#pragma once

// Lock on wake (spec pim-security, design D16): what the boot decides from
// the LockRtc record in RTC memory, the area 7 settings and the clock.
#include <cstdint>

#include "PimPin.h"
#include "PimSettings.h"

namespace pim::ui {

// Before the store opens: whether this boot may lock, so the store must
// open before the first screen. A silent reboot (the device was awake)
// locks only if the lock screen was up. An invalid record on a deep-sleep
// wake can't come from power loss, since RTC memory kept power, so it
// doesn't lock; on any other boot it does (fails closed).
bool lockMayBeDue(const LockRtc& rtc, bool sleepWake, bool silentReboot);

// With the store open (`storeOpen`; closed: no PIN to check, so no lock):
// whether the lock screen shows now. A set locked flag locks; only a
// readable PIN locks, since an unreadable one could never be entered.
bool lockDueNow(const LockRtc& rtc, const TypingSettings& typing, bool storeOpen, int64_t nowMs);

// The PIN wait saved in `rtc`, carried into this boot: the wrong tries,
// and when the last one was on millis() (`millisNow` now), so that the
// wait left is what was saved less the time asleep (pinWaitAfterSleep()).
// False, and `failures` 0, if the record isn't valid.
struct PinWait {
  uint8_t failures = 0;
  uint32_t lastFailureMs = 0;
};
bool restorePinWait(const LockRtc& rtc, int64_t nowMs, uint32_t millisNow, PinWait& out);

}  // namespace pim::ui
