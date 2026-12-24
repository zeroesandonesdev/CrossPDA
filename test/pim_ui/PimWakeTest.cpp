#include <PimRecurrence.h>
#include <PimWake.h>
#include <gtest/gtest.h>
#include <sys/stat.h>

#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "../pim_store/StoreFixture.h"
#include "TimezoneTable.h"

using namespace pim;
using namespace pim::ui;

namespace {

// The table's rules, in table order.
std::vector<std::string> tableRules() {
  std::vector<std::string> rules;
  for (const timezone_table::Entry& entry : timezone_table::entries()) rules.push_back(entry.tz);
  return rules;
}

std::vector<std::string>& rules() {
  static std::vector<std::string> loaded = tableRules();
  return loaded;
}

const char* ruleAt(const uint8_t index) { return index < rules().size() ? rules()[index].c_str() : nullptr; }

const FixedOffsetTime kUtc;

int64_t at(const uint32_t date, const int hour, const int minute) {
  return kUtc.join(date, static_cast<uint16_t>(hour * 60 + minute));
}

ZoneTime zoneOf(const char* text) {
  PosixZone zone;
  EXPECT_TRUE(parsePosixZone(text, zone)) << text;
  return ZoneTime(zone);
}

struct Events {
  store_test::Device device;
  store_test::Device::Session s{device};

  Events() { device.clock.now = at(20270104, 8, 0); }

  // startMinute < 0: all day.
  RecordId event(const char* title, const uint32_t date, const int startMinute, std::vector<uint32_t> alarms,
                 const char* zone = "", const char* rule = nullptr) {
    Item e = store_test::withRoles(title, kRoleEvent);
    e.startDate = date;
    if (startMinute < 0) {
      e.allDay = true;
    } else {
      e.startTime = static_cast<uint16_t>(startMinute);
      e.endTime = static_cast<uint16_t>(startMinute + 60);
    }
    e.timeZone = zone;
    e.alarms.assign(alarms.begin(), alarms.end());
    if (rule != nullptr) e.repeatRule = rule;
    EXPECT_TRUE(s.store.createItem(e));
    return e.id;
  }

  EventAlarm next(const EventAlarm& after, const int64_t to, const LocalTime& device = kUtc) {
    return nextEventAlarm(s.store, device, ruleAt, after, to);
  }
};

}  // namespace

TEST(PimWake, IanaNamesAreSortedAndPointAtNamedZones) {
  size_t count = 0;
  const IanaZone* zones = ianaZones(count);
  ASSERT_GT(count, 200u);
  ASSERT_GT(rules().size(), 90u);
  for (size_t i = 0; i < count; ++i) {
    if (i > 0) EXPECT_LT(std::strcmp(zones[i - 1].name, zones[i].name), 0) << zones[i].name;
    EXPECT_LT(zones[i].index, 49) << zones[i].name;  // the named cities, not the fixed offsets
    EXPECT_EQ(ianaZoneIndex(zones[i].name, std::strlen(zones[i].name)), zones[i].index) << zones[i].name;
  }
  EXPECT_EQ(ianaZoneIndex("Europe/London", 13), 18);
  EXPECT_EQ(ianaZoneIndex("America/New_York", 16), 8);
  EXPECT_EQ(ianaZoneIndex("Australia/Sydney", 16), 43);
  // Not NUL-terminated at the length: a field read from a record.
  EXPECT_EQ(ianaZoneIndex("Europe/Paris!!", 12), 19);
  EXPECT_EQ(ianaZoneIndex("Europe/Par", 10), -1);
  EXPECT_EQ(ianaZoneIndex("Mars/Olympus_Mons", 17), -1);
  EXPECT_EQ(ianaZoneIndex("", 0), -1);
  EXPECT_EQ(ianaZoneIndex(nullptr, 0), -1);
}

// Each listed name against the host's zoneinfo, where it has one: the
// table's rule must give the same offsets through 2026-2027. Opt-in
// (PIM_TZDATA_CHECK=1), as a tz database update on a build machine would
// otherwise fail unrelated changes; run it when editing make_iana_map.py.
TEST(PimWake, IanaNamesMatchTheHostZoneinfo) {
  const char* wanted = std::getenv("PIM_TZDATA_CHECK");
  if (wanted == nullptr || std::strcmp(wanted, "1") != 0) {
    GTEST_SKIP() << "set PIM_TZDATA_CHECK=1 to compare the IANA list with this host's zoneinfo";
  }
  size_t count = 0;
  const IanaZone* zones = ianaZones(count);
  const char* saved = std::getenv("TZ");
  const std::string restore = saved != nullptr ? saved : "";
  int checked = 0;
  for (size_t i = 0; i < count; ++i) {
    struct stat info{};
    if (stat((std::string("/usr/share/zoneinfo/") + zones[i].name).c_str(), &info) != 0) continue;
    PosixZone zone;
    if (!parsePosixZone(ruleAt(zones[i].index), zone)) {
      ADD_FAILURE() << zones[i].name;
      continue;
    }
    setenv("TZ", (std::string(":") + zones[i].name).c_str(), 1);
    tzset();
    ++checked;
    for (int64_t t = at(20260101, 0, 0) / 1000; t <= at(20280101, 0, 0) / 1000; t += 1800) {
      const time_t when = static_cast<time_t>(t);
      tm local{};
      localtime_r(&when, &local);
      const int32_t offset = zoneOffsetAt(zone, t);
      if (offset != local.tm_gmtoff) {
        ADD_FAILURE() << zones[i].name << " at " << t << ": " << offset << " vs " << local.tm_gmtoff;
        break;
      }
    }
  }
  if (saved != nullptr) {
    setenv("TZ", restore.c_str(), 1);
  } else {
    unsetenv("TZ");
  }
  tzset();
  if (checked == 0) GTEST_SKIP() << "no zoneinfo on this host";
}

TEST(PimWake, EventAlarmsInOrder) {
  Events e;
  const RecordId meeting = e.event("Meeting", 20270105, 10 * 60, {10, 1440});
  const RecordId lunch = e.event("Lunch", 20270104, 12 * 60, {30});
  e.event("No alarm", 20270104, 9 * 60, {});
  const int64_t to = at(20270111, 0, 0);
  EventAlarm cursor = eventCursorAt(at(20270104, 8, 0));
  EventAlarm due = e.next(cursor, to);
  EXPECT_EQ(due.item, meeting);
  EXPECT_EQ(due.at, at(20270104, 10, 0));  // a day before
  EXPECT_EQ(due.minutesBefore, 1440u);
  cursor = due;
  due = e.next(cursor, to);
  EXPECT_EQ(due.item, lunch);
  EXPECT_EQ(due.at, at(20270104, 11, 30));
  EXPECT_EQ(due.startMs, at(20270104, 12, 0));
  EXPECT_FALSE(due.allDay);
  cursor = due;
  due = e.next(cursor, to);
  EXPECT_EQ(due.at, at(20270105, 9, 50));
  cursor = due;
  EXPECT_EQ(e.next(cursor, to).at, 0);
  // Nothing after the search's end.
  EXPECT_EQ(e.next(eventCursorAt(at(20270104, 8, 0)), at(20270104, 9, 59)).at, 0);
  // Already passed: an alarm due before the cursor is not found again.
  EXPECT_EQ(e.next(eventCursorAt(at(20270104, 11, 30)), at(20270104, 11, 31)).at, 0);
}

TEST(PimWake, TwoAlarmsAtOneTimeAreBothFound) {
  Events e;
  e.event("A", 20270104, 10 * 60, {0});
  e.event("B", 20270104, 10 * 60, {0});
  const int64_t to = at(20270105, 0, 0);
  const EventAlarm first = e.next(eventCursorAt(at(20270104, 8, 0)), to);
  const EventAlarm second = e.next(first, to);
  EXPECT_EQ(first.at, at(20270104, 10, 0));
  EXPECT_EQ(second.at, first.at);
  EXPECT_NE(second.item, first.item);
  EXPECT_EQ(e.next(second, to).at, 0);
}

TEST(PimWake, RepeatingEventsAndAllDay) {
  Events e;
  const RecordId training = e.event("Training", 20261207, 18 * 60, {60}, "", "FREQ=WEEKLY");
  const RecordId holiday = e.event("Holiday", 20270106, -1, {720});
  const int64_t to = at(20270120, 0, 0);
  EventAlarm due = e.next(eventCursorAt(at(20270104, 8, 0)), to);
  EXPECT_EQ(due.item, training);
  EXPECT_EQ(due.date, 20270104u);  // this week's, not the first in December
  EXPECT_EQ(due.at, at(20270104, 17, 0));
  due = e.next(due, to);
  // All day: from 00:00 on its date, so 12 hours before is noon the day before.
  EXPECT_EQ(due.item, holiday);
  EXPECT_EQ(due.at, at(20270105, 12, 0));
  EXPECT_TRUE(due.allDay);
  EXPECT_EQ(due.startMs, at(20270106, 0, 0));
  due = e.next(due, to);
  EXPECT_EQ(due.item, training);
  EXPECT_EQ(due.date, 20270111u);
}

TEST(PimWake, EventZones) {
  Events e;
  // 09:00 in New York is 14:00 UTC in January; floating is the device's.
  const RecordId call = e.event("Call", 20270105, 9 * 60, {0}, "America/New_York");
  const RecordId local = e.event("Local", 20270105, 9 * 60, {0}, "Nowhere/Unknown");
  const int64_t to = at(20270106, 0, 0);
  EventAlarm due = e.next(eventCursorAt(at(20270104, 8, 0)), to);
  EXPECT_EQ(due.item, local);
  EXPECT_EQ(due.at, at(20270105, 9, 0));
  due = e.next(due, to);
  EXPECT_EQ(due.item, call);
  EXPECT_EQ(due.at, at(20270105, 14, 0));
  // On a London device in summer the floating one moves with the device.
  Events summer;
  const RecordId later = summer.event("Later", 20270705, 9 * 60, {0});
  const ZoneTime london = zoneOf("GMT0BST,M3.5.0/1,M10.5.0");
  const EventAlarm found =
      summer.next(eventCursorAt(at(20270704, 0, 0)), at(20270706, 0, 0), london);
  EXPECT_EQ(found.item, later);
  EXPECT_EQ(found.at, at(20270705, 8, 0));
}

TEST(PimWake, LongLeadsRing28DaysBefore) {
  Events e;
  e.event("Near", 20270201, 9 * 60, {20 * 1440});
  const RecordId far = e.event("Far", 20270301, 9 * 60, {40 * 1440});
  const EventAlarm due = e.next(eventCursorAt(at(20270104, 8, 0)), at(20270113, 0, 0));
  EXPECT_EQ(due.at, at(20270112, 9, 0));
  // 40 days ahead would be 20 January; it rings 28 days before instead.
  EXPECT_EQ(e.next(due, at(20270125, 0, 0)).at, 0);
  // An awake search looks a day ahead.
  const EventAlarm late = e.next(eventCursorAt(at(20270131, 12, 0)), at(20270201, 12, 0));
  EXPECT_EQ(late.item, far);
  EXPECT_EQ(late.at, at(20270201, 9, 0));
  EXPECT_EQ(late.minutesBefore, kAlarmLeadDays * 1440);
}

TEST(PimWake, ChangedAndExcludedOccurrences) {
  Events e;
  const RecordId series = e.event("Training", 20270104, 18 * 60, {60}, "", "FREQ=DAILY");
  // 5 January moves to 19:00 with a 15-minute alarm; 6 January has none;
  // 7 January is deleted.
  Item moved;
  ASSERT_TRUE(e.s.store.occurrenceTemplate(series, 20270105, moved));
  moved.startTime = 19 * 60;
  moved.endTime = 20 * 60;
  moved.alarms = {15};
  ASSERT_TRUE(e.s.store.changeOccurrence(series, 20270105, moved));
  Item quiet;
  ASSERT_TRUE(e.s.store.occurrenceTemplate(series, 20270106, quiet));
  quiet.alarms.clear();
  ASSERT_TRUE(e.s.store.changeOccurrence(series, 20270106, quiet));
  ASSERT_TRUE(e.s.store.deleteOccurrence(series, 20270107));
  std::vector<int64_t> times;
  const int64_t to = at(20270109, 0, 0);
  for (EventAlarm due = e.next(eventCursorAt(at(20270104, 8, 0)), to); due.at != 0; due = e.next(due, to)) {
    times.push_back(due.at);
  }
  const std::vector<int64_t> expected = {at(20270104, 17, 0), at(20270105, 18, 45), at(20270108, 17, 0)};
  EXPECT_EQ(times, expected);
}

TEST(PimWake, AllDayOnALocalDevice) {
  Events e;
  e.event("Holiday", 20270106, -1, {60});
  // 00:00 on a device at UTC+5:30 is 18:30 UTC the day before.
  const ZoneTime india = zoneOf("IST-5:30");
  const EventAlarm due = e.next(eventCursorAt(at(20270104, 8, 0)), at(20270110, 0, 0), india);
  EXPECT_EQ(due.at, at(20270105, 17, 30));
  EXPECT_EQ(due.startMs, at(20270105, 18, 30));
}

TEST(PimWake, ZonedWeeklyEventAcrossTheMarchChanges) {
  Events e;
  // Mondays 09:00 New York, seen from a London device: 14:00 UTC until the US
  // change (14 March), 13:00 for the two weeks before Europe changes (28
  // March), then 13:00 UTC, which London shows as 14:00.
  e.event("Standup", 20270301, 9 * 60, {0}, "America/New_York", "FREQ=WEEKLY");
  const ZoneTime london = zoneOf("GMT0BST,M3.5.0/1,M10.5.0");
  std::vector<int64_t> times;
  const int64_t to = at(20270406, 0, 0);
  for (EventAlarm due = e.next(eventCursorAt(at(20270301, 0, 0)), to, london); due.at != 0;
       due = e.next(due, to, london)) {
    times.push_back(due.at);
  }
  const std::vector<int64_t> expected = {at(20270301, 14, 0), at(20270308, 14, 0), at(20270315, 13, 0),
                                         at(20270322, 13, 0), at(20270329, 13, 0), at(20270405, 13, 0)};
  EXPECT_EQ(times, expected);
}

TEST(PimWake, StartInADaylightSavingGap) {
  Events e;
  // 02:30 on 14 March 2027 doesn't happen in New York: it moves on by the gap
  // to 03:30 EDT, 07:30 UTC.
  e.event("Early", 20270314, 2 * 60 + 30, {10}, "America/New_York");
  const EventAlarm due = e.next(eventCursorAt(at(20270313, 0, 0)), at(20270315, 0, 0));
  EXPECT_EQ(due.startMs, at(20270314, 7, 30));
  EXPECT_EQ(due.at, at(20270314, 7, 20));
}

// After a sleep: late alarms ring, at most kCatchUpEvents, then the rest pass.
TEST(PimWake, CatchUpIsCapped) {
  Events e;
  for (int i = 0; i < 8; ++i) e.event("Hourly", 20270104, (9 + i) * 60, {0});
  e.event("After", 20270104, 20 * 60, {0});
  EventAlarm cursor = eventCursorAt(at(20270104, 8, 0));  // sleep began
  EventCatchUp catchUp{at(20270104, 18, 0), 0};           // woke
  std::vector<int64_t> shown;
  const int64_t to = at(20270105, 0, 0);
  for (EventAlarm due = nextEventAlarm(e.s.store, kUtc, ruleAt, cursor, catchUp, to); due.at != 0;
       due = nextEventAlarm(e.s.store, kUtc, ruleAt, cursor, catchUp, to)) {
    shown.push_back(due.at);
    if (due.at < catchUp.until) ++catchUp.shown;
    cursor = due;
  }
  const std::vector<int64_t> expected = {at(20270104, 9, 0),  at(20270104, 10, 0), at(20270104, 11, 0),
                                         at(20270104, 12, 0), at(20270104, 13, 0), at(20270104, 20, 0)};
  EXPECT_EQ(shown, expected);
}

// A week asleep: a daily alarm rings once, at its last time.
TEST(PimWake, MissedDailyAlarmRingsOnce) {
  ClockSettings clock;
  Alarm daily;
  daily.minute = 7 * 60;
  daily.days = 0x7F;
  clock.alarms.push_back(daily);
  ClockState state;
  const int64_t now = at(20270111, 9, 0);
  DueCursor cursor{at(20270104, 8, 0), INT32_MAX};  // sleep began
  const DueAlarm due = nextDueAlarm(clock, state, kUtc, cursor, now, now);
  EXPECT_EQ(due.order, 1);
  EXPECT_EQ(due.at, at(20270111, 7, 0));
  cursor = DueCursor{due.at, due.order};
  EXPECT_LT(nextDueAlarm(clock, state, kUtc, cursor, now, now).order, 0);
  // Without catching up, each day's time would ring.
  EXPECT_EQ(nextDueAlarm(clock, state, kUtc, DueCursor{at(20270104, 8, 0), INT32_MAX}, now).at,
            at(20270105, 7, 0));
}

TEST(PimWake, TrashedEventsDontRing) {
  Events e;
  const RecordId gone = e.event("Gone", 20270104, 10 * 60, {0});
  ASSERT_TRUE(e.s.store.trashItem(gone));
  EXPECT_EQ(e.next(eventCursorAt(at(20270104, 8, 0)), at(20270105, 0, 0)).at, 0);
}

TEST(PimWake, ContentVersionChangesOnItemWritesOnly) {
  Events e;
  const uint32_t before = e.s.store.contentVersion();
  e.event("New", 20270104, 10 * 60, {0});
  const uint32_t afterItem = e.s.store.contentVersion();
  EXPECT_NE(afterItem, before);
  PVector<RawField> fields;
  ASSERT_TRUE(e.s.store.writeSettings(11, fields));
  EXPECT_EQ(e.s.store.contentVersion(), afterItem);
}

TEST(PimWake, NextWakeTakesTheEarliest) {
  Events e;
  const int64_t now = at(20270104, 8, 0);
  ClockSettings clock;
  ClockState state;
  const DueCursor clockCursor{now, INT32_MAX};
  const EventAlarm eventCursor = eventCursorAt(now);
  // Nothing: a silent recheck at the horizon.
  WakeTarget target = nextWake(&e.s.store, clock, state, 0, kUtc, ruleAt, clockCursor, eventCursor, now);
  EXPECT_FALSE(target.notify);
  EXPECT_EQ(target.at, now + kWakeHorizonMs);
  Alarm alarm;
  alarm.minute = 7 * 60;
  clock.alarms.push_back(alarm);
  target = nextWake(&e.s.store, clock, state, 0, kUtc, ruleAt, clockCursor, eventCursor, now);
  EXPECT_TRUE(target.notify);
  EXPECT_EQ(target.at, at(20270105, 7, 0));
  e.event("Meeting", 20270104, 10 * 60, {15});
  target = nextWake(&e.s.store, clock, state, 0, kUtc, ruleAt, clockCursor, eventCursor, now);
  EXPECT_EQ(target.at, at(20270104, 9, 45));
  state.timerEnd = at(20270104, 8, 25);
  target = nextWake(&e.s.store, clock, state, 0, kUtc, ruleAt, clockCursor, eventCursor, now);
  EXPECT_EQ(target.at, state.timerEnd);
  // A timer end already shown doesn't count; one that has passed is due now.
  target = nextWake(&e.s.store, clock, state, state.timerEnd, kUtc, ruleAt, clockCursor, eventCursor, now);
  EXPECT_EQ(target.at, at(20270104, 9, 45));
  state.timerEnd = now - 5000;
  target = nextWake(&e.s.store, clock, state, 0, kUtc, ruleAt, clockCursor, eventCursor, now);
  EXPECT_EQ(target.at, now);
  EXPECT_TRUE(target.notify);
  // The clock not set: nothing.
  EXPECT_EQ(nextWake(&e.s.store, clock, state, 0, kUtc, ruleAt, clockCursor, eventCursor, 0).at, 0);
}

TEST(PimWake, HopSequence) {
  const int64_t due = at(20270104, 16, 0);
  const auto hops = [&](int64_t now) {
    std::vector<int64_t> sleeps;
    for (int64_t sleep = nextHop(due, now); sleep > 0; sleep = nextHop(due, now)) {
      sleeps.push_back(sleep);
      now += sleep;
    }
    EXPECT_EQ(now, due);
    return sleeps;
  };
  // 8 hours: 7.2 h, 43.2 min, 4.32 min, then the last 28.8 s.
  const std::vector<int64_t> eight = hops(due - 8 * 3600 * 1000LL);
  ASSERT_EQ(eight.size(), 4u);
  EXPECT_EQ(eight[0], 25920 * 1000LL);
  EXPECT_EQ(eight[3], 28800);
  EXPECT_EQ(hops(due - 3600 * 1000LL).size(), 3u);
  EXPECT_EQ(hops(due - 120 * 1000LL).size(), 2u);
  EXPECT_EQ(hops(due - 30 * 1000LL), std::vector<int64_t>{30000});
  EXPECT_EQ(nextHop(due, due - 500), 0);  // within a second: due
  EXPECT_EQ(nextHop(due, due + 60000), 0);
  EXPECT_EQ(nextHop(0, due), -1);
}

// The sleep timer running 5% fast or slow; each wake reads the true clock.
TEST(PimWake, HopsWithDrift) {
  const int64_t due = at(20270104, 16, 0);
  for (const double rate : {0.95, 1.05}) {
    for (const int64_t wait : {8 * 3600 * 1000LL, 3600 * 1000LL, 90 * 1000LL, 61 * 1000LL}) {
      int64_t now = due - wait;
      int wakes = 0;
      for (int64_t sleep = nextHop(due, now); sleep > 0 && wakes < 20; sleep = nextHop(due, now)) {
        now += static_cast<int64_t>(static_cast<double>(sleep) * rate);
        ++wakes;
        // Only the last sleep may pass the due time, by its drift.
        if (now > due) EXPECT_LE(now - due, 3000) << rate << " " << wait;
      }
      EXPECT_LE(wakes, 8) << rate << " " << wait;
      EXPECT_GE(now, due - kDueSlackMs) << rate << " " << wait;
    }
  }
}

TEST(PimWake, PlanSleep) {
  const int64_t now = at(20270104, 8, 0);
  EXPECT_EQ(planSleep(WakeTarget{}, now).sleepMs, -1);
  SleepPlan plan = planSleep(WakeTarget{now + 3600 * 1000LL, true}, now);
  EXPECT_EQ(plan.sleepMs, 3240 * 1000LL);
  EXPECT_TRUE(plan.silent);  // a hop
  plan = planSleep(WakeTarget{now + 30 * 1000LL, true}, now);
  EXPECT_EQ(plan.sleepMs, 30 * 1000LL);
  EXPECT_FALSE(plan.silent);  // wakes when due
  plan = planSleep(WakeTarget{now + 30 * 1000LL, false}, now);
  EXPECT_TRUE(plan.silent);  // a recheck
  plan = planSleep(WakeTarget{now, true}, now);
  EXPECT_EQ(plan.sleepMs, 0);
  EXPECT_FALSE(plan.silent);
}

TEST(PimWake, WakeRtcRecord) {
  const int64_t now = at(20270104, 8, 0);
  WakeRtc rtc;
  EXPECT_FALSE(validWakeRtc(rtc));  // zeroed or uninitialised memory
  setWakeRtc(rtc, now, now, WakeTarget{now + 3600 * 1000LL, true}, 250, true);
  EXPECT_TRUE(validWakeRtc(rtc));
  EXPECT_EQ(rtc.sleepStart, now);
  EXPECT_EQ(rtc.seedFrom, now);
  EXPECT_EQ(rtc.rtcOffset, 250);
  EXPECT_EQ(rtc.hops, 0);
  WakeRtc damaged = rtc;
  damaged.at += 1;
  EXPECT_FALSE(validWakeRtc(damaged));
  damaged = rtc;
  damaged.hops = 3;
  EXPECT_FALSE(validWakeRtc(damaged));
  damaged = rtc;
  damaged.rtcOffset = 0;
  EXPECT_FALSE(validWakeRtc(damaged));
  // A seed after the sleep start is held at it.
  setWakeRtc(rtc, now, now + 5000, WakeTarget{now + 3600 * 1000LL, true}, 0, true);
  EXPECT_EQ(rtc.seedFrom, now);
  // Nothing to wake for, or no clock: cleared.
  setWakeRtc(rtc, now, now, WakeTarget{}, 0, true);
  EXPECT_FALSE(validWakeRtc(rtc));
  setWakeRtc(rtc, 0, 0, WakeTarget{now, true}, 0, true);
  EXPECT_FALSE(validWakeRtc(rtc));
}

// Reading a book 06:50-07:10 with a 07:00 alarm: no notice shows there, so
// the cursor stays at 06:50 and the check after sleep resumes from it.
TEST(PimWake, SeedFromACursorBehindTheSleepStart) {
  const int64_t sleepStart = at(20270104, 7, 10);
  const int64_t reading = at(20270104, 6, 50);
  EXPECT_EQ(sleepSeedMs(sleepStart, DueCursor{reading, INT32_MAX}, eventCursorAt(sleepStart)), reading);
  EXPECT_EQ(sleepSeedMs(sleepStart, DueCursor{sleepStart, INT32_MAX}, eventCursorAt(reading)), reading);
  EXPECT_EQ(sleepSeedMs(sleepStart, DueCursor{}, EventAlarm{}), sleepStart);  // unset cursors
  ClockSettings clock;
  Alarm alarm;
  alarm.minute = 7 * 60;
  alarm.days = 0;
  clock.alarms.push_back(alarm);
  const ClockState state;
  const int64_t seed = sleepSeedMs(sleepStart, DueCursor{reading, INT32_MAX}, eventCursorAt(sleepStart));
  WakeRtc rtc;
  setWakeRtc(rtc, sleepStart, seed, WakeTarget{at(20270104, 7, 0), true}, 0, true);
  // The 07:00 alarm is found from the seed, not skipped.
  const DueAlarm due =
      nextDueAlarm(clock, state, kUtc, DueCursor{rtc.seedFrom, INT32_MAX}, sleepStart + 2000, sleepStart + 2000);
  EXPECT_EQ(due.at, at(20270104, 7, 0));
  // Already due at sleep: a short timer, then a visible boot.
  EXPECT_EQ(timerSleepMs(rtc, sleepStart), kMinTimerSleepMs);
  int64_t sleepMs = 0;
  EXPECT_EQ(timerWakeStep(rtc, sleepStart + 1000, sleepMs), TimerWake::Boot);
  EXPECT_TRUE(validWakeRtc(rtc));
}

TEST(PimWake, TimerSleepMs) {
  const int64_t now = at(20270104, 8, 0);
  WakeRtc rtc;
  EXPECT_EQ(timerSleepMs(rtc, now), -1);  // no record: button only
  setWakeRtc(rtc, now, now, WakeTarget{now + 3600 * 1000LL, true}, 0, true);
  EXPECT_EQ(timerSleepMs(rtc, now), 3240 * 1000LL);
  EXPECT_EQ(timerSleepMs(rtc, 0), -1);  // no clock
  // Due already (a notice not yet shown): a short timer, never a zero one.
  EXPECT_EQ(timerSleepMs(rtc, now + 3600 * 1000LL), kMinTimerSleepMs);
  EXPECT_EQ(timerSleepMs(rtc, now + 7200 * 1000LL), kMinTimerSleepMs);
  // No RTC at sleep: the record stays for late alarms, but no timer.
  setWakeRtc(rtc, now, now, WakeTarget{now + 3600 * 1000LL, true}, 0, false);
  EXPECT_TRUE(validWakeRtc(rtc));
  EXPECT_EQ(timerSleepMs(rtc, now), -1);
}

TEST(PimWake, TimerWakeSteps) {
  const int64_t start = at(20270104, 8, 0);
  const int64_t due = start + 8 * 3600 * 1000LL;
  WakeRtc rtc;
  setWakeRtc(rtc, start, start, WakeTarget{due, true}, 0, true);
  int64_t sleepMs = 0;
  int64_t now = start + timerSleepMs(rtc, start);
  int hops = 0;
  TimerWake step;
  while ((step = timerWakeStep(rtc, now, sleepMs)) == TimerWake::Sleep) {
    ASSERT_GE(sleepMs, kMinTimerSleepMs);
    now += sleepMs;
    ++hops;
    ASSERT_LT(hops, 10);
  }
  EXPECT_EQ(step, TimerWake::Boot);
  // 7.2 h armed at sleep, then 43 min, 4.3 min, 29 s.
  EXPECT_EQ(hops, 3);
  EXPECT_TRUE(validWakeRtc(rtc));  // kept: the boot rings from rtc.seedFrom
  EXPECT_EQ(rtc.sleepStart, start);
  EXPECT_EQ(rtc.hops, 3);

  // A recheck, due: plan again with the store.
  setWakeRtc(rtc, start, start, WakeTarget{start + 60 * 1000LL, false}, 0, true);
  EXPECT_EQ(timerWakeStep(rtc, start + 60 * 1000LL, sleepMs), TimerWake::Recheck);
  EXPECT_EQ(sleepMs, -1);
}

TEST(PimWake, TimerWakeGuards) {
  const int64_t start = at(20270104, 8, 0);
  WakeRtc rtc;
  int64_t sleepMs = 0;
  // No record (cold memory): boot, no timer.
  EXPECT_EQ(timerWakeStep(rtc, start, sleepMs), TimerWake::Boot);
  EXPECT_EQ(sleepMs, -1);
  // The clock well behind the sleep start, or unset: boot; the record
  // stays so missed alarms still ring.
  setWakeRtc(rtc, start, start, WakeTarget{start + 3600 * 1000LL, true}, 0, true);
  EXPECT_EQ(timerWakeStep(rtc, start - 60 * 1000LL, sleepMs), TimerWake::Boot);
  EXPECT_TRUE(validWakeRtc(rtc));
  EXPECT_EQ(timerWakeStep(rtc, 0, sleepMs), TimerWake::Boot);
  EXPECT_TRUE(validWakeRtc(rtc));
  // Too many hops in a row: boot rather than loop.
  setWakeRtc(rtc, start, start, WakeTarget{start + 3600 * 1000LL, true}, 0, true);
  int count = 0;
  while (timerWakeStep(rtc, start, sleepMs) == TimerWake::Sleep) ++count;
  EXPECT_EQ(count, kMaxWakeHops);
}

// The RTC counts whole seconds and may read a little behind the trusted
// clock: a 1 s wake for something due at sleep isn't dropped.
TEST(PimWake, HopClockSlightlyBehindTheSleepStart) {
  const int64_t start = at(20270104, 8, 0);
  WakeRtc rtc;
  setWakeRtc(rtc, start, start, WakeTarget{start, true}, 0, true);
  int64_t sleepMs = 0;
  EXPECT_EQ(timerWakeStep(rtc, start - 1500, sleepMs), TimerWake::Sleep);
  EXPECT_EQ(sleepMs, 1500);
  EXPECT_TRUE(validWakeRtc(rtc));
  EXPECT_EQ(timerWakeStep(rtc, start, sleepMs), TimerWake::Boot);
  EXPECT_TRUE(validWakeRtc(rtc));
  // Due within the slack: boot at once.
  setWakeRtc(rtc, start, start, WakeTarget{start, true}, 0, true);
  EXPECT_EQ(timerWakeStep(rtc, start - 800, sleepMs), TimerWake::Boot);
}

TEST(PimWake, FormatLate) {
  const int64_t due = at(20270104, 7, 0);
  char text[32];
  EXPECT_FALSE(formatLate(due, due + 59 * 1000LL, "%s late", text, sizeof(text)));
  EXPECT_STREQ(text, "");
  EXPECT_TRUE(formatLate(due, due + 20 * 60 * 1000LL, "%s late", text, sizeof(text)));
  EXPECT_STREQ(text, "20 min late");
  EXPECT_TRUE(formatLate(due, due + 3 * 3600 * 1000LL, "%s late", text, sizeof(text)));
  EXPECT_STREQ(text, "3 h late");
  EXPECT_FALSE(formatLate(0, due, "%s late", text, sizeof(text)));
  // A long translation is cut between characters.
  char small[8];
  EXPECT_TRUE(formatLate(due, due + 20 * 60 * 1000LL, "%s\xC3\xA9", small, sizeof(small)));
  EXPECT_STREQ(small, "20 min");  // not half of the last character
  EXPECT_TRUE(formatLate(due, due + 20 * 60 * 1000LL, "\xC3\xA9%s", small, sizeof(small)));
  EXPECT_STREQ(small, "é20 mi");  // "\xC3\xA9" then "20 mi"
}
