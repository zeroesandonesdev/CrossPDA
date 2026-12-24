#include <PimClock.h>
#include <PimRecurrence.h>
#include <PimTimeZone.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using pim::PVector;
using pim::RawField;
using namespace pim::ui;

namespace {

int64_t utcMs(const uint32_t date, const int hour, const int minute, const int second = 0) {
  return (static_cast<int64_t>(pim::dayNumber(date)) * 86400 + hour * 3600 + minute * 60 + second) * 1000;
}

ZoneTime zoneOf(const char* text) {
  PosixZone zone;
  EXPECT_TRUE(parsePosixZone(text, zone)) << text;
  return ZoneTime(zone);
}

constexpr const char* kLondon = "GMT0BST,M3.5.0/1,M10.5.0";
constexpr const char* kNewYork = "EST5EDT,M3.2.0,M11.1.0";
constexpr const char* kIndia = "IST-5:30";

RawField field(uint16_t tag, std::initializer_list<uint8_t> bytes) {
  RawField f;
  f.tag = tag;
  f.value.assign(bytes.begin(), bytes.end());
  return f;
}

}  // namespace

// Spec pim-clock "World clock", scenario "New York".
TEST(PimClock, WorldClockDifferenceAndTime) {
  const ZoneTime london = zoneOf(kLondon);
  const ZoneTime newYork = zoneOf(kNewYork);
  const int64_t now = utcMs(20261212, 14, 32);  // 14:32 in London in December
  uint32_t date = 0;
  uint16_t minute = 0;
  newYork.split(now, date, minute);
  EXPECT_EQ(minute, 9 * 60 + 32);
  EXPECT_EQ(date, 20261212u);
  char text[16];
  formatZoneDifference(newYork.offsetAt(now) - london.offsetAt(now), text, sizeof(text));
  EXPECT_STREQ(text, "-5 h");
  // Between the US and UK changes (2026-03-08 to 03-29) it is 4 hours.
  const int64_t march = utcMs(20260315, 12, 0);
  formatZoneDifference(newYork.offsetAt(march) - london.offsetAt(march), text, sizeof(text));
  EXPECT_STREQ(text, "-4 h");
  const ZoneTime india = zoneOf(kIndia);
  formatZoneDifference(india.offsetAt(now) - london.offsetAt(now), text, sizeof(text));
  EXPECT_STREQ(text, "+5:30 h");
  formatZoneDifference(0, text, sizeof(text));
  EXPECT_STREQ(text, "0 h");
  formatZoneDifference(-(3 * 3600 + 30 * 60), text, sizeof(text));
  EXPECT_STREQ(text, "-3:30 h");
  // Late evening in London is already tomorrow in India.
  india.split(utcMs(20261212, 22, 0), date, minute);
  EXPECT_EQ(date, 20261213u);
  EXPECT_EQ(minute, 3 * 60 + 30);
}

TEST(PimClock, WorldPlaceListChanges) {
  ClockSettings c;
  EXPECT_TRUE(addWorldPlace(c, 8));
  EXPECT_FALSE(addWorldPlace(c, 8));  // already there
  EXPECT_TRUE(addWorldPlace(c, 33));
  EXPECT_TRUE(moveWorldPlace(c, 1, -1));
  EXPECT_EQ(c.places[0], 33);
  EXPECT_FALSE(moveWorldPlace(c, 0, -1));
  EXPECT_TRUE(removeWorldPlace(c, 0));
  ASSERT_EQ(c.places.size(), 1u);
  EXPECT_EQ(c.places[0], 8);
  for (uint8_t i = 100; c.places.size() < kMaxWorldPlaces; ++i) ASSERT_TRUE(addWorldPlace(c, i));
  EXPECT_FALSE(addWorldPlace(c, 1));
}

// Spec "Stopwatch keeps counting while asleep", scenario "Sleeping during a drill".
TEST(PimClock, StopwatchCountsFromTheStoredStart) {
  ClockState c;
  const int64_t start = utcMs(20261212, 10, 0, 0);
  startStopwatch(c, start);
  // The state is saved and read back, as across a sleep.
  ClockState woken = decodeClockState(encodeClockState(c));
  EXPECT_TRUE(stopwatchRunning(woken));
  char text[16];
  formatDuration(stopwatchElapsed(woken, utcMs(20261212, 10, 12, 30)), false, text, sizeof(text));
  EXPECT_STREQ(text, "12:30");

  EXPECT_TRUE(lapStopwatch(woken, utcMs(20261212, 10, 12, 30)));
  stopStopwatch(woken, utcMs(20261212, 10, 13, 0));
  EXPECT_FALSE(stopwatchRunning(woken));
  EXPECT_FALSE(lapStopwatch(woken, utcMs(20261212, 10, 14, 0)));  // stopped
  EXPECT_EQ(stopwatchElapsed(woken, utcMs(20261212, 11, 0, 0)), 13 * 60 * 1000);
  // Started again later, it carries on from 13:00.
  startStopwatch(woken, utcMs(20261212, 11, 0, 0));
  EXPECT_EQ(stopwatchElapsed(woken, utcMs(20261212, 11, 0, 5)), 13 * 60 * 1000 + 5000);
  ASSERT_EQ(woken.laps.size(), 1u);
  EXPECT_EQ(woken.laps[0], 750000u);
  resetStopwatch(woken);
  EXPECT_EQ(stopwatchElapsed(woken, utcMs(20261212, 12, 0, 0)), 0);
  EXPECT_TRUE(woken.laps.empty());
  // An unset clock changes nothing.
  startStopwatch(woken, 0);
  EXPECT_FALSE(stopwatchRunning(woken));
  // Laps stop at kMaxLaps.
  startStopwatch(woken, utcMs(20261212, 12, 0, 0));
  for (size_t i = 0; i < kMaxLaps; ++i) ASSERT_TRUE(lapStopwatch(woken, utcMs(20261212, 12, 0, 1)));
  EXPECT_FALSE(lapStopwatch(woken, utcMs(20261212, 12, 0, 2)));
}

TEST(PimClock, DurationText) {
  char text[24];
  formatDuration(0, false, text, sizeof(text));
  EXPECT_STREQ(text, "0:00");
  formatDuration(25 * 60 * 1000, false, text, sizeof(text));
  EXPECT_STREQ(text, "25:00");
  formatDuration((3600 + 2 * 60 + 3) * 1000LL, false, text, sizeof(text));
  EXPECT_STREQ(text, "1:02:03");
  formatDuration(750400, true, text, sizeof(text));
  EXPECT_STREQ(text, "12:30.4");
  formatDuration(-5, false, text, sizeof(text));
  EXPECT_STREQ(text, "0:00");
}

// Spec "Countdown timer", scenario "Half-time".
TEST(PimClock, TimerFromTheRecentList) {
  ClockState c;
  ClockSettings settings;
  const int64_t now = utcMs(20261212, 15, 0);
  ASSERT_TRUE(startTimer(c, 10 * 60, now));
  addRecentTimer(settings, 10 * 60);
  cancelTimer(c);
  ASSERT_TRUE(startTimer(c, 25 * 60, now));
  addRecentTimer(settings, 25 * 60);
  ASSERT_EQ(settings.recentTimers.size(), 2u);
  EXPECT_EQ(settings.recentTimers[0], 25u * 60);  // newest first
  cancelTimer(c);
  EXPECT_EQ(timerState(c), TimerState::Idle);
  // Reused from the list: counts down from 25:00 and stays first, once.
  ASSERT_TRUE(startTimer(c, settings.recentTimers[0], now));
  addRecentTimer(settings, settings.recentTimers[0]);
  EXPECT_EQ(settings.recentTimers.size(), 2u);
  char text[16];
  formatDuration(timerRemaining(c, now), false, text, sizeof(text));
  EXPECT_STREQ(text, "25:00");
  EXPECT_EQ(timerState(c), TimerState::Running);
  EXPECT_EQ(timerRemaining(c, 0), 0);  // clock not set

  pauseTimer(c, now + 60 * 1000);
  EXPECT_EQ(timerState(c), TimerState::Paused);
  EXPECT_EQ(timerRemaining(c, now + 10 * 60 * 1000), 24 * 60 * 1000);  // paused: no change
  resumeTimer(c, now + 10 * 60 * 1000);
  EXPECT_EQ(c.timerEnd, now + 34 * 60 * 1000);
  EXPECT_FALSE(timerEnded(c, now + 34 * 60 * 1000 - 1));
  EXPECT_TRUE(timerEnded(c, now + 34 * 60 * 1000));
  EXPECT_EQ(timerRemaining(c, now + 40 * 60 * 1000), 0);
  extendTimer(c, 5 * 60, now + 40 * 60 * 1000);  // +5 minutes after it ended
  EXPECT_EQ(timerRemaining(c, now + 40 * 60 * 1000), 5 * 60 * 1000);
  EXPECT_EQ(c.timerSeconds, 5u * 60);  // its notice shows 5 min

  EXPECT_FALSE(startTimer(c, 0, now));
  EXPECT_FALSE(startTimer(c, kMaxTimerSeconds + 1, now));
  for (uint32_t m = 1; m <= 7; ++m) addRecentTimer(settings, m * 60);
  EXPECT_EQ(settings.recentTimers.size(), kMaxRecentTimers);
  EXPECT_EQ(settings.recentTimers[0], 7u * 60);
}

// Spec "Alarm clock", scenario "Weekday alarm".
TEST(PimClock, WeekdayAlarmIsDueOnTheNextWeekday) {
  const ZoneTime london = zoneOf(kLondon);
  Alarm alarm;
  alarm.minute = 7 * 60;
  alarm.days = 0x1F;  // Monday to Friday
  // Friday 2026-12-11 at 08:00: next is Monday 14th.
  EXPECT_EQ(nextAlarmTime(alarm, london, utcMs(20261211, 8, 0)), utcMs(20261214, 7, 0));
  // Monday at 06:59: today.
  EXPECT_EQ(nextAlarmTime(alarm, london, utcMs(20261214, 6, 59)), utcMs(20261214, 7, 0));
  // Exactly at 07:00 it is the next day's.
  EXPECT_EQ(nextAlarmTime(alarm, london, utcMs(20261214, 7, 0)), utcMs(20261215, 7, 0));
  alarm.on = false;
  EXPECT_EQ(nextAlarmTime(alarm, london, utcMs(20261214, 6, 0)), 0);
  // Once: the next 07:00.
  alarm.on = true;
  alarm.days = 0;
  EXPECT_EQ(nextAlarmTime(alarm, london, utcMs(20261212, 8, 0)), utcMs(20261213, 7, 0));
  // In summer time 07:00 is 06:00 UTC.
  EXPECT_EQ(nextAlarmTime(alarm, london, utcMs(20260701, 8, 0)), utcMs(20260702, 6, 0));
}

TEST(PimClock, AlarmsAcrossDaylightSaving) {
  const ZoneTime newYork = zoneOf(kNewYork);
  Alarm alarm;
  alarm.minute = 2 * 60 + 30;  // 02:30 is skipped on 2026-03-08
  alarm.days = kEveryDay;
  // 03:30 EDT (07:30 UTC) that day: moved on by the gap.
  EXPECT_EQ(nextAlarmTime(alarm, newYork, utcMs(20260308, 5, 0)), utcMs(20260308, 7, 30));
  // The day before, 02:30 EST is 07:30 UTC; the day after, 02:30 EDT is 06:30 UTC.
  EXPECT_EQ(nextAlarmTime(alarm, newYork, utcMs(20260307, 5, 0)), utcMs(20260307, 7, 30));
  EXPECT_EQ(nextAlarmTime(alarm, newYork, utcMs(20260308, 8, 0)), utcMs(20260309, 6, 30));
  // 01:30 happens twice on 2026-11-01: due the first time (EDT, 05:30 UTC), once.
  alarm.minute = 90;
  const int64_t first = nextAlarmTime(alarm, newYork, utcMs(20261101, 4, 0));
  EXPECT_EQ(first, utcMs(20261101, 5, 30));
  EXPECT_EQ(nextAlarmTime(alarm, newYork, first), utcMs(20261102, 6, 30));
}

TEST(PimClock, DueAlarmsSnoozeAndOneTimeAlarms) {
  const ZoneTime london = zoneOf(kLondon);
  ClockSettings c;
  ClockState state;
  Alarm seven;
  seven.minute = 7 * 60;
  Alarm six;
  six.minute = 6 * 60;
  six.days = kEveryDay;
  six.label = "Run";
  ASSERT_TRUE(addAlarm(c, seven));
  ASSERT_TRUE(addAlarm(c, six));
  ASSERT_EQ(c.alarms[0].label, "Run");  // sorted by time
  const auto due = [&](const int64_t from, const int64_t to) {
    return nextDueAlarm(c, state, london, DueCursor{from, 1 << 30}, to);
  };
  EXPECT_EQ(due(utcMs(20261212, 5, 0), utcMs(20261212, 5, 59)).order, -1);
  DueAlarm found = due(utcMs(20261212, 5, 59), utcMs(20261212, 6, 0));
  EXPECT_EQ(found.order, 1);  // alarm 0
  EXPECT_EQ(found.at, utcMs(20261212, 6, 0));
  EXPECT_EQ(due(utcMs(20261212, 6, 59), utcMs(20261212, 7, 0)).order, 2);
  // A one-time alarm turns off once it has rung.
  alarmRang(c, 1);
  EXPECT_FALSE(c.alarms[1].on);
  EXPECT_EQ(due(utcMs(20261213, 6, 59), utcMs(20261213, 7, 0)).order, -1);
  alarmRang(c, 0);
  EXPECT_TRUE(c.alarms[0].on);  // repeating
  // Snoozed for 5 minutes: it rings with the alarm's time and label, even
  // after the alarm list changes.
  snoozeAlarm(state, c.alarms[0], utcMs(20261212, 6, 5));
  ASSERT_TRUE(removeAlarm(c, 0));
  found = due(utcMs(20261212, 6, 1), utcMs(20261212, 6, 5));
  EXPECT_EQ(found.order, 0);
  EXPECT_EQ(state.snoozeMinute, 6 * 60);
  EXPECT_EQ(state.snoozeLabel, "Run");
  clearSnooze(state);
  EXPECT_EQ(due(utcMs(20261212, 6, 1), utcMs(20261212, 6, 5)).order, -1);
  while (c.alarms.size() < kMaxAlarms) ASSERT_TRUE(addAlarm(c, seven));
  EXPECT_FALSE(addAlarm(c, seven));
  Alarm bad;
  bad.minute = 24 * 60;
  EXPECT_FALSE(replaceAlarm(c, 0, bad));
}

// Two alarms at 07:00 and a snooze due then too: each is found once, in turn.
TEST(PimClock, AlarmsDueAtTheSameTimeAreAllFound) {
  const ZoneTime london = zoneOf(kLondon);
  ClockSettings c;
  ClockState state;
  Alarm a;
  a.minute = 7 * 60;
  a.days = kEveryDay;
  ASSERT_TRUE(addAlarm(c, a));
  a.label = "Second";
  ASSERT_TRUE(addAlarm(c, a));
  snoozeAlarm(state, a, utcMs(20261212, 7, 0));
  DueCursor cursor{utcMs(20261212, 6, 0), 1 << 30};
  const int64_t now = utcMs(20261212, 7, 0, 30);
  int found[4] = {-1, -1, -1, -1};
  for (int& order : found) {
    const DueAlarm due = nextDueAlarm(c, state, london, cursor, now);
    order = due.order;
    if (due.order < 0) break;
    EXPECT_EQ(due.at, utcMs(20261212, 7, 0));
    cursor = DueCursor{due.at, due.order};
  }
  EXPECT_EQ(found[0], 0);  // the snooze
  EXPECT_EQ(found[1], 1);
  EXPECT_EQ(found[2], 2);
  EXPECT_EQ(found[3], -1);
}

TEST(PimClock, MarkShowsForAlarmsAndTimers) {
  ClockSettings c;
  ClockState state;
  EXPECT_FALSE(clockMarkShown(c, state));
  Alarm a;
  a.on = false;
  ASSERT_TRUE(addAlarm(c, a));
  EXPECT_FALSE(clockMarkShown(c, state));
  ASSERT_TRUE(startTimer(state, 60, utcMs(20261212, 7, 0)));
  EXPECT_TRUE(clockMarkShown(c, state));
  cancelTimer(state);
  c.alarms[0].on = true;
  EXPECT_TRUE(clockMarkShown(c, state));
}

TEST(PimClock, AlarmDaysText) {
  char text[48];
  const auto days = [&](const uint8_t bits) {
    formatAlarmDays(bits, kEnglishDateNames, "Every day", "Once", text, sizeof(text));
    return std::string(text);
  };
  EXPECT_EQ(days(0), "Once");
  EXPECT_EQ(days(kEveryDay), "Every day");
  EXPECT_EQ(days(0x1F), "Mon-Fri");
  EXPECT_EQ(days(0x60), "Sat, Sun");
  EXPECT_EQ(days(0x1D), "Mon, Wed-Fri");
  EXPECT_EQ(days(0x55), "Mon, Wed, Fri, Sun");
}

// docs/pim-record-format.md, areas 6 and 11.
TEST(PimClock, SettingsRoundTripAndKeepUnknownFields) {
  const ClockSettings defaults = decodeClock({});
  EXPECT_TRUE(defaults.places.empty());
  EXPECT_TRUE(defaults.alarms.empty());
  EXPECT_EQ(timerState(decodeClockState({})), TimerState::Idle);

  ClockSettings c;
  c.places = {8, 33, 50};
  Alarm a;
  a.minute = 6 * 60 + 45;
  a.days = 0x1F;
  a.label = "Work";
  c.alarms.push_back(a);
  a.minute = 9 * 60;
  a.days = 0;
  a.on = false;
  a.label.clear();
  c.alarms.push_back(a);
  c.recentTimers = {1500, 300};
  c.flashLight = true;
  c.unknown.push_back(field(40, {7}));
  EXPECT_FALSE(defaults.flashLight);
  const ClockSettings back = decodeClock(encodeClock(c));
  EXPECT_TRUE(back.flashLight);
  EXPECT_TRUE(sameClockSettings(c, back));
  ASSERT_EQ(back.unknown.size(), 1u);
  EXPECT_EQ(back.unknown[0].tag, 40);

  ClockState st;
  st.stopwatchStart = utcMs(20261212, 10, 0);
  st.stopwatchBanked = 4321;
  st.laps = {1000, 2000};
  st.timerLeft = 60000;
  st.timerSeconds = 1500;
  st.snoozeUntil = utcMs(20261212, 9, 5);
  st.snoozeMinute = 9 * 60;
  st.snoozeLabel = "Work";
  st.unknown.push_back(field(41, {1}));
  const ClockState stBack = decodeClockState(encodeClockState(st));
  EXPECT_TRUE(sameClockState(st, stBack));
  ASSERT_EQ(stBack.unknown.size(), 1u);
  st.timerLeft = 0;
  st.timerEnd = utcMs(20261212, 10, 25);
  EXPECT_TRUE(sameClockState(st, decodeClockState(encodeClockState(st))));

  // Bad values are dropped: a repeated place, a minute past 23:59, a zero
  // recent duration; a negative time, a paused time over a day, a snooze
  // with a minute past 23:59.
  const ClockSettings odd = decodeClock({field(1, {3}), field(1, {3}), field(2, {0xA0, 0x05, 0x7F, 1}),
                                         field(2, {0x1E, 0, 0xFF, 1, 'A'}), field(3, {0, 0, 0, 0})});
  ASSERT_EQ(odd.places.size(), 1u);
  ASSERT_EQ(odd.alarms.size(), 1u);
  EXPECT_EQ(odd.alarms[0].minute, 30);
  EXPECT_EQ(odd.alarms[0].days, kEveryDay);
  EXPECT_EQ(odd.alarms[0].label, "A");
  EXPECT_TRUE(odd.recentTimers.empty());
  const ClockState oddState = decodeClockState({field(1, {0, 0, 0, 0, 0, 0, 0, 0x80}), field(5, {0, 0, 0, 0x10}),
                                                field(7, {1, 0, 0, 0, 0, 0, 0, 0, 0xA0, 0x05})});
  EXPECT_EQ(oddState.stopwatchStart, 0);
  EXPECT_EQ(oddState.timerLeft, 0u);
  EXPECT_EQ(oddState.snoozeUntil, 0);

  store_test::Device device;
  {
    store_test::Device::Session s(device);
    ASSERT_TRUE(saveClock(s.store, c));
    ASSERT_TRUE(saveClockState(s.store, st));
  }
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_TRUE(sameClockSettings(loaded.clock, c));
  EXPECT_TRUE(sameClockState(loaded.clockState, st));
}
