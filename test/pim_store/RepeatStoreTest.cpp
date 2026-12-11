// Repeating events and tasks through the store: spec pim-recurrence
// (tasks 6.2-6.4). Rule parsing and expansion are in test/pim_recurrence/.
#include <gtest/gtest.h>

#include <algorithm>
#include <tuple>
#include <vector>

#include "StoreFixture.h"

namespace {

RecordId training(PimStore& store, uint16_t time = 13 * 60) {
  Item event = withRoles("Training", pim::kRoleEvent);
  event.startDate = 20270102;  // a Saturday
  event.startTime = time;
  event.endTime = time + 90;
  event.repeatRule = "FREQ=WEEKLY;BYDAY=SA";
  EXPECT_TRUE(store.createItem(event));
  return event.id;
}

std::vector<uint32_t> datesIn(const pim::PVector<PimStore::Occurrence>& list) {
  std::vector<uint32_t> out;
  for (const auto& o : list) out.push_back(o.date);
  return out;
}

RecordId bins(PimStore& store, uint32_t due, std::optional<uint32_t> lastHandled = std::nullopt) {
  Item task = withRoles("Bins", pim::kRoleTask);
  task.dueDate = due;
  task.repeatRule = "FREQ=WEEKLY;BYDAY=TU";
  task.lastHandled = lastHandled;
  EXPECT_TRUE(store.createItem(task));
  return task.id;
}

}  // namespace

TEST(Repeats, UnsupportedRuleIsRejectedAndItemUnchanged) {
  Device d;
  Device::Session s(d);
  RecordId id = training(s.store);
  Item edit = fetch(s.store, id);
  edit.repeatRule = "FREQ=MONTHLY;BYDAY=-1FR";  // last Friday
  EXPECT_FALSE(s.store.saveItem(edit));
  EXPECT_EQ(s.store.lastError(), pim::ItemError::BadRepeatRule);
  EXPECT_EQ(fetch(s.store, id).repeatRule, "FREQ=WEEKLY;BYDAY=SA");
}

TEST(Repeats, OccurrencesForARangeAndAWeek) {
  Device d;
  RecordId id;
  {
    Device::Session s(d);
    id = training(s.store);
    Item single = withRoles("Dentist", pim::kRoleEvent);
    single.startDate = 20270114;
    single.startTime = 9 * 60;
    ASSERT_TRUE(s.store.createItem(single));
  }
  Device::Session s(d);
  pim::PVector<PimStore::Occurrence> january = s.store.eventOccurrences(20270101, 20270131);
  EXPECT_EQ(datesIn(january), (std::vector<uint32_t>{20270102, 20270109, 20270114, 20270116, 20270123, 20270130}));
  // Spec "Weekly event in a week view".
  pim::PVector<PimStore::Occurrence> week = s.store.eventOccurrences(20270111, 20270117);
  ASSERT_EQ(week.size(), 2u);
  EXPECT_EQ(week[1].item, id);
  EXPECT_EQ(week[1].date, 20270116u);
  EXPECT_EQ(week[1].startTime, 13 * 60);
  EXPECT_TRUE(week[1].repeating);
  EXPECT_EQ(s.store.eventsOn(20270123).size(), 1u);
}

TEST(Repeats, MultiDayRepeatingEventCoversEveryDay) {
  Device d;
  Device::Session s(d);
  Item camp = withRoles("Camp", pim::kRoleEvent);
  camp.allDay = true;
  camp.startDate = 20270130;  // Saturday to Monday, every 4 weeks
  camp.endDate = 20270201;
  camp.repeatRule = "FREQ=WEEKLY;INTERVAL=4";
  ASSERT_TRUE(s.store.createItem(camp));
  for (uint32_t day : {20270130u, 20270131u, 20270201u, 20270227u, 20270301u}) {
    EXPECT_EQ(s.store.eventsOn(day).size(), 1u) << day;
  }
  EXPECT_TRUE(s.store.eventsOn(20270202).empty());
  pim::PVector<PimStore::Occurrence> feb = s.store.eventOccurrences(20270201, 20270201);
  ASSERT_EQ(feb.size(), 1u);
  EXPECT_EQ(feb[0].date, 20270130u);
  EXPECT_EQ(feb[0].endDate, 20270201u);
}

// Spec "Training cancelled once".
TEST(Repeats, TrainingCancelledOnce) {
  Device d;
  RecordId id;
  {
    Device::Session s(d);
    id = training(s.store);
    ASSERT_TRUE(s.store.deleteOccurrence(id, 20270116));
  }
  Device::Session s(d);
  EXPECT_EQ(datesIn(s.store.eventOccurrences(20270101, 20270131)),
            (std::vector<uint32_t>{20270102, 20270109, 20270123, 20270130}));
}

// Spec "Training moved once".
TEST(Repeats, TrainingMovedOnce) {
  Device d;
  RecordId id, moved;
  {
    Device::Session s(d);
    id = training(s.store);
    Item changed;
    ASSERT_TRUE(s.store.occurrenceTemplate(id, 20270116, changed));
    EXPECT_EQ(changed.title, "Training");
    EXPECT_TRUE(changed.repeatRule.empty());
    changed.startTime = 15 * 60;
    changed.endTime = 16 * 60 + 30;
    ASSERT_TRUE(s.store.changeOccurrence(id, 20270116, changed));
    moved = changed.id;
    // Not an occurrence any more, and not a date the series gives.
    Item again;
    ASSERT_TRUE(s.store.occurrenceTemplate(id, 20270116, again));
    EXPECT_FALSE(s.store.changeOccurrence(id, 20270116, again));
    ASSERT_TRUE(s.store.occurrenceTemplate(id, 20270117, again));
    EXPECT_FALSE(s.store.changeOccurrence(id, 20270117, again));
  }
  Device::Session s(d);
  pim::PVector<PimStore::Occurrence> day = s.store.eventOccurrences(20270116, 20270116);
  ASSERT_EQ(day.size(), 1u);
  EXPECT_EQ(day[0].item, moved);
  EXPECT_EQ(day[0].startTime, 15 * 60);
  pim::PVector<PimStore::Occurrence> other = s.store.eventOccurrences(20270123, 20270123);
  ASSERT_EQ(other.size(), 1u);
  EXPECT_EQ(other[0].item, id);
  EXPECT_EQ(other[0].startTime, 13 * 60);
}

// A series moved a day later keeps its changed occurrence in place of the
// moved date, after a restart too.
TEST(Repeats, ShiftedSeriesKeepsItsChangedOccurrence) {
  Device d;
  RecordId id, moved;
  {
    Device::Session s(d);
    id = training(s.store);
    Item changed;
    ASSERT_TRUE(s.store.occurrenceTemplate(id, 20270116, changed));
    changed.startTime = 15 * 60;
    changed.endTime = 16 * 60;
    ASSERT_TRUE(s.store.changeOccurrence(id, 20270116, changed));
    moved = changed.id;
    Item series;
    ASSERT_TRUE(s.store.getItem(id, series));
    series.startDate = 20270103;  // Sundays now
    series.repeatRule = "FREQ=WEEKLY;BYDAY=SU";
    ASSERT_TRUE(s.store.saveItem(series));
    ASSERT_TRUE(s.store.shiftOccurrences(id, [](uint32_t date) { return pim::addDays(date, 1); }));
  }
  Device::Session s(d);
  pim::PVector<PimStore::Occurrence> week = s.store.eventOccurrences(20270116, 20270117);
  ASSERT_EQ(week.size(), 1u);  // the changed one on Saturday; Sunday's is replaced
  EXPECT_EQ(week[0].item, moved);
  EXPECT_EQ(datesIn(s.store.eventOccurrences(20270110, 20270110)), (std::vector<uint32_t>{20270110}));
}

// Spec "Deleting the series".
TEST(Repeats, DeletingTheSeriesDeletesChangedOccurrences) {
  Device d;
  RecordId id, moved;
  {
    Device::Session s(d);
    id = training(s.store);
    Item changed;
    ASSERT_TRUE(s.store.occurrenceTemplate(id, 20270116, changed));
    changed.startTime = 15 * 60;
    changed.endTime.reset();
    ASSERT_TRUE(s.store.changeOccurrence(id, 20270116, changed));
    moved = changed.id;
    ASSERT_TRUE(s.store.deleteItem(id));
  }
  Device::Session s(d);
  EXPECT_EQ(s.store.summary(id), nullptr);
  EXPECT_EQ(s.store.summary(moved), nullptr);
  EXPECT_TRUE(s.store.eventOccurrences(20270101, 20270131).empty());
}

TEST(Repeats, DeletingAChangedOccurrenceKeepsTheDateFree) {
  Device d;
  Device::Session s(d);
  RecordId id = training(s.store);
  Item changed;
  ASSERT_TRUE(s.store.occurrenceTemplate(id, 20270116, changed));
  changed.startTime = 15 * 60;
  changed.endTime.reset();
  ASSERT_TRUE(s.store.changeOccurrence(id, 20270116, changed));
  ASSERT_TRUE(s.store.deleteOccurrence(id, 20270116));
  EXPECT_EQ(s.store.summary(changed.id), nullptr);
  EXPECT_TRUE(s.store.eventOccurrences(20270116, 20270116).empty());
  EXPECT_EQ(s.store.eventOccurrences(20270123, 20270123).size(), 1u);
}

TEST(Repeats, TrashedSeriesHidesItsChangedOccurrences) {
  Device d;
  Device::Session s(d);
  RecordId id = training(s.store);
  Item changed;
  ASSERT_TRUE(s.store.occurrenceTemplate(id, 20270116, changed));
  changed.startTime = 15 * 60;
  changed.endTime.reset();
  ASSERT_TRUE(s.store.changeOccurrence(id, 20270116, changed));
  ASSERT_TRUE(s.store.trashItem(id));
  EXPECT_TRUE(s.store.eventOccurrences(20270101, 20270131).empty());
  ASSERT_TRUE(s.store.restoreItem(id));
  EXPECT_EQ(s.store.eventOccurrences(20270101, 20270131).size(), 5u);
}

// Spec "Next due date after completion".
TEST(RepeatingTasks, NextDueDateAfterCompletion) {
  Device d;
  Device::Session s(d);
  RecordId id = bins(s.store, 20270105);
  PimStore::TaskDue due = s.store.taskDue(id, 20270104);
  EXPECT_EQ(due.missed, 0u);
  EXPECT_EQ(due.next, 20270105u);
  ASSERT_TRUE(s.store.handleTaskOccurrence(id, 20270104, true));
  Device::Session again(d);
  due = again.store.taskDue(id, 20270104);
  EXPECT_EQ(due.missed, 0u);
  EXPECT_EQ(due.next, 20270112u);
  Item item = fetch(again.store, id);
  EXPECT_EQ(item.lastHandled, 20270105u);
  EXPECT_FALSE(item.done);  // a repeating task never becomes done
  EXPECT_FALSE(contains(again.store.tasksDueOn(20270105), id));
  EXPECT_TRUE(contains(again.store.tasksDueOn(20270112), id));
}

// Spec "Three weeks away".
TEST(RepeatingTasks, ThreeWeeksAway) {
  Device d;
  Device::Session s(d);
  RecordId id = bins(s.store, 20261201, 20261229);
  PimStore::TaskDue due = s.store.taskDue(id, 20270121);
  EXPECT_EQ(due.missed, 20270119u);
  EXPECT_EQ(due.next, 20270126u);
}

// Spec "Skipping".
TEST(RepeatingTasks, Skipping) {
  Device d;
  Device::Session s(d);
  RecordId id = bins(s.store, 20261201, 20261229);
  ASSERT_TRUE(s.store.handleTaskOccurrence(id, 20270121, false));
  PimStore::TaskDue due = s.store.taskDue(id, 20270121);
  EXPECT_EQ(due.missed, 0u);
  EXPECT_EQ(due.next, 20270126u);
  EXPECT_FALSE(fetch(s.store, id).completedAt.has_value());
}

TEST(RepeatingTasks, DueOnTodayIsNextNotMissed) {
  Device d;
  Device::Session s(d);
  RecordId id = bins(s.store, 20270105);
  PimStore::TaskDue due = s.store.taskDue(id, 20270112);
  EXPECT_EQ(due.missed, 20270105u);
  EXPECT_EQ(due.next, 20270112u);
}

TEST(Repeats, OnlyDatesTheSeriesGivesCanBeDeleted) {
  Device d;
  Device::Session s(d);
  RecordId id = training(s.store);
  EXPECT_FALSE(s.store.deleteOccurrence(id, 20270117));  // a Sunday
  EXPECT_FALSE(s.store.deleteOccurrence(id, 0));
  EXPECT_FALSE(s.store.deleteOccurrence(id, 20271340));
  EXPECT_TRUE(fetch(s.store, id).excludedDates.empty());
  Item edit = fetch(s.store, id);
  edit.title = "Club training";
  EXPECT_TRUE(s.store.saveItem(edit));
}

TEST(Repeats, OccurrencesCarryTheirSeriesAndEndTime) {
  Device d;
  Device::Session s(d);
  RecordId id = training(s.store);
  Item changed;
  ASSERT_TRUE(s.store.occurrenceTemplate(id, 20270116, changed));
  changed.startTime = 15 * 60;
  changed.endTime = 16 * 60;
  pim::addRole(changed, pim::kRoleTask);  // dropped: a changed occurrence is only an event
  changed.dueDate = 20270116;
  ASSERT_TRUE(s.store.changeOccurrence(id, 20270116, changed));
  EXPECT_FALSE(s.store.summary(changed.id)->has(pim::kRoleTask));
  pim::PVector<PimStore::Occurrence> two = s.store.eventOccurrences(20270109, 20270116);
  ASSERT_EQ(two.size(), 2u);
  EXPECT_EQ(two[0].series, id);
  EXPECT_EQ(two[0].endTime, 13 * 60 + 90);
  EXPECT_EQ(two[1].item, changed.id);
  EXPECT_EQ(two[1].series, id);
  EXPECT_FALSE(two[1].repeating);
  EXPECT_EQ(two[1].endTime, 16 * 60);
}

TEST(RepeatingTasks, AllRepeatingTasksInOneQuery) {
  Device d;
  Device::Session s(d);
  RecordId a = bins(s.store, 20261201, 20261229);
  RecordId b = bins(s.store, 20270105);
  Item single = withRoles("Once", pim::kRoleTask);
  single.dueDate = 20270121;
  ASSERT_TRUE(s.store.createItem(single));
  pim::PVector<PimStore::RepeatingTask> all = s.store.repeatingTasksDue(20270121);
  ASSERT_EQ(all.size(), 2u);
  for (const auto& t : all) {
    EXPECT_TRUE(t.task == a || t.task == b);
    EXPECT_EQ(t.due.missed, 20270119u);
    EXPECT_EQ(t.due.next, 20270126u);
  }
}

// The calendar's due tasks for a range: single dates, done or not; each
// repeating date after the last one handled, but only the latest missed one
// before today; undone tasks, floating or not, carried to today.
TEST(Repeats, TasksDueBetween) {
  Device d;
  Device::Session s(d);
  const RecordId weekly = bins(s.store, 20270105, 20270112);  // Tuesdays; the 12th handled
  Item once = withRoles("Once", pim::kRoleTask);
  once.dueDate = 20270115;
  once.done = true;
  ASSERT_TRUE(s.store.createItem(once));
  Item outside = withRoles("Later", pim::kRoleTask);
  outside.dueDate = 20270301;
  ASSERT_TRUE(s.store.createItem(outside));
  Item floating = withRoles("Call", pim::kRoleTask);
  floating.dueDate = 20270104;
  floating.floating = true;
  ASSERT_TRUE(s.store.createItem(floating));
  Item finished = withRoles("Posted", pim::kRoleTask);
  finished.dueDate = 20270104;
  finished.floating = true;
  finished.done = true;
  ASSERT_TRUE(s.store.createItem(finished));
  Item late = withRoles("Late", pim::kRoleTask);
  late.dueDate = 20270110;
  ASSERT_TRUE(s.store.createItem(late));
  Item paid = withRoles("Paid", pim::kRoleTask);
  paid.dueDate = 20270111;
  paid.done = true;
  ASSERT_TRUE(s.store.createItem(paid));

  // {task, due date, shown on}
  using Row = std::tuple<RecordId, uint32_t, uint32_t>;
  const auto rows = [&](uint32_t today) {
    std::vector<Row> got;
    for (const PimStore::DueTask& t : s.store.tasksDueBetween(20270101, 20270131, today)) {
      EXPECT_EQ(t.repeating, t.task == weekly);
      got.push_back({t.task, t.date, t.shownOn});
    }
    std::sort(got.begin(), got.end(), [](const Row& a, const Row& b) {
      if (std::get<2>(a) != std::get<2>(b)) return std::get<2>(a) < std::get<2>(b);
      return std::get<0>(a) < std::get<0>(b);
    });
    return got;
  };
  const auto sorted = [](std::vector<Row> want) {
    std::sort(want.begin(), want.end(), [](const Row& a, const Row& b) {
      if (std::get<2>(a) != std::get<2>(b)) return std::get<2>(a) < std::get<2>(b);
      return std::get<0>(a) < std::get<0>(b);
    });
    return want;
  };
  // No today: every date after the last handled one, nothing carried.
  EXPECT_EQ(rows(0), sorted({{floating.id, 20270104, 20270104},
                             {finished.id, 20270104, 20270104},
                             {late.id, 20270110, 20270110},
                             {paid.id, 20270111, 20270111},
                             {once.id, 20270115, 20270115},
                             {weekly, 20270119, 20270119},
                             {weekly, 20270126, 20270126}}));
  // Today the 28th: the 19th and 26th were missed and only the 26th counts;
  // the undone tasks are also on today, floating or not; done ones aren't.
  EXPECT_EQ(rows(20270128), sorted({{floating.id, 20270104, 20270104},
                                    {finished.id, 20270104, 20270104},
                                    {late.id, 20270110, 20270110},
                                    {paid.id, 20270111, 20270111},
                                    {once.id, 20270115, 20270115},
                                    {weekly, 20270126, 20270126},
                                    {floating.id, 20270104, 20270128},
                                    {late.id, 20270110, 20270128}}));
  EXPECT_TRUE(s.store.tasksDueBetween(20270131, 20270101, 0).empty());
}

// Contacts' birthdays and anniversaries are in the summary as month and day.
TEST(Summary, BirthdaysAsMonthAndDay) {
  Device d;
  Device::Session s(d);
  Item bob = withRoles("Bob Smith", pim::kRoleContact);
  bob.birthday = 314;  // 14 March, no year
  bob.anniversary = 20100620;
  ASSERT_TRUE(s.store.createItem(bob));
  EXPECT_EQ(s.store.summary(bob.id)->birthday, 314);
  EXPECT_EQ(s.store.summary(bob.id)->anniversary, 620);
}

// The save hook sees the series as a changed occurrence's earlier version.
TEST(Repeats, ChangedOccurrenceHookSeesTheSeries) {
  Device d;
  Device::Session s(d);
  const RecordId id = training(s.store);
  std::string before = "unset";
  s.store.setSaveHooks([&before](const Item* was, const Item&) { before = was ? was->title.c_str() : "-"; },
                       [](const pim::PString&, const pim::PString&) {});
  Item changed;
  ASSERT_TRUE(s.store.occurrenceTemplate(id, 20270116, changed));
  changed.startTime = 15 * 60;
  changed.endTime = 16 * 60;
  ASSERT_TRUE(s.store.changeOccurrence(id, 20270116, changed));
  EXPECT_EQ(before, "Training");
}
