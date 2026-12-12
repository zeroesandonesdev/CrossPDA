#include <PimRecurrence.h>
#include <PimSettings.h>
#include <PimToday.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <vector>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;
using LineKind = NowLine::Kind;

namespace {

// Events keep their stored times: no zone table.
const FixedOffsetTime kStoredClock;
const EventTimes kStoredTimes(kStoredClock, nullptr);

// Wednesday 6 January 2027, 11:40; the tests run in UTC.
constexpr uint32_t kToday = 20270106;
const FixedOffsetTime kUtc;

int64_t at(uint32_t date, int hour, int minute) { return kUtc.join(date, static_cast<uint16_t>(hour * 60 + minute)); }

struct Today {
  store_test::Device device;
  store_test::Device::Session s{device};

  Today() { device.clock.now = at(kToday, 11, 40); }

  RecordId create(Item item, int64_t when = 0) {
    device.clock.now = when != 0 ? when : at(20261201, 9, 0);
    EXPECT_TRUE(s.store.createItem(item));
    device.clock.now = at(kToday, 11, 40);
    return item.id;
  }

  RecordId event(const char* title, uint32_t date, int startMinute, uint32_t endDate = 0) {
    Item e = store_test::withRoles(title, kRoleEvent);
    e.startDate = date;
    if (endDate != 0) e.endDate = endDate;
    if (startMinute < 0) {
      e.allDay = true;
    } else {
      e.startTime = static_cast<uint16_t>(startMinute);
      e.endTime = static_cast<uint16_t>(startMinute + 60);
    }
    return create(e);
  }

  RecordId task(const char* title, uint32_t due, bool done = false) {
    Item t = store_test::withRoles(title, kRoleTask);
    if (due != 0) t.dueDate = due;
    t.done = done;
    return create(t);
  }
};

std::vector<RecordId> items(const PVector<WidgetEntry>& entries) {
  std::vector<RecordId> out;
  for (const WidgetEntry& e : entries) out.push_back(e.item);
  return out;
}

}  // namespace

TEST(PimToday, PlaceRoundTrips) {
  // A fresh history entry is the Now page.
  EXPECT_TRUE(todayPlace(ScrollAnchor{}).now);
  EXPECT_EQ(toAnchor(TodayPlace{}).time, 0);

  // Forward and back from Now are timeline pages, not the Now page.
  for (const bool forward : {true, false}) {
    TodayPlace place;
    place.now = false;
    place.forward = forward;
    const TodayPlace back = todayPlace(toAnchor(place));
    EXPECT_FALSE(back.now);
    EXPECT_EQ(back.forward, forward);
    EXPECT_TRUE(back.anchor == nowKey());
  }

  TodayPlace place;
  place.now = false;
  place.forward = false;
  place.anchor.side = 0;
  place.anchor.date = 20261224;
  place.anchor.minute = 615;
  place.anchor.order = 3;
  place.anchor.sub = 12;
  place.anchor.item[0] = 7;
  const TodayPlace back = todayPlace(toAnchor(place));
  EXPECT_FALSE(back.now);
  EXPECT_FALSE(back.forward);
  EXPECT_TRUE(back.anchor == place.anchor);
}

TEST(PimToday, LayoutSharesLinesTopFirst) {
  const WidgetKind widgets[] = {WidgetKind::DateClock, WidgetKind::Reading, WidgetKind::Schedule, WidgetKind::DueTasks};
  const uint16_t entries[] = {0, 0, 5, 1};
  NowLine out[16];

  // Room for everything: every entry, nothing more.
  size_t n = layoutNowBlock(widgets, entries, 4, 12, out);
  ASSERT_EQ(n, 10u);
  EXPECT_EQ(out[0].kind, LineKind::Single);
  EXPECT_EQ(out[1].kind, LineKind::Single);
  EXPECT_EQ(out[2].kind, LineKind::Heading);
  EXPECT_EQ(out[2].more, 0);
  EXPECT_EQ(out[8].widget, WidgetKind::DueTasks);
  EXPECT_EQ(out[8].kind, LineKind::Heading);
  EXPECT_EQ(out[9].kind, LineKind::Entry);

  // Seven lines: a first line for each widget (4), one entry for each list
  // (2), then a second schedule entry; its heading says 3 more.
  n = layoutNowBlock(widgets, entries, 4, 7, out);
  ASSERT_EQ(n, 7u);
  EXPECT_EQ(out[2].widget, WidgetKind::Schedule);
  EXPECT_EQ(out[2].more, 3);
  EXPECT_EQ(out[3].kind, LineKind::Entry);
  EXPECT_EQ(out[3].entry, 0);
  EXPECT_EQ(out[4].entry, 1);
  EXPECT_EQ(out[5].widget, WidgetKind::DueTasks);
  EXPECT_EQ(out[5].more, 0);

  // Too few lines for every widget: the bottom ones are left out.
  n = layoutNowBlock(widgets, entries, 4, 3, out);
  ASSERT_EQ(n, 3u);
  EXPECT_EQ(out[2].widget, WidgetKind::Schedule);
  EXPECT_EQ(out[2].more, 5);

  // An empty list widget keeps its heading.
  const uint16_t none[] = {0, 0, 0, 0};
  n = layoutNowBlock(widgets, none, 4, 12, out);
  EXPECT_EQ(n, 4u);
  EXPECT_EQ(out[3].kind, LineKind::Heading);
}

TEST(PimToday, ScheduleListsTodaysEvents) {
  Today t;
  const RecordId standUp = t.event("Stand-up", kToday, 9 * 60);
  const RecordId lunch = t.event("Lunch", kToday, 13 * 60);
  const RecordId trip = t.event("Trip", 20270105, -1, 20270107);
  const RecordId tomorrow = t.event("Dentist", 20270107, 10 * 60);
  Item contact = store_test::withRoles("Ann Lee", kRoleContact);
  contact.birthday = 19900106;
  t.create(contact);

  PVector<WidgetEntry> out;
  scheduleEntries(t.s.store, kToday, 1, 10, out, kStoredTimes);
  // Untimed first, then by start; no birthdays.
  EXPECT_EQ(items(out), (std::vector<RecordId>{trip, standUp, lunch}));
  EXPECT_EQ(out[0].date, 20270105u);  // the occurrence, to open it
  EXPECT_EQ(out[0].minute, ItemSummary::kNoTime);
  EXPECT_EQ(out[1].minute, 9 * 60);

  scheduleEntries(t.s.store, kToday, 2, 10, out, kStoredTimes);
  EXPECT_EQ(items(out), (std::vector<RecordId>{trip, standUp, lunch, trip, tomorrow}));
  EXPECT_EQ(out[3].day, 20270107u);

  EXPECT_EQ(scheduleEntries(t.s.store, kToday, 1, 2, out, kStoredTimes), 3u);  // the total
  EXPECT_EQ(out.size(), 2u);
}

// A multi-day timed event: at its start time on its first day, sorted by it;
// untimed, "day n of m", on the others (as on the timeline).
TEST(PimToday, MultiDayEventInTheSchedule) {
  Today t;
  const RecordId early = t.event("Early", kToday, 8 * 60);
  const RecordId course = t.event("Course", kToday, 10 * 60, 20270108);
  const RecordId late = t.event("Late", kToday, 12 * 60);
  PVector<WidgetEntry> out;
  scheduleEntries(t.s.store, kToday, 1, 10, out, kStoredTimes);
  ASSERT_EQ(items(out), (std::vector<RecordId>{early, course, late}));
  RowWhen when = widgetWhen(out[1], kToday);
  EXPECT_EQ(when.kind, RowWhen::Kind::Time);
  EXPECT_EQ(when.minute, 10 * 60);

  // Tomorrow it is untimed: first, as day 2 of 3.
  scheduleEntries(t.s.store, 20270107, 1, 10, out, kStoredTimes);
  ASSERT_EQ(out.size(), 1u);
  when = widgetWhen(out[0], 20270107);
  EXPECT_EQ(when.kind, RowWhen::Kind::DayOf);
  EXPECT_EQ(when.dayIndex, 1);
  EXPECT_EQ(when.dayCount, 3);
  EXPECT_EQ(widgetMark(out[0], 20270107), RowMark::Event);
}

// "N more" counts every due task, not only those kept (at most 12).
TEST(PimToday, DueTaskTotalIsReal) {
  Today t;
  for (int i = 0; i < 30; ++i) {
    char title[16];
    std::snprintf(title, sizeof(title), "Task %02d", i);
    t.task(title, i < 10 ? 20270101 : (i < 20 ? 20270110 + i : 0));
  }
  PVector<WidgetEntry> out;
  EXPECT_EQ(dueTaskEntries(t.s.store, kToday, DueTasksShown::AllOpen, 12, out), 30u);
  ASSERT_EQ(out.size(), 12u);
  // The ten overdue, then the two soonest.
  EXPECT_EQ(out[10].date, 20270120u);
  EXPECT_EQ(out[11].date, 20270121u);
  EXPECT_EQ(dueTaskEntries(t.s.store, kToday, DueTasksShown::TodayAndOverdue, 12, out), 10u);
  EXPECT_EQ(dueTaskEntries(t.s.store, kToday, DueTasksShown::Today, 12, out), 0u);

  const WidgetKind widgets[] = {WidgetKind::DueTasks};
  const uint16_t total[] = {30};
  NowLine lines[12];
  ASSERT_EQ(layoutNowBlock(widgets, total, 1, 12, lines), 12u);
  EXPECT_EQ(lines[0].more, 19);
}

// Icons, not words, mark the kinds (owner, 2026-12-11); the right-hand text
// is the time or the date.
TEST(PimToday, RowMarksAndTimes) {
  Today t;
  t.task("Overdue", 20270101);
  t.task("Today", kToday);
  t.task("Later", 20270120);
  t.task("Undated", 0);
  PVector<WidgetEntry> out;
  dueTaskEntries(t.s.store, kToday, DueTasksShown::AllOpen, 12, out);
  ASSERT_EQ(out.size(), 4u);
  EXPECT_EQ(widgetMark(out[0], kToday), RowMark::TaskOverdue);
  EXPECT_EQ(widgetWhen(out[0], kToday).kind, RowWhen::Kind::Date);
  EXPECT_EQ(widgetWhen(out[0], kToday).date, 20270101u);
  EXPECT_EQ(widgetMark(out[1], kToday), RowMark::TaskOpen);
  EXPECT_EQ(widgetWhen(out[1], kToday).kind, RowWhen::Kind::None);
  EXPECT_EQ(widgetMark(out[2], kToday), RowMark::TaskOpen);  // later: open, with its date
  EXPECT_EQ(widgetWhen(out[2], kToday).date, 20270120u);
  EXPECT_EQ(widgetMark(out[3], kToday), RowMark::TaskOpen);
  EXPECT_EQ(widgetWhen(out[3], kToday).kind, RowWhen::Kind::None);

  TimelineRow row;
  row.kind = TimelineRow::Kind::TaskDue;
  row.key.date = kToday;
  row.dueDate = 20270101;
  EXPECT_EQ(timelineMark(row), RowMark::TaskOverdue);
  EXPECT_EQ(timelineWhen(row).date, 20270101u);
  row.dueDate = kToday;
  EXPECT_EQ(timelineMark(row), RowMark::TaskOpen);
  EXPECT_EQ(timelineWhen(row).kind, RowWhen::Kind::None);
  row.kind = TimelineRow::Kind::TaskDone;
  row.key.minute = 20 * 60 + 10;
  EXPECT_EQ(timelineMark(row), RowMark::TaskDone);
  EXPECT_EQ(timelineWhen(row).kind, RowWhen::Kind::Time);
  EXPECT_EQ(timelineWhen(row).minute, 20 * 60 + 10);
  row.kind = TimelineRow::Kind::Note;
  EXPECT_EQ(timelineMark(row), RowMark::Note);
  row.kind = TimelineRow::Kind::Birthday;
  EXPECT_EQ(timelineMark(row), RowMark::Birthday);
  EXPECT_EQ(timelineWhen(row).kind, RowWhen::Kind::None);
  row.kind = TimelineRow::Kind::DayHeader;
  EXPECT_EQ(timelineMark(row), RowMark::None);
  row.kind = TimelineRow::Kind::Event;
  row.key.minute = -1;
  row.dayCount = 3;
  row.dayIndex = 2;
  EXPECT_EQ(timelineWhen(row).kind, RowWhen::Kind::DayOf);
}

TEST(PimToday, DueTasksByMode) {
  Today t;
  const RecordId overdue = t.task("Old", 20270101);
  const RecordId older = t.task("Older", 20261220);
  const RecordId today = t.task("Today", kToday);
  t.task("Done today", kToday, true);
  const RecordId later = t.task("Later", 20270120);
  const RecordId undated = t.task("Someday", 0);

  PVector<WidgetEntry> out;
  dueTaskEntries(t.s.store, kToday, DueTasksShown::Today, 10, out);
  EXPECT_EQ(items(out), (std::vector<RecordId>{today}));

  dueTaskEntries(t.s.store, kToday, DueTasksShown::TodayAndOverdue, 10, out);
  EXPECT_EQ(items(out), (std::vector<RecordId>{older, overdue, today}));
  EXPECT_EQ(out[0].date, 20261220u);  // marked with its due date

  dueTaskEntries(t.s.store, kToday, DueTasksShown::AllOpen, 10, out);
  EXPECT_EQ(items(out), (std::vector<RecordId>{older, overdue, today, later, undated}));
  EXPECT_EQ(out[4].date, 0u);

  dueTaskEntries(t.s.store, kToday, DueTasksShown::AllOpen, 4, out);
  EXPECT_EQ(out.size(), 4u);
}

TEST(PimToday, RecentNotesNewestFirst) {
  Today t;
  const RecordId a = t.create(store_test::withRoles("A", kRoleNote), at(20261201, 9, 0));
  const RecordId b = t.create(store_test::withRoles("B", kRoleNote), at(20261205, 9, 0));
  const RecordId c = t.create(store_test::withRoles("C", kRoleNote), at(20261203, 9, 0));
  t.create(store_test::withRoles("A task", kRoleTask), at(20261210, 9, 0));
  // Editing A makes it the newest.
  Item edited;
  ASSERT_TRUE(t.s.store.getItem(a, edited));
  edited.title = "A2";
  t.device.clock.now = at(20261206, 9, 0);
  ASSERT_TRUE(t.s.store.saveItem(edited));

  PVector<WidgetEntry> out;
  recentNoteEntries(t.s.store, 10, out);
  EXPECT_EQ(items(out), (std::vector<RecordId>{a, b, c}));
  recentNoteEntries(t.s.store, 2, out);
  EXPECT_EQ(items(out), (std::vector<RecordId>{a, b}));
}

TEST(PimToday, BirthdaysThisWeek) {
  Today t;
  Item ann = store_test::withRoles("Ann Lee", kRoleContact);
  ann.birthday = 19900108;  // 8 January
  const RecordId annId = t.create(ann);
  Item bob = store_test::withRoles("Bob Day", kRoleContact);
  bob.anniversary = 106;  // no year
  const RecordId bobId = t.create(bob);
  Item late = store_test::withRoles("Cy Late", kRoleContact);
  late.birthday = 19900120;  // outside the week
  t.create(late);
  t.event("Party", 20270108, 19 * 60);

  PVector<WidgetEntry> out;
  birthdayEntries(t.s.store, kToday, 10, out);
  ASSERT_EQ(items(out), (std::vector<RecordId>{bobId, annId}));
  EXPECT_EQ(out[0].kind, WidgetEntry::Kind::Anniversary);
  EXPECT_EQ(out[1].kind, WidgetEntry::Kind::Birthday);
  EXPECT_EQ(out[1].date, 20270108u);
}

TEST(PimSettings, WidgetRowRoundTrips) {
  // Defaults: date, reading, schedule, due tasks.
  HomeSettings home;
  EXPECT_EQ(home.widgets.shownCount, 4);
  EXPECT_TRUE(widgetShown(home.widgets, WidgetKind::Reading));
  EXPECT_FALSE(widgetShown(home.widgets, WidgetKind::QuickNote));

  // Show quick note, move it to the top, hide the schedule.
  EXPECT_TRUE(showWidget(home.widgets, WidgetKind::QuickNote, true));
  EXPECT_FALSE(showWidget(home.widgets, WidgetKind::QuickNote, true));
  for (int i = 0; i < 4; ++i) EXPECT_TRUE(moveWidget(home.widgets, WidgetKind::QuickNote, -1));
  EXPECT_FALSE(moveWidget(home.widgets, WidgetKind::QuickNote, -1));
  EXPECT_TRUE(showWidget(home.widgets, WidgetKind::Schedule, false));
  EXPECT_FALSE(moveWidget(home.widgets, WidgetKind::Schedule, 1));  // hidden
  home.widgets.scheduleDays = 7;
  home.widgets.dueTasks = DueTasksShown::AllOpen;
  const uint8_t expected[] = {7, 0, 1, 3, 2, 4, 5, 6, 8};
  EXPECT_TRUE(std::equal(expected, expected + kWidgetKinds, home.widgets.order));

  HomeSettings back = decodeHome(encodeHome(home));
  EXPECT_TRUE(sameWidgetSettings(back.widgets, home.widgets));

  // No widgets at all is kept as such.
  HomeSettings empty;
  for (uint8_t id = 0; id < kWidgetKinds; ++id) showWidget(empty.widgets, static_cast<WidgetKind>(id), false);
  EXPECT_EQ(empty.widgets.shownCount, 0);
  back = decodeHome(encodeHome(empty));
  EXPECT_EQ(back.widgets.shownCount, 0);
  EXPECT_TRUE(sameWidgetSettings(back.widgets, empty.widgets));
}

TEST(PimSettings, WidgetFieldsDecodeSafely) {
  const auto field = [](uint16_t tag, std::vector<uint8_t> bytes) {
    RawField f;
    f.tag = tag;
    f.value.assign(bytes.begin(), bytes.end());
    return f;
  };
  // A newer firmware's widget (id 12) is skipped; days and mode out of range
  // keep their defaults.
  PVector<RawField> fields;
  fields.push_back(field(12, {6, 12, 0}));
  fields.push_back(field(13, {8}));
  fields.push_back(field(14, {3}));
  fields.push_back(field(40, {1, 2}));  // unknown: kept
  HomeSettings home = decodeHome(fields);
  EXPECT_EQ(home.widgets.shownCount, 2);
  EXPECT_EQ(home.widgets.order[0], 6);
  EXPECT_EQ(home.widgets.order[1], 0);
  EXPECT_EQ(home.widgets.order[2], 1);  // the hidden ones in id order
  EXPECT_EQ(home.widgets.scheduleDays, 1);
  EXPECT_EQ(home.widgets.dueTasks, DueTasksShown::TodayAndOverdue);
  ASSERT_EQ(home.unknown.size(), 1u);
  EXPECT_EQ(home.unknown[0].tag, 40);

  // The weather widget (id 8) and the headers' weather (tag 15) round-trip.
  fields.clear();
  fields.push_back(field(12, {8, 0}));
  fields.push_back(field(15, {0}));
  home = decodeHome(fields);
  EXPECT_EQ(home.widgets.shownCount, 2);
  EXPECT_EQ(home.widgets.order[0], 8);
  EXPECT_FALSE(home.timeline.weatherHeaders);
  EXPECT_TRUE(home.unknown.empty());
  const HomeSettings back = decodeHome(encodeHome(home));
  EXPECT_TRUE(sameWidgetSettings(back.widgets, home.widgets));
  EXPECT_TRUE(sameTimelineSettings(back.timeline, home.timeline));
  EXPECT_TRUE(HomeSettings{}.timeline.weatherHeaders);

  // A repeated id: the default row.
  fields.clear();
  fields.push_back(field(12, {2, 2}));
  fields.push_back(field(13, {7}));
  fields.push_back(field(14, {2}));
  home = decodeHome(fields);
  EXPECT_TRUE(sameWidgetSettings(home.widgets, [] {
    WidgetSettings w;
    w.scheduleDays = 7;
    w.dueTasks = DueTasksShown::AllOpen;
    return w;
  }()));
}
