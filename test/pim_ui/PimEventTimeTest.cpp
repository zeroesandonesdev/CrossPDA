#include <PimCalendar.h>
#include <PimDateFormat.h>
#include <PimEventEdit.h>
#include <PimEventTime.h>
#include <PimTimeline.h>
#include <PimToday.h>
#include <PimWeather.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "../pim_store/StoreFixture.h"
#include "TimezoneTable.h"

using namespace pim;
using namespace pim::ui;

namespace {

std::vector<std::string>& rules() {
  static std::vector<std::string> loaded = [] {
    std::vector<std::string> out;
    for (const timezone_table::Entry& entry : timezone_table::entries()) out.push_back(entry.tz);
    return out;
  }();
  return loaded;
}

const char* ruleAt(const uint8_t index) { return index < rules().size() ? rules()[index].c_str() : nullptr; }

ZoneTime zoneOf(const char* text) {
  PosixZone zone;
  EXPECT_TRUE(parsePosixZone(text, zone)) << text;
  return ZoneTime(zone);
}

const ZoneTime kLondon = zoneOf("GMT0BST,M3.5.0/1,M10.5.0");

struct Events {
  store_test::Device device;
  store_test::Device::Session s{device};
  EventTimes times{kLondon, ruleAt};

  Events() { device.clock.now = kLondon.join(20261201, 8 * 60); }

  // startMinute < 0: all day. endMinute < 0: no end. endDate 0: one day.
  RecordId event(const char* title, const uint32_t date, const int startMinute, const int endMinute,
                 const char* zone, const char* rule = nullptr, const uint32_t endDate = 0) {
    Item e = store_test::withRoles(title, kRoleEvent);
    e.startDate = date;
    if (endDate != 0) e.endDate = endDate;
    if (startMinute < 0) {
      e.allDay = true;
    } else {
      e.startTime = static_cast<uint16_t>(startMinute);
      if (endMinute >= 0) e.endTime = static_cast<uint16_t>(endMinute);
    }
    e.timeZone = zone;
    if (rule != nullptr) e.repeatRule = rule;
    EXPECT_TRUE(s.store.createItem(e));
    return e.id;
  }

  std::vector<PimStore::Occurrence> on(const uint32_t from, const uint32_t to) {
    const PVector<PimStore::Occurrence> found = deviceOccurrences(s.store, from, to, times);
    return {found.begin(), found.end()};
  }
};

constexpr int kH = 60;

}  // namespace

TEST(PimEventTime, NewYorkOnALondonDeviceInDecember) {
  Events e;
  const RecordId call = e.event("Call", 20261210, 9 * kH, 10 * kH, "America/New_York");
  const auto found = e.on(20261210, 20261210);
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(found[0].item, call);
  EXPECT_EQ(found[0].date, 20261210u);
  EXPECT_EQ(found[0].startTime, 14 * kH);  // 5 hours behind
  EXPECT_EQ(found[0].endTime, 15 * kH);
  EXPECT_EQ(found[0].eventDate, 20261210u);
}

// The US changes on 14 March, Europe on 28 March 2027: four hours apart in
// between.
TEST(PimEventTime, MarchGapWeeks) {
  Events e;
  e.event("Standup", 20270301, 9 * kH, 10 * kH, "America/New_York", "FREQ=WEEKLY");
  std::vector<uint16_t> starts;
  for (const PimStore::Occurrence& o : e.on(20270301, 20270405)) starts.push_back(o.startTime);
  const std::vector<uint16_t> expected = {14 * kH, 14 * kH, 13 * kH, 13 * kH, 14 * kH, 14 * kH};
  EXPECT_EQ(starts, expected);
}

TEST(PimEventTime, LateEveningMovesToTheNextDay) {
  Events e;
  // 21:00-22:00 New York is 02:00-03:00 the next day in London.
  e.event("Late", 20261210, 21 * kH, 22 * kH, "America/New_York");
  EXPECT_TRUE(e.on(20261210, 20261210).empty());
  const auto next = e.on(20261211, 20261211);
  ASSERT_EQ(next.size(), 1u);
  EXPECT_EQ(next[0].date, 20261211u);
  EXPECT_EQ(next[0].startTime, 2 * kH);
  EXPECT_EQ(next[0].eventDate, 20261210u);  // opens and edits by its own date
}

TEST(PimEventTime, CrossingMidnightCoversBothDays) {
  Events e;
  // 18:00-21:00 New York: 23:00 to 02:00 in London.
  e.event("Show", 20261210, 18 * kH, 21 * kH, "America/New_York");
  const auto first = e.on(20261210, 20261210);
  const auto second = e.on(20261211, 20261211);
  ASSERT_EQ(first.size(), 1u);
  ASSERT_EQ(second.size(), 1u);
  EXPECT_EQ(first[0].date, 20261210u);
  EXPECT_EQ(first[0].endDate, 20261211u);
  EXPECT_EQ(first[0].startTime, 23 * kH);
  EXPECT_EQ(first[0].endTime, 2 * kH);

  // The Calendar lists it on both days, untimed, as other multi-day events.
  CalendarDataSource source;
  source.build(e.s.store, DateRange{20261210, 20261211}, 20261210, CalendarMode::Events, e.times);
  for (const uint32_t day : {20261210u, 20261211u}) {
    size_t count = 0;
    const CalendarEntry* entries = source.entries(day, count);
    ASSERT_EQ(count, 1u) << day;
    EXPECT_FALSE(entries[0].timed()) << day;
    EXPECT_EQ(entries[0].occurrence, 20261210u) << day;
  }
}

TEST(PimEventTime, EndingAtTheDevicesMidnightStaysOnOneDay) {
  Events e;
  e.event("Evening", 20261210, 14 * kH, 19 * kH, "America/New_York");  // 19:00-24:00 in London
  const auto found = e.on(20261210, 20261211);
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(found[0].endDate, 20261210u);
  EXPECT_EQ(found[0].endTime, 23 * kH + 59);
}

TEST(PimEventTime, AllDayFloatingAndUnknownKeepTheirTimes) {
  Events e;
  e.event("Holiday", 20261210, -1, -1, "America/New_York");
  e.event("Lunch", 20261210, 12 * kH, 13 * kH, "");
  e.event("Odd", 20261210, 15 * kH, 16 * kH, "Mars/Olympus_Mons");
  const auto found = e.on(20261210, 20261210);
  ASSERT_EQ(found.size(), 3u);
  EXPECT_EQ(found[0].startTime, 12 * kH);
  EXPECT_EQ(found[1].startTime, 15 * kH);
  EXPECT_EQ(found[2].startTime, ItemSummary::kNoTime);  // untimed sort last
  for (const PimStore::Occurrence& o : found) EXPECT_EQ(o.eventDate, o.date);
}

TEST(PimEventTime, WithoutRulesTheStoredTimes) {
  Events e;
  e.event("Call", 20261210, 9 * kH, 10 * kH, "America/New_York");
  const PVector<PimStore::Occurrence> found =
      deviceOccurrences(e.s.store, 20261210, 20261210, EventTimes(kLondon, nullptr));
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(found[0].startTime, 9 * kH);
}

// The event view's text is the device's time; alarms agree with the views.
TEST(PimEventTime, EventViewTextAndAlarmsAgree) {
  Events e;
  const RecordId call = e.event("Call", 20261210, 9 * kH, 10 * kH, "America/New_York");
  Item event;
  ASSERT_TRUE(e.s.store.getItem(call, event));
  ShownTimes shown;
  ASSERT_TRUE(eventInDeviceTime(e.s.store, event, event.startDate, e.times, shown));
  char text[64];
  formatEventSpan(text, sizeof(text), shown.allDay, shown.startDate, shown.endDate, shown.startTime, shown.endTime,
                  DateOrder::DayMonthYear, true, kEnglishDateNames, "All day");
  EXPECT_STREQ(text, "14:00-15:00");

  const auto found = e.on(20261210, 20261210);
  ASSERT_EQ(found.size(), 1u);
  const ItemSummary* s = e.s.store.summary(call);
  ASSERT_NE(s, nullptr);
  PimStore::Occurrence own = found[0];
  own.date = own.eventDate;
  own.startTime = 9 * kH;
  EXPECT_EQ(e.times.startMs(e.s.store, *s, own), kLondon.join(found[0].date, found[0].startTime));

  // A floating event shows as stored.
  const RecordId lunch = e.event("Lunch", 20261210, 12 * kH, 13 * kH, "");
  ASSERT_TRUE(e.s.store.getItem(lunch, event));
  EXPECT_FALSE(eventInDeviceTime(e.s.store, event, 0, e.times, shown));
  EXPECT_EQ(shown.startTime, 12 * kH);
}

TEST(PimEventTime, ZoneNamesAreSharedAndForgottenOnReopen) {
  Events e;
  const RecordId a = e.event("A", 20261210, 9 * kH, 10 * kH, "America/New_York");
  const RecordId b = e.event("B", 20261211, 9 * kH, 10 * kH, "America/New_York");
  const RecordId c = e.event("C", 20261211, 9 * kH, 10 * kH, "Europe/Paris");
  const RecordId d = e.event("D", 20261211, 9 * kH, 10 * kH, "");
  const ItemSummary* sa = e.s.store.summary(a);
  const ItemSummary* sb = e.s.store.summary(b);
  const ItemSummary* sc = e.s.store.summary(c);
  ASSERT_TRUE(sa && sb && sc);
  EXPECT_NE(sa->zone, 0);
  EXPECT_EQ(sa->zone, sb->zone);
  EXPECT_NE(sa->zone, sc->zone);
  EXPECT_EQ(e.s.store.summary(d)->zone, 0);
  ASSERT_NE(e.s.store.zoneName(sc->zone), nullptr);
  EXPECT_EQ(*e.s.store.zoneName(sc->zone), "Europe/Paris");
  EXPECT_EQ(e.s.store.zoneName(0), nullptr);
  e.s.store.open();
  ASSERT_NE(e.s.store.summary(c), nullptr);
  EXPECT_EQ(*e.s.store.zoneName(e.s.store.summary(c)->zone), "Europe/Paris");
}

// The ItemSummary zone byte fits in existing padding.
TEST(PimEventTime, SummarySizeUnchanged) { EXPECT_EQ(sizeof(ItemSummary), 136u); }

// The US changes on 14 March 2027: a daily 19:30 New York event starts at
// 00:30 London on the 14th (the 13th's) and again at 23:30 (the 14th's).
// Each opens by its own date.
TEST(PimEventTime, TwoOccurrencesOnOneDeviceDay) {
  Events e;
  const RecordId daily = e.event("Evening", 20270310, 19 * kH + 30, 20 * kH, "America/New_York", "FREQ=DAILY");
  const auto found = e.on(20270314, 20270314);
  ASSERT_EQ(found.size(), 2u);
  EXPECT_EQ(found[0].startTime, 30);
  EXPECT_EQ(found[0].eventDate, 20270313u);
  EXPECT_EQ(found[1].startTime, 23 * kH + 30);
  EXPECT_EQ(found[1].eventDate, 20270314u);

  CalendarDataSource source;
  source.build(e.s.store, DateRange{20270314, 20270314}, 20270314, CalendarMode::Events, e.times);
  size_t count = 0;
  const CalendarEntry* entries = source.entries(20270314, count);
  ASSERT_EQ(count, 2u);
  EXPECT_EQ(entries[0].item, daily);
  EXPECT_EQ(entries[0].occurrence, 20270313u);
  EXPECT_EQ(entries[1].occurrence, 20270314u);
}

// Lisbon keeps London's offsets: nothing reads differently, so no zone line.
TEST(PimEventTime, SameOffsetsShowNoZone) {
  Events e;
  const RecordId id = e.event("Call", 20261210, 9 * kH, 10 * kH, "Europe/Lisbon");
  Item event;
  ASSERT_TRUE(e.s.store.getItem(id, event));
  ShownTimes shown;
  EXPECT_FALSE(eventInDeviceTime(e.s.store, event, 0, e.times, shown));
  EXPECT_EQ(shown.startTime, 9 * kH);
  // Paris is an hour ahead in winter and summer.
  const RecordId paris = e.event("Paris", 20270710, 9 * kH, 10 * kH, "Europe/Paris");
  ASSERT_TRUE(e.s.store.getItem(paris, event));
  EXPECT_TRUE(eventInDeviceTime(e.s.store, event, 0, e.times, shown));
  EXPECT_EQ(shown.startTime, 8 * kH);
}

TEST(PimEventTime, OwnZoneLine) {
  Events e;
  const RecordId late = e.event("Late", 20261210, 21 * kH, 22 * kH, "America/New_York");
  Item event;
  ASSERT_TRUE(e.s.store.getItem(late, event));
  char text[64];
  // Shown on the 11th here, so the line names its own date.
  formatOwnZoneTime(text, sizeof(text), event, 0, 20261211, DateOrder::DayMonthYear, true, kEnglishDateNames,
                    "New York");
  EXPECT_STREQ(text, "21:00-22:00 Thu 10 Dec  New York");
  formatOwnZoneTime(text, sizeof(text), event, 0, 20261210, DateOrder::DayMonthYear, true, kEnglishDateNames,
                    "New York");
  EXPECT_STREQ(text, "21:00-22:00  New York");
  event.endTime.reset();
  formatOwnZoneTime(text, sizeof(text), event, 0, 20261210, DateOrder::DayMonthYear, true, kEnglishDateNames,
                    "New York");
  EXPECT_STREQ(text, "21:00  New York");
}

// Paging two rows at a time still gives both days of an occurrence that
// crosses the device's midnight, each opening the same occurrence.
TEST(PimEventTime, TimelinePagesAcrossMidnight) {
  Events e;
  const RecordId show = e.event("Show", 20261210, 18 * kH, 21 * kH, "America/New_York");  // 23:00-02:00
  const RecordId early = e.event("Early", 20261211, 8 * kH, 9 * kH, "");
  TimelineRequest request;
  request.forward = true;
  request.maxRows = 2;
  request.today = 20261210;
  request.nowMinute = 8 * kH;
  std::vector<TimelineRow> rows;
  for (int i = 0; i < 20; ++i) {
    TimelinePage page;
    buildTimelinePage(e.s.store, e.times, TimelineFilter{}, request, page);
    for (const TimelineRow& r : page.rows) {
      if (r.kind != TimelineRow::Kind::DayHeader) rows.push_back(r);
    }
    if (!page.moreAfter) break;
    request.anchor = page.last;
  }
  ASSERT_EQ(rows.size(), 3u);
  EXPECT_EQ(rows[0].key.item, show);
  EXPECT_EQ(rows[0].key.date, 20261210u);
  EXPECT_EQ(rows[0].key.minute, 23 * kH);
  EXPECT_EQ(rows[1].key.item, show);
  EXPECT_EQ(rows[1].key.date, 20261211u);
  EXPECT_EQ(rows[1].dayIndex, 1u);
  for (int i : {0, 1}) EXPECT_EQ(rows[i].occurrence, 20261210u);
  EXPECT_EQ(rows[2].key.item, early);
}

TEST(PimEventTime, ScheduleAndRainWarnings) {
  Events e;
  const RecordId late = e.event("Late", 20261210, 21 * kH, 22 * kH, "America/New_York");  // 02:00 on the 11th
  PVector<WidgetEntry> out;
  ASSERT_EQ(scheduleEntries(e.s.store, 20261211, 1, 10, out, e.times), 1u);
  EXPECT_EQ(out[0].item, late);
  EXPECT_EQ(out[0].minute, 2 * kH);
  EXPECT_EQ(out[0].occurrence, 20261210u);
  scheduleEntries(e.s.store, 20261210, 1, 10, out, e.times);
  EXPECT_TRUE(out.empty());

  Item event;
  ASSERT_TRUE(e.s.store.getItem(late, event));
  event.location = "Park";
  ASSERT_TRUE(e.s.store.saveItem(event));
  Forecast forecast;
  forecast.firstHour = kLondon.join(20261210, 0) / 1000;
  forecast.hours.resize(72);
  for (WeatherHour& hour : forecast.hours) hour.rainChance = 90;
  PVector<RainWarning> warnings;
  rainWarnings(e.s.store, forecast, e.times, 50, kLondon.join(20261210, 12 * kH), warnings);
  ASSERT_EQ(warnings.size(), 1u);
  EXPECT_EQ(warnings[0].date, 20261211u);
  EXPECT_EQ(warnings[0].startTime, 2 * kH);
  EXPECT_EQ(warnings[0].occurrence, 20261210u);
}

TEST(PimEventTime, SeriesWithAnExcludedAndAChangedDate) {
  Events e;
  const RecordId series = e.event("Standup", 20261207, 9 * kH, 10 * kH, "America/New_York", "FREQ=DAILY");
  ASSERT_TRUE(e.s.store.deleteOccurrence(series, 20261208));
  Item changed;
  ASSERT_TRUE(e.s.store.occurrenceTemplate(series, 20261209, changed));
  changed.startTime = 10 * kH;
  changed.endTime = 11 * kH;
  ASSERT_TRUE(e.s.store.changeOccurrence(series, 20261209, changed));
  const auto found = e.on(20261207, 20261210);
  ASSERT_EQ(found.size(), 3u);
  EXPECT_EQ(found[0].date, 20261207u);
  EXPECT_EQ(found[0].startTime, 14 * kH);
  EXPECT_EQ(found[1].item, changed.id);  // keeps the series' zone
  EXPECT_EQ(found[1].date, 20261209u);
  EXPECT_EQ(found[1].startTime, 15 * kH);
  EXPECT_EQ(found[1].eventDate, 20261209u);
  EXPECT_EQ(found[2].date, 20261210u);
  EXPECT_EQ(found[2].startTime, 14 * kH);
}

// Six zones: more than are kept parsed, read twice.
TEST(PimEventTime, MoreZonesThanTheCacheHolds) {
  Events e;
  const char* zones[] = {"America/New_York", "America/Los_Angeles", "Asia/Tokyo",
                         "Australia/Sydney", "Asia/Kolkata",        "Europe/Paris"};
  for (const char* zone : zones) e.event(zone, 20261210, 12 * kH, 13 * kH, zone);
  const std::vector<uint16_t> expected = {1 * kH, 3 * kH, 6 * kH + 30, 11 * kH, 17 * kH, 20 * kH};
  for (int pass = 0; pass < 2; ++pass) {
    std::vector<uint16_t> starts;
    for (const PimStore::Occurrence& o : e.on(20261210, 20261210)) starts.push_back(o.startTime);
    EXPECT_EQ(starts, expected) << pass;
  }
}

// 02:30 does not exist in New York on 14 March 2027: it starts at 03:30
// EDT, 07:30 in London.
TEST(PimEventTime, OwnStartInTheSpringGap) {
  Events e;
  e.event("Gap", 20270314, 2 * kH + 30, 4 * kH, "America/New_York");
  const auto found = e.on(20270314, 20270314);
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(found[0].startTime, 7 * kH + 30);
  EXPECT_EQ(found[0].endTime, 8 * kH);
}

TEST(PimEventTime, NoEndAndSeveralDays) {
  Events e;
  e.event("Open", 20261210, 21 * kH, -1, "America/New_York");
  auto found = e.on(20261211, 20261211);
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(found[0].startTime, 2 * kH);
  EXPECT_EQ(found[0].endDate, 20261211u);
  EXPECT_EQ(found[0].endTime, ItemSummary::kNoTime);

  Events f;
  f.event("Conference", 20261210, 9 * kH, 17 * kH, "America/New_York", nullptr, 20261212);
  found = f.on(20261210, 20261212);
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(found[0].date, 20261210u);
  EXPECT_EQ(found[0].startTime, 14 * kH);
  EXPECT_EQ(found[0].endDate, 20261212u);
  EXPECT_EQ(found[0].endTime, 22 * kH);
}
