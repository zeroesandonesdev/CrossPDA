#include <PimCalendar.h>
#include <gtest/gtest.h>

#include <vector>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

// Events keep their stored times: no zone table.
const FixedOffsetTime kStoredClock;
const EventTimes kStoredTimes(kStoredClock, nullptr);

std::vector<CalendarEntry> on(const CalendarDataSource& source, uint32_t date) {
  size_t count = 0;
  const CalendarEntry* e = source.entries(date, count);
  return std::vector<CalendarEntry>(e, e + count);
}

}  // namespace

// Spec pim-item-screens "Calendar action bar" (Next week), "Week grid" (Week number).
TEST(PimCalendar, RegistryRangesAndSteps) {
  ASSERT_EQ(calendarViewCount(), 4u);
  EXPECT_EQ(calendarViewAt(0).id(), CalendarViewId::Day);
  EXPECT_EQ(calendarViewAt(3).id(), CalendarViewId::Month);
  EXPECT_EQ(calendarView(CalendarViewId::WeekBoxes).id(), CalendarViewId::WeekBoxes);

  const CalendarView& day = calendarView(CalendarViewId::Day);
  EXPECT_EQ(day.range(20261206, Weekday::Monday).first, 20261206u);
  EXPECT_EQ(day.step(20261231, 1), 20270101u);

  const CalendarView& week = calendarView(CalendarViewId::WeekGrid);
  const DateRange w = week.range(20261209, Weekday::Monday);  // a Wednesday
  EXPECT_EQ(w.first, 20261207u);
  EXPECT_EQ(w.last, 20261213u);
  EXPECT_EQ(weekNumber(w.first), 50);
  EXPECT_EQ(weekNumber(week.range(week.step(20261209, 1), Weekday::Monday).first), 51);
  EXPECT_EQ(week.range(20261209, Weekday::Sunday).first, 20261206u);

  const CalendarView& month = calendarView(CalendarViewId::Month);
  const DateRange m = month.range(20261206, Weekday::Monday);
  EXPECT_EQ(m.first, 20261130u);                  // the week holding 1 December
  EXPECT_EQ(m.last, 20270103u);                   // the week holding 31 December
  EXPECT_EQ(month.step(20260131, 1), 20260228u);  // the day is kept where it can be
  EXPECT_EQ(month.step(20260115, -1), 20251215u);
}

TEST(PimCalendar, WeekNumbersAtYearEnds) {
  EXPECT_EQ(weekNumber(20251229), 1);   // week 1 of 2026 starts in 2025
  EXPECT_EQ(weekNumber(20201228), 53);  // 2020 has 53 weeks
  EXPECT_EQ(weekNumber(20210104), 1);
  // Weeks starting Sunday take the number of their Wednesday's ISO week.
  EXPECT_EQ(weekNumber(20201227), 53);  // Wed 30 Dec 2020
  EXPECT_EQ(weekNumber(20210103), 1);   // Wed 6 Jan 2021
}

// Spec "Multi-day event", "Birthday in the day view", "No tasks among the
// events", "Tasks of the day".
TEST(PimCalendar, DayEntriesInOrder) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item holiday = store_test::withRoles("Holiday", kRoleEvent);
  holiday.startDate = 20270801;
  holiday.endDate = 20270808;
  holiday.allDay = true;
  Item meeting = store_test::withRoles("Meeting", kRoleEvent);
  meeting.startDate = 20270803;
  meeting.startTime = 14 * 60;
  meeting.endTime = 15 * 60;
  Item early = store_test::withRoles("Early", kRoleEvent);
  early.startDate = 20270803;
  early.startTime = 6 * 60 + 30;
  early.endTime = 7 * 60;
  Item todo = store_test::withRoles("Call plumber", kRoleTask);
  todo.dueDate = 20270802;  // Monday
  todo.floating = true;
  Item invoice = store_test::withRoles("Pay invoice", kRoleTask);
  invoice.dueDate = 20270801;  // not floating: carried all the same
  Item today = store_test::withRoles("Archive", kRoleTask);
  today.dueDate = 20270803;
  Item both = store_test::withRoles("Dentist", kRoleTask | kRoleEvent);
  both.dueDate = 20270803;
  both.startDate = 20270803;
  both.startTime = 9 * 60;
  both.endTime = 10 * 60;
  Item bob = store_test::withRoles("Bob Smith", kRoleContact);
  bob.birthday = 803;
  bob.body = "Likes cake";
  for (Item* item : {&holiday, &meeting, &early, &todo, &invoice, &today, &both, &bob}) {
    ASSERT_TRUE(s.store.createItem(*item));
  }

  CalendarDataSource source;
  source.build(s.store, DateRange{20270803, 20270803}, 20270803, CalendarMode::Events, kStoredTimes);
  std::vector<CalendarEntry> day = on(source, 20270803);
  ASSERT_EQ(day.size(), 5u);           // no tasks
  EXPECT_EQ(day[0].item, holiday.id);  // untimed: events, then birthdays
  EXPECT_FALSE(day[0].timed());
  EXPECT_EQ(day[1].kind, CalendarEntry::Kind::Birthday);
  EXPECT_TRUE(day[1].marked);        // Bob's card has a body
  EXPECT_EQ(day[2].item, early.id);  // then timed events by start
  EXPECT_EQ(day[3].item, both.id);   // a task and event shows as an event
  EXPECT_EQ(day[3].kind, CalendarEntry::Kind::Event);
  EXPECT_EQ(day[4].item, meeting.id);
  EXPECT_EQ(day[4].startTime, 14 * 60);

  source.build(s.store, DateRange{20270803, 20270803}, 20270803, CalendarMode::Tasks, kStoredTimes);
  day = on(source, 20270803);
  ASSERT_EQ(day.size(), 4u);  // carried first, the oldest first; then the day's tasks, by title
  EXPECT_EQ(day[0].item, invoice.id);
  EXPECT_TRUE(day[0].carried);
  EXPECT_EQ(day[0].date, 20270801u);  // marked with its own date
  EXPECT_EQ(day[1].item, todo.id);
  EXPECT_TRUE(day[1].carried);
  EXPECT_EQ(day[2].item, today.id);
  EXPECT_EQ(day[3].item, both.id);
  EXPECT_EQ(day[3].kind, CalendarEntry::Kind::Task);

  // Carried only to today, not to the days between (D22, D36).
  source.build(s.store, DateRange{20270801, 20270804}, 20270804, CalendarMode::Tasks, kStoredTimes);
  EXPECT_EQ(on(source, 20270801).size(), 1u);  // the invoice on its date
  EXPECT_EQ(on(source, 20270802).size(), 1u);  // the to-do on its date
  EXPECT_EQ(on(source, 20270803).size(), 2u);  // Archive and Dentist; nothing carried
  ASSERT_EQ(on(source, 20270804).size(), 4u);  // everything undone, carried
  for (const CalendarEntry& e : on(source, 20270804)) EXPECT_TRUE(e.carried);
}

// A timed event over two days keeps its times but is untimed on each day;
// plain and repeating tasks; a done floating task isn't carried.
TEST(PimCalendar, TasksAndLongEvents) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item overnight = store_test::withRoles("Night shift", kRoleEvent);
  overnight.startDate = 20270802;
  overnight.endDate = 20270803;
  overnight.startTime = 22 * 60;
  overnight.endTime = 2 * 60;
  Item report = store_test::withRoles("Report", kRoleTask);
  report.dueDate = 20270803;
  report.done = true;
  Item bins = store_test::withRoles("Bins", kRoleTask);
  bins.dueDate = 20270803;  // Tuesdays
  bins.repeatRule = "FREQ=WEEKLY;BYDAY=TU";
  bins.done = true;  // a repeating task's dates are never shown done
  Item posted = store_test::withRoles("Posted", kRoleTask);
  posted.dueDate = 20270802;
  posted.floating = true;
  posted.done = true;
  Item anna = store_test::withRoles("Anna", kRoleContact);
  anna.anniversary = 20100803;
  for (Item* item : {&overnight, &report, &bins, &posted, &anna}) ASSERT_TRUE(s.store.createItem(*item));

  CalendarDataSource source;
  source.build(s.store, DateRange{20270802, 20270803}, 20270803, CalendarMode::Events, kStoredTimes);
  std::vector<CalendarEntry> day = on(source, 20270803);
  ASSERT_EQ(day.size(), 2u);
  EXPECT_EQ(day[0].item, overnight.id);
  EXPECT_FALSE(day[0].timed());
  EXPECT_EQ(day[0].startTime, 22 * 60);
  EXPECT_EQ(day[1].kind, CalendarEntry::Kind::Anniversary);

  source.build(s.store, DateRange{20270802, 20270803}, 20270803, CalendarMode::Tasks, kStoredTimes);
  day = on(source, 20270803);
  ASSERT_EQ(day.size(), 2u);        // the done floating task isn't carried
  EXPECT_EQ(day[0].item, bins.id);  // tasks by title
  EXPECT_TRUE(day[0].repeating);
  EXPECT_FALSE(day[0].done);
  EXPECT_EQ(day[1].item, report.id);
  EXPECT_TRUE(day[1].done);
}

TEST(PimCalendar, RangeAndRepeats) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item training = store_test::withRoles("Training", kRoleEvent);
  training.startDate = 20270102;  // Saturdays
  training.startTime = 13 * 60;
  training.endTime = 14 * 60;
  training.repeatRule = "FREQ=WEEKLY;BYDAY=SA";
  Item leap = store_test::withRoles("Leap", kRoleContact);
  leap.birthday = 229;
  ASSERT_TRUE(s.store.createItem(training));
  ASSERT_TRUE(s.store.createItem(leap));

  CalendarDataSource source;
  source.build(s.store, calendarView(CalendarViewId::Month).range(20270201, Weekday::Monday), 0, CalendarMode::Events,
               kStoredTimes);
  EXPECT_EQ(source.range().first, 20270201u);
  EXPECT_EQ(on(source, 20270206).size(), 1u);
  EXPECT_TRUE(on(source, 20270206)[0].repeating);
  ASSERT_EQ(on(source, 20270228).size(), 1u);  // 29 February in a common year
  EXPECT_EQ(on(source, 20270228)[0].kind, CalendarEntry::Kind::Birthday);
  EXPECT_TRUE(on(source, 20270301).empty());
  EXPECT_TRUE(on(source, 20270401).empty());  // outside the range

  // At most six weeks are built.
  source.build(s.store, DateRange{20270101, 20271231}, 0, CalendarMode::Events, kStoredTimes);
  EXPECT_EQ(source.range().last, 20270211u);
}

// The Calendar shows every notebook (spec "Calendar shows events or
// tasks"); firstOf() finds a day's first entry.
TEST(PimCalendar, EveryNotebookAndFirstOf) {
  store_test::Device device;
  store_test::Device::Session s(device);
  RecordId garden{};
  RecordId work{};
  ASSERT_TRUE(s.store.createNotebook("Garden", RecordId{}, garden));
  ASSERT_TRUE(s.store.createNotebook("Work", RecordId{}, work));
  const auto add = [&](const char* title, const RecordId& notebook, uint32_t date) {
    Item e = store_test::withRoles(title, kRoleEvent);
    e.notebook = notebook;
    e.startDate = date;
    e.allDay = true;
    ASSERT_TRUE(s.store.createItem(e));
  };
  add("Mow", garden, 20261208);
  add("Meeting", work, 20261209);

  CalendarDataSource source;
  source.build(s.store, DateRange{20261207, 20261213}, 0, CalendarMode::Events, kStoredTimes);
  EXPECT_EQ(source.entryCount(), 2u);
  EXPECT_EQ(source.firstOf(20261209), 1u);
  EXPECT_EQ(source.firstOf(20261207), 0u);
  EXPECT_EQ(source.firstOf(20261214), 2u);  // outside: the end
}
