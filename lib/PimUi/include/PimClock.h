#pragma once

// The Clock app's logic (spec pim-clock): the stopwatch and timer, counted
// from stored UTC times so they keep going while the device sleeps; when
// alarms are due; the world clock's texts. Places, alarms and recent
// durations are ClockSettings (area 6); what is running is ClockState
// (area 11, kept on this device). Every change here is saved by the caller.
#include <cstddef>
#include <cstdint>

#include "PimDateFormat.h"
#include "PimSettings.h"
#include "PimTimeline.h"

namespace pim::ui {

// A timer notice's +5 min, and an alarm's snooze.
constexpr uint32_t kTimerExtraSeconds = 5 * 60;
constexpr uint32_t kSnoozeSeconds = 5 * 60;

// The stopwatch. `nowMs` is UTC ms since 1970; 0 (clock not set) changes nothing.
bool stopwatchRunning(const ClockState& state);
int64_t stopwatchElapsed(const ClockState& state, int64_t nowMs);  // ms, never negative
void startStopwatch(ClockState& state, int64_t nowMs);
void stopStopwatch(ClockState& state, int64_t nowMs);
// Records the elapsed time; false if not running or kMaxLaps are taken.
bool lapStopwatch(ClockState& state, int64_t nowMs);
void resetStopwatch(ClockState& state);

// The countdown timer.
enum class TimerState : uint8_t { Idle, Running, Paused };
TimerState timerState(const ClockState& state);
// ms left: 0 once a running timer has ended, when idle, and while the clock
// is not set.
int64_t timerRemaining(const ClockState& state, int64_t nowMs);
bool timerEnded(const ClockState& state, int64_t nowMs);  // running and at or past its end
// Starts `seconds` (1 to kMaxTimerSeconds) from now; false if it can't.
bool startTimer(ClockState& state, uint32_t seconds, int64_t nowMs);
// Puts `seconds` first in the recent durations, once.
void addRecentTimer(ClockSettings& settings, uint32_t seconds);
void pauseTimer(ClockState& state, int64_t nowMs);
void resumeTimer(ClockState& state, int64_t nowMs);
void cancelTimer(ClockState& state);
// +N on a timer that has ended: it runs again for `seconds` from now.
void extendTimer(ClockState& state, uint32_t seconds, int64_t nowMs);

// Alarms. The first time after `afterMs` that `alarm` is due in `zone`, or 0
// if it is off. A time skipped by a daylight-saving change moves on by the
// gap; a time that happens twice is due the first time.
int64_t nextAlarmTime(const Alarm& alarm, const LocalTime& zone, int64_t afterMs);

// Due alarms are found in order of (time, order): order 0 is the snooze,
// 1 + i is alarm i. The caller keeps a cursor at the last one shown, so two
// alarms due at the same time are both found.
struct DueCursor {
  int64_t at = 0;
  int order = 0;
};
struct DueAlarm {
  int64_t at = 0;
  int order = -1;  // -1: nothing due
};
// The first alarm or snooze after `after` and at or before `toMs`. An alarm
// with several times after `after` and at or before `latestBy` counts only
// at the last of them: a daily alarm missed for a week rings once.
DueAlarm nextDueAlarm(const ClockSettings& settings, const ClockState& state, const LocalTime& zone,
                      const DueCursor& after, int64_t toMs, int64_t latestBy = 0);
// After alarm `index` has rung: a one-time alarm is turned off.
void alarmRang(ClockSettings& settings, size_t index);
// Rings `alarm`'s time and label again at `untilMs`.
void snoozeAlarm(ClockState& state, const Alarm& alarm, int64_t untilMs);
void clearSnooze(ClockState& state);
// Keep the alarms sorted by time; false if they can't.
bool addAlarm(ClockSettings& settings, const Alarm& alarm);
bool replaceAlarm(ClockSettings& settings, size_t index, const Alarm& alarm);
bool removeAlarm(ClockSettings& settings, size_t index);
// Whether the status strip's alarm mark shows: an alarm on, a timer set, or
// a snooze waiting (spec pim-appearance "Timer running").
bool clockMarkShown(const ClockSettings& settings, const ClockState& state);
// "Mon-Fri", "Sat, Sun", "Mon, Wed-Fri"; `everyDay` and `once` for those.
void formatAlarmDays(uint8_t days, const DateNames& names, const char* everyDay, const char* once, char* out,
                     size_t size);

// The world clock's places (table indexes). False if nothing changed.
bool addWorldPlace(ClockSettings& settings, uint8_t place);
bool removeWorldPlace(ClockSettings& settings, size_t index);
bool moveWorldPlace(ClockSettings& settings, size_t index, int direction);  // -1 up, +1 down
// A place's difference from local time: "-5 h", "+5:30 h", "0 h".
void formatZoneDifference(int32_t seconds, char* out, size_t size);

// "0:00", "12:30", "1:02:03"; with tenths "12:30.4". Digits and ':' '.'
// only, for the large digits font.
void formatDuration(int64_t ms, bool tenths, char* out, size_t size);

}  // namespace pim::ui
