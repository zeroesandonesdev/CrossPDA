#pragma once

// When the organiser must next notify or wake (design D15): event alarms,
// the alarm clock, the timer and a snooze. The same search serves the
// notices shown while awake and the wake armed before deep sleep, so the
// two agree. Event zones are IANA names (record field 773), mapped to the
// time zone table in src/util/Timezones.cpp (design D19).
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

#include "PimClock.h"
#include "PimIanaZones.h"
#include "PimTimeZone.h"

namespace pim::ui {

// The longest warning: an alarm set further ahead rings this many days
// before its event, so a search need only look this far past its end.
constexpr uint32_t kAlarmLeadDays = 28;

// One event alarm. They are found in order of (at, item, date,
// minutesBefore); the caller keeps the last one shown as a cursor.
struct EventAlarm {
  int64_t at = 0;  // UTC ms; 0: none
  RecordId item{};  // a single event, a series, or a changed occurrence
  uint32_t date = 0;  // the occurrence's start date, in its own zone
  uint32_t minutesBefore = 0;  // at most kAlarmLeadDays of minutes
  int64_t startMs = 0;  // the occurrence's start, UTC ms: shown in device time
  bool allDay = false;

  bool operator<(const EventAlarm& other) const;
};
// A cursor before nothing at `atMs`: alarms due at or before it are passed.
EventAlarm eventCursorAt(int64_t atMs);

// The first event alarm after `after` and at or before `toMs`. A timed
// event starts in its own zone (floating: `device`); an all-day event's
// alarms count from 00:00 on its date in `device`. Reads the items of
// events with alarms that start between `after` and `toMs` plus
// kAlarmLeadDays, each once.
EventAlarm nextEventAlarm(PimStore& store, const LocalTime& device, ZoneRuleLookup rules, const EventAlarm& after,
                          int64_t toMs);

// Alarms missed while asleep ring late, but at most kCatchUpEvents of those
// due before `until` (when the device woke); then the rest are passed.
constexpr uint8_t kCatchUpEvents = 5;
struct EventCatchUp {
  int64_t until = 0;  // 0: no catching up
  uint8_t shown = 0;  // the caller counts each late one shown
};
// nextEventAlarm(), moving `cursor` to `until` once the late ones are used up.
EventAlarm nextEventAlarm(PimStore& store, const LocalTime& device, ZoneRuleLookup rules, EventAlarm& cursor,
                          const EventCatchUp& catchUp, int64_t toMs);

// What to arm before deep sleep (design D15). `at` is when something is due;
// `notify` is false for a recheck: nothing is due before `at`, but more may
// be found then.
struct WakeTarget {
  int64_t at = 0;  // UTC ms; 0: nothing to wake for
  bool notify = false;
};
// The earliest of the running timer's end (`timerShown`: an end already
// shown), the next alarm or snooze after `clockCursor`, and the next event
// alarm after `eventCursor`, within `horizonMs` of `nowMs`; else a recheck
// at the horizon.
constexpr int64_t kWakeHorizonMs = 7LL * 24 * 3600 * 1000;
WakeTarget nextWake(PimStore* store, const ClockSettings& clock, const ClockState& state, int64_t timerShown,
                    const LocalTime& device, ZoneRuleLookup rules, const DueCursor& clockCursor,
                    const EventAlarm& eventCursor, int64_t nowMs);

// The ESP32's sleep timer drifts by a few percent, so a long wait is slept
// in hops (design D15): 90% of what is left, until under a minute is left,
// then the rest. Each wake re-reads the real-time clock.
constexpr int64_t kHopFinalMs = 60 * 1000;
// What is left at or under this counts as due now.
constexpr int64_t kDueSlackMs = 1000;
// ms to sleep now, 0 if `dueMs` is due (or past). `dueMs` 0: no wake (-1).
int64_t nextHop(int64_t dueMs, int64_t nowMs);
struct SleepPlan {
  int64_t sleepMs = -1;  // -1: no timer wake; 0: due now, don't sleep
  bool silent = true;    // the wake that ends this sleep shows nothing: re-plan and sleep again
};
SleepPlan planSleep(const WakeTarget& target, int64_t nowMs);

}  // namespace pim::ui
