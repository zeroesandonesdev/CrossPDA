#include "PimClock.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>

namespace pim::ui {

namespace {

constexpr int64_t kMaxLapMs = 0xFFFFFFFF;

void sortAlarms(ClockSettings& settings) {
  std::stable_sort(settings.alarms.begin(), settings.alarms.end(),
                   [](const Alarm& a, const Alarm& b) { return a.minute < b.minute; });
}

// The first time after the cursor for item `order` due at `next(after)`:
// an item after the cursor's own may be due at the cursor's time itself.
template <typename Next>
int64_t afterCursor(const DueCursor& cursor, const int order, Next next) {
  return next(order > cursor.order ? cursor.at - 1 : cursor.at);
}

}  // namespace

bool stopwatchRunning(const ClockState& state) { return state.stopwatchStart != 0; }

int64_t stopwatchElapsed(const ClockState& state, const int64_t nowMs) {
  int64_t elapsed = state.stopwatchBanked;
  if (state.stopwatchStart != 0 && nowMs > state.stopwatchStart) elapsed += nowMs - state.stopwatchStart;
  return std::max<int64_t>(elapsed, 0);
}

void startStopwatch(ClockState& state, const int64_t nowMs) {
  if (nowMs <= 0 || state.stopwatchStart != 0) return;
  state.stopwatchStart = nowMs;
}

void stopStopwatch(ClockState& state, const int64_t nowMs) {
  if (nowMs <= 0 || state.stopwatchStart == 0) return;
  state.stopwatchBanked = stopwatchElapsed(state, nowMs);
  state.stopwatchStart = 0;
}

bool lapStopwatch(ClockState& state, const int64_t nowMs) {
  if (nowMs <= 0 || state.stopwatchStart == 0 || state.laps.size() >= kMaxLaps) return false;
  state.laps.push_back(static_cast<uint32_t>(std::min(stopwatchElapsed(state, nowMs), kMaxLapMs)));
  return true;
}

void resetStopwatch(ClockState& state) {
  state.stopwatchStart = 0;
  state.stopwatchBanked = 0;
  state.laps.clear();
}

TimerState timerState(const ClockState& state) {
  if (state.timerEnd != 0) return TimerState::Running;
  return state.timerLeft != 0 ? TimerState::Paused : TimerState::Idle;
}

int64_t timerRemaining(const ClockState& state, const int64_t nowMs) {
  switch (timerState(state)) {
    case TimerState::Running:
      return nowMs > 0 ? std::max<int64_t>(state.timerEnd - nowMs, 0) : 0;
    case TimerState::Paused:
      return state.timerLeft;
    case TimerState::Idle:
      break;
  }
  return 0;
}

bool timerEnded(const ClockState& state, const int64_t nowMs) {
  return state.timerEnd != 0 && nowMs > 0 && nowMs >= state.timerEnd;
}

bool startTimer(ClockState& state, const uint32_t seconds, const int64_t nowMs) {
  if (nowMs <= 0 || seconds == 0 || seconds > kMaxTimerSeconds) return false;
  state.timerEnd = nowMs + static_cast<int64_t>(seconds) * 1000;
  state.timerLeft = 0;
  state.timerSeconds = seconds;
  return true;
}

void addRecentTimer(ClockSettings& settings, const uint32_t seconds) {
  if (seconds == 0 || seconds > kMaxTimerSeconds) return;
  auto& recent = settings.recentTimers;
  recent.erase(std::remove(recent.begin(), recent.end(), seconds), recent.end());
  recent.insert(recent.begin(), seconds);
  if (recent.size() > kMaxRecentTimers) recent.resize(kMaxRecentTimers);
}

void pauseTimer(ClockState& state, const int64_t nowMs) {
  if (nowMs <= 0 || state.timerEnd == 0 || nowMs >= state.timerEnd) return;
  state.timerLeft = static_cast<uint32_t>(std::min<int64_t>(state.timerEnd - nowMs, kMaxTimerSeconds * 1000LL));
  state.timerEnd = 0;
}

void resumeTimer(ClockState& state, const int64_t nowMs) {
  if (nowMs <= 0 || state.timerEnd != 0 || state.timerLeft == 0) return;
  state.timerEnd = nowMs + state.timerLeft;
  state.timerLeft = 0;
}

void cancelTimer(ClockState& state) {
  state.timerEnd = 0;
  state.timerLeft = 0;
}

void extendTimer(ClockState& state, const uint32_t seconds, const int64_t nowMs) {
  if (nowMs <= 0 || seconds == 0 || seconds > kMaxTimerSeconds) return;
  state.timerEnd = nowMs + static_cast<int64_t>(seconds) * 1000;
  state.timerLeft = 0;
  state.timerSeconds = seconds;
}

int64_t nextAlarmTime(const Alarm& alarm, const LocalTime& zone, const int64_t afterMs) {
  if (!alarm.on) return 0;
  uint32_t date = 0;
  uint16_t minute = 0;
  zone.split(afterMs, date, minute);
  // Yesterday too: a time pushed past midnight by a gap; then a week ahead.
  for (int day = -1; day <= 7; ++day) {
    const uint32_t on = addDays(date, day);
    if (alarm.days != 0 && (alarm.days & (1u << weekdayOf(on))) == 0) continue;
    const int64_t at = zone.join(on, alarm.minute);
    if (at > afterMs) return at;
  }
  return 0;
}

DueAlarm nextDueAlarm(const ClockSettings& settings, const ClockState& state, const LocalTime& zone,
                      const DueCursor& after, const int64_t toMs, const int64_t latestBy) {
  DueAlarm best;
  const auto consider = [&](const int64_t at, const int order) {
    if (at == 0 || at > toMs) return;
    if (best.order < 0 || at < best.at || (at == best.at && order < best.order)) {
      best.at = at;
      best.order = order;
    }
  };
  if (state.snoozeUntil != 0) {
    consider(
        afterCursor(after, 0, [&](const int64_t from) { return state.snoozeUntil > from ? state.snoozeUntil : 0; }), 0);
  }
  for (size_t i = 0; i < settings.alarms.size(); ++i) {
    const int order = static_cast<int>(i) + 1;
    int64_t at =
        afterCursor(after, order, [&](const int64_t from) { return nextAlarmTime(settings.alarms[i], zone, from); });
    // Missed times: the last one only. A daily alarm takes 366 steps a year.
    for (int step = 0; at != 0 && at <= latestBy && step < 400; ++step) {
      const int64_t later = nextAlarmTime(settings.alarms[i], zone, at);
      if (later == 0 || later > latestBy) break;
      at = later;
    }
    consider(at, order);
  }
  return best;
}

void alarmRang(ClockSettings& settings, const size_t index) {
  if (index < settings.alarms.size() && settings.alarms[index].days == 0) settings.alarms[index].on = false;
}

void snoozeAlarm(ClockState& state, const Alarm& alarm, const int64_t untilMs) {
  if (untilMs <= 0) return;
  state.snoozeUntil = untilMs;
  state.snoozeMinute = alarm.minute;
  state.snoozeLabel = alarm.label;
}

void clearSnooze(ClockState& state) {
  state.snoozeUntil = 0;
  state.snoozeMinute = 0;
  state.snoozeLabel.clear();
}

bool addAlarm(ClockSettings& settings, const Alarm& alarm) {
  if (settings.alarms.size() >= kMaxAlarms || alarm.minute >= 24 * 60) return false;
  settings.alarms.push_back(alarm);
  sortAlarms(settings);
  return true;
}

bool replaceAlarm(ClockSettings& settings, const size_t index, const Alarm& alarm) {
  if (index >= settings.alarms.size() || alarm.minute >= 24 * 60) return false;
  settings.alarms[index] = alarm;
  sortAlarms(settings);
  return true;
}

bool removeAlarm(ClockSettings& settings, const size_t index) {
  if (index >= settings.alarms.size()) return false;
  settings.alarms.erase(settings.alarms.begin() + static_cast<std::ptrdiff_t>(index));
  return true;
}

bool clockMarkShown(const ClockSettings& settings, const ClockState& state) {
  if (timerState(state) != TimerState::Idle || state.snoozeUntil != 0) return true;
  return std::any_of(settings.alarms.begin(), settings.alarms.end(), [](const Alarm& a) { return a.on; });
}

void formatAlarmDays(const uint8_t days, const DateNames& names, const char* everyDay, const char* once, char* out,
                     const size_t size) {
  if (size == 0) return;
  out[0] = '\0';
  if ((days & kEveryDay) == 0) {
    std::snprintf(out, size, "%s", once);
    return;
  }
  if ((days & kEveryDay) == kEveryDay) {
    std::snprintf(out, size, "%s", everyDay);
    return;
  }
  size_t used = 0;
  for (int day = 0; day < 7 && used < size;) {
    if ((days & (1u << day)) == 0) {
      ++day;
      continue;
    }
    int last = day;
    while (last + 1 < 7 && (days & (1u << (last + 1))) != 0) ++last;
    const char* comma = used > 0 ? ", " : "";
    int wrote = 0;
    if (last - day >= 2) {
      wrote = std::snprintf(out + used, size - used, "%s%s-%s", comma, names.weekdays[day], names.weekdays[last]);
    } else {
      last = day;  // a pair is written as two days
      wrote = std::snprintf(out + used, size - used, "%s%s", comma, names.weekdays[day]);
    }
    if (wrote < 0) break;
    used = std::min(size - 1, used + static_cast<size_t>(wrote));
    day = last + 1;
  }
}

bool addWorldPlace(ClockSettings& clock, const uint8_t place) {
  if (clock.places.size() >= kMaxWorldPlaces) return false;
  if (std::find(clock.places.begin(), clock.places.end(), place) != clock.places.end()) return false;
  clock.places.push_back(place);
  return true;
}

bool removeWorldPlace(ClockSettings& clock, const size_t index) {
  if (index >= clock.places.size()) return false;
  clock.places.erase(clock.places.begin() + static_cast<std::ptrdiff_t>(index));
  return true;
}

bool moveWorldPlace(ClockSettings& clock, const size_t index, const int direction) {
  const auto to = static_cast<std::ptrdiff_t>(index) + direction;
  if (index >= clock.places.size() || to < 0 || to >= static_cast<std::ptrdiff_t>(clock.places.size())) return false;
  std::swap(clock.places[index], clock.places[static_cast<size_t>(to)]);
  return true;
}

void formatZoneDifference(const int32_t seconds, char* out, const size_t size) {
  const int32_t minutes = (seconds < 0 ? -seconds : seconds) / 60;
  const char sign = seconds < 0 ? '-' : '+';
  if (minutes == 0) {
    std::snprintf(out, size, "0 h");
  } else if (minutes % 60 == 0) {
    std::snprintf(out, size, "%c%d h", sign, static_cast<int>(minutes / 60));
  } else {
    std::snprintf(out, size, "%c%d:%02d h", sign, static_cast<int>(minutes / 60), static_cast<int>(minutes % 60));
  }
}

void formatDuration(const int64_t ms, const bool tenths, char* out, const size_t size) {
  const int64_t clamped = std::max<int64_t>(ms, 0);
  const int64_t totalSeconds = clamped / 1000;
  const auto hours = static_cast<long long>(totalSeconds / 3600);
  const auto minutes = static_cast<int>(totalSeconds / 60 % 60);
  const auto seconds = static_cast<int>(totalSeconds % 60);
  int used = 0;
  if (hours > 0) {
    used = std::snprintf(out, size, "%lld:%02d:%02d", hours, minutes, seconds);
  } else {
    used = std::snprintf(out, size, "%d:%02d", minutes, seconds);
  }
  if (tenths && used > 0 && static_cast<size_t>(used) < size) {
    std::snprintf(out + used, size - used, ".%d", static_cast<int>(clamped / 100 % 10));
  }
}

}  // namespace pim::ui
