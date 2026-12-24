#pragma once

#if CROSSPDA_PIM

#include <cstdint>

// Waking for alarms and timers (design D15): the ESP32-S3's sleep timer,
// slept in hops. The record in RTC memory says when sleep began and what
// the wake is for; see pim::ui::WakeRtc. main.cpp calls these in order.
namespace pim_wake {

enum class BootWake : uint8_t {
  None,     // not a timer wake (power button, cold boot, restart)
  Hop,      // a silent hop: the next timer is armed; sleep now, drawing nothing
  Due,      // something is due: boot to the organiser and show it
  Recheck,  // open the store, then recheckSleepsAgain()
};

// Early in setup(), after halClock.begin() and before the SD card,
// display or frontlight start.
BootWake atBoot();
// A Recheck wake, with the store open: seeds the alarms from the sleep
// start and plans again. True if nothing is due yet, with the timer armed
// again; then sleep at once. False: boot and show what is due.
bool recheckSleepsAgain();
// Each time the store opens at boot: what fell due while asleep rings late
// (PimService::seedCursors), once; then the record is done with.
void seedFromSleep();
// In enterDeepSleep(), with the store open: the sleep start and the next
// wake. A closed store clears the record: the power button alone wakes.
void noteSleep();
// Just before deep sleep: arms the timer for the saved wake, if any.
void armTimer();

}  // namespace pim_wake

#endif  // CROSSPDA_PIM
