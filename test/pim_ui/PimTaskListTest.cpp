#include <PimList.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

RecordId task(PimStore& store, const char* title, uint8_t priority = 1, uint32_t due = 0, bool done = false) {
  Item item = store_test::withRoles(title, kRoleTask);
  item.priority = priority;
  if (due != 0) item.dueDate = due;
  item.done = done;
  EXPECT_TRUE(store.createItem(item));
  return item.id;
}

const char* titleOf(const PimStore& store, const TaskRow& row) { return store.summary(row.id)->title.c_str(); }

}  // namespace

// Spec pim-item-screens "Parent progress"; subtasks nest as on the detail screen.
TEST(PimTaskList, SubtasksTwoLevelsDeepWithProgress) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId fence = task(s.store, "Fix fence");
  const RecordId posts = task(s.store, "Buy posts");
  const RecordId quote = task(s.store, "Get quote");
  const RecordId deeper = task(s.store, "Ring yard");
  const RecordId paint = task(s.store, "Paint", 1, 0, true);
  const RecordId nails = task(s.store, "Nails");
  ASSERT_TRUE(s.store.addSubtask(fence, posts, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(fence, paint, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(fence, nails, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(posts, quote, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(quote, deeper, RecordId{}));

  PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::Priority, 20270101);
  ASSERT_EQ(rows.size(), 5u);  // "Ring yard" is a third level: reached by opening "Get quote"
  EXPECT_STREQ(titleOf(s.store, rows[0]), "Fix fence");
  EXPECT_EQ(rows[0].depth, 0);
  EXPECT_EQ(rows[0].progress.subtasks, 3u);
  EXPECT_EQ(rows[0].progress.done, 1u);
  EXPECT_STREQ(titleOf(s.store, rows[1]), "Buy posts");
  EXPECT_EQ(rows[1].depth, 1);
  EXPECT_STREQ(titleOf(s.store, rows[2]), "Get quote");
  EXPECT_EQ(rows[2].depth, 2);
  EXPECT_STREQ(titleOf(s.store, rows[3]), "Paint");
  EXPECT_STREQ(titleOf(s.store, rows[4]), "Nails");

  rows = taskRows(s.store, RecordId{}, TaskShow::Open, TaskSort::Priority, 20270101);
  ASSERT_EQ(rows.size(), 4u);  // the done "Paint" is left out
  EXPECT_STREQ(titleOf(s.store, rows[3]), "Nails");
  EXPECT_EQ(rows[0].progress.done, 1u);  // progress still counts it
}

TEST(PimTaskList, SortsByPriorityOrDueDate) {
  store_test::Device device;
  store_test::Device::Session s(device);
  task(s.store, "Low soon", 3, 20270105);
  task(s.store, "High later", 1, 20270120);
  task(s.store, "High no date", 1);
  task(s.store, "Mid sooner", 2, 20270103);

  PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::Priority, 20270101);
  ASSERT_EQ(rows.size(), 4u);
  EXPECT_STREQ(titleOf(s.store, rows[0]), "High later");  // a date before none
  EXPECT_STREQ(titleOf(s.store, rows[1]), "High no date");
  EXPECT_STREQ(titleOf(s.store, rows[2]), "Mid sooner");
  EXPECT_STREQ(titleOf(s.store, rows[3]), "Low soon");

  rows = taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::DueDate, 20270101);
  EXPECT_STREQ(titleOf(s.store, rows[0]), "Mid sooner");
  EXPECT_STREQ(titleOf(s.store, rows[1]), "Low soon");
  EXPECT_STREQ(titleOf(s.store, rows[2]), "High later");
  EXPECT_STREQ(titleOf(s.store, rows[3]), "High no date");  // no date last
  EXPECT_EQ(rows[0].due, 20270103u);
}

// Spec pim-item-screens "Away for three weeks".
TEST(PimTaskList, RepeatingTaskShowsLatestMissedAndNext) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item bins = store_test::withRoles("Bins", kRoleTask);
  bins.dueDate = 20261229;  // Tuesdays
  bins.repeatRule = "FREQ=WEEKLY;BYDAY=TU";
  ASSERT_TRUE(s.store.createItem(bins));

  PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::Open, TaskSort::DueDate, 20270121);
  ASSERT_EQ(rows.size(), 2u);
  EXPECT_TRUE(rows[0].missed);
  EXPECT_EQ(rows[0].due, 20270119u);
  EXPECT_FALSE(rows[1].missed);
  EXPECT_TRUE(rows[1].waitsMissed);
  EXPECT_EQ(rows[1].due, 20270126u);

  ASSERT_TRUE(s.store.handleTaskOccurrence(bins.id, 20270121, true));
  rows = taskRows(s.store, RecordId{}, TaskShow::Open, TaskSort::DueDate, 20270121);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_FALSE(rows[0].waitsMissed);
  EXPECT_EQ(rows[0].due, 20270126u);
}

TEST(PimTaskList, TasksInNoNotebookAndOrphanedSubtasks) {
  store_test::Device device;
  store_test::Device::Session s(device);
  RecordId home;
  RecordId work;
  ASSERT_TRUE(s.store.createNotebook("Home", RecordId{}, home));
  ASSERT_TRUE(s.store.createNotebook("Work", RecordId{}, work));
  Item parent = store_test::withRoles("Parent", kRoleTask);
  parent.notebook = home;
  Item child = store_test::withRoles("Child", kRoleTask);
  child.notebook = work;
  ASSERT_TRUE(s.store.createItem(parent));
  ASSERT_TRUE(s.store.createItem(child));
  ASSERT_TRUE(s.store.addSubtask(parent.id, child.id, RecordId{}));

  // Tasks are in no notebook (tasks-without-notebooks D1): the notebooks
  // given are ignored, and each notebook's list has them.
  EXPECT_TRUE(isZeroId(s.store.summary(parent.id)->notebook));
  for (const RecordId& root : {RecordId{}, home, work}) {
    const PVector<TaskRow> rows = taskRows(s.store, root, TaskShow::All, TaskSort::Priority, 20270101);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].id, parent.id);
    EXPECT_EQ(rows[1].depth, 1);  // a subtask shows under its parent
  }
  PVector<TaskRow> rows;

  Item stored;
  ASSERT_TRUE(s.store.getItem(parent.id, stored));
  stored.done = true;
  ASSERT_TRUE(s.store.saveItem(stored));
  rows = taskRows(s.store, RecordId{}, TaskShow::Open, TaskSort::Priority, 20270101);
  ASSERT_EQ(rows.size(), 1u);  // an open subtask of a done parent stays in sight
  EXPECT_EQ(rows[0].id, child.id);
}

// tasks-without-notebooks D6: the Tasks list (zero root) lists a task and
// event, its subtask, and a task older firmware left in a notebook.
TEST(PimTaskList, ListsTasksInNoNotebook) {
  store_test::Device device;
  store_test::Device::Session s(device);
  RecordId old;
  ASSERT_TRUE(s.store.createNotebook("Old", RecordId{}, old));
  Item timed = store_test::withRoles("Fix fence", kRoleTask | kRoleEvent);
  timed.startDate = 20270102;
  timed.startTime = 600;
  ASSERT_TRUE(s.store.createItem(timed));
  Item sub = store_test::withRoles("Buy posts", kRoleTask);
  ASSERT_TRUE(s.store.createItem(sub));
  ASSERT_TRUE(s.store.addSubtask(timed.id, sub.id, RecordId{}));
  Item stale = store_test::withRoles("Paint shed", kRoleTask);
  stale.notebook = old;
  store_test::writeAsReceived(s.store, device.random, device.clock.now, stale);
  ASSERT_TRUE(s.store.deleteNotebook(old));  // its tag 6 now names no notebook
  const PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::Priority, 20270101);
  ASSERT_EQ(rows.size(), 3u);
  EXPECT_EQ(rows[0].id, timed.id);
  EXPECT_EQ(rows[1].id, sub.id);
  EXPECT_EQ(rows[1].depth, 1);
  EXPECT_EQ(rows[2].id, stale.id);
}

// Spec pim-item-screens "Last subtask done".
TEST(PimTaskList, LastOpenSubtask) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId fence = task(s.store, "Fix fence");
  const RecordId a = task(s.store, "A", 1, 0, true);
  const RecordId b = task(s.store, "B");
  const RecordId c = task(s.store, "C");
  ASSERT_TRUE(s.store.addSubtask(fence, a, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(fence, b, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(fence, c, RecordId{}));
  EXPECT_FALSE(lastOpenSubtask(s.store, b));  // c is still open
  Item item;
  ASSERT_TRUE(s.store.getItem(c, item));
  item.done = true;
  ASSERT_TRUE(s.store.saveItem(item));
  EXPECT_TRUE(lastOpenSubtask(s.store, b));
  EXPECT_FALSE(lastOpenSubtask(s.store, fence));  // no parent
}

TEST(PimTaskList, RepeatingTaskWithUnknownDate) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item bins = store_test::withRoles("Bins", kRoleTask);
  bins.dueDate = 20261229;
  bins.repeatRule = "FREQ=WEEKLY;BYDAY=TU";
  ASSERT_TRUE(s.store.createItem(bins));
  const PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::Open, TaskSort::DueDate, 0);
  ASSERT_EQ(rows.size(), 1u);  // still listed, as open, with no date
  EXPECT_TRUE(rows[0].dateUnknown);
  EXPECT_FALSE(rows[0].done);
  EXPECT_EQ(rows[0].due, 0u);
}

// Spec pim-item-screens "Nested step".
TEST(PimTaskList, DetailShowsTwoLevelsOfSubtasks) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId fence = task(s.store, "Fix fence");
  const RecordId posts = task(s.store, "Buy posts");
  const RecordId quote = task(s.store, "Get quote");
  const RecordId yard = task(s.store, "Ring yard");
  const RecordId paint = task(s.store, "Paint", 1, 0, true);
  ASSERT_TRUE(s.store.addSubtask(fence, posts, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(fence, paint, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(posts, quote, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(quote, yard, RecordId{}));
  const PVector<TaskRow> rows = subtaskRows(s.store, fence, 20270101);
  ASSERT_EQ(rows.size(), 3u);  // "Ring yard" is reached by opening "Get quote"
  EXPECT_EQ(rows[0].id, posts);
  EXPECT_EQ(rows[0].depth, 1);
  EXPECT_EQ(rows[1].id, quote);
  EXPECT_EQ(rows[1].depth, 2);
  EXPECT_EQ(rows[2].id, paint);  // done subtasks are shown
  EXPECT_TRUE(rows[2].done);
  EXPECT_TRUE(taskTickable(rows[2]));
  TaskRow waiting;
  waiting.repeating = true;
  waiting.waitsMissed = true;
  EXPECT_FALSE(taskTickable(waiting));
}

// Owner 2026-12-18: Completed mirrors Open, so a done subtask of an open
// task is listed at the top level and an open subtask of a done task is not.
TEST(PimTaskList, CompletedMirrorsOpen) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId fence = task(s.store, "Fix fence");
  const RecordId paint = task(s.store, "Paint", 1, 0, true);
  const RecordId shed = task(s.store, "Shed", 2, 0, true);
  const RecordId roof = task(s.store, "Roof", 2, 0, true);
  const RecordId door = task(s.store, "Door", 2);
  ASSERT_TRUE(s.store.addSubtask(fence, paint, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(shed, roof, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(shed, door, RecordId{}));

  const PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::Completed, TaskSort::Priority, 20270101);
  ASSERT_EQ(rows.size(), 3u);
  EXPECT_STREQ(titleOf(s.store, rows[0]), "Paint");
  EXPECT_EQ(rows[0].depth, 0);
  EXPECT_STREQ(titleOf(s.store, rows[1]), "Shed");
  EXPECT_STREQ(titleOf(s.store, rows[2]), "Roof");
  EXPECT_EQ(rows[2].depth, 1);
}

TEST(PimTaskList, DueRangeBounds) {
  EXPECT_TRUE(dueInRange(0, TaskRange::Last30Days, 20270115));  // no due date: always kept
  EXPECT_TRUE(dueInRange(20261216, TaskRange::Last30Days, 20270115));
  EXPECT_FALSE(dueInRange(20261215, TaskRange::Last30Days, 20270115));
  EXPECT_TRUE(dueInRange(20270115, TaskRange::Last30Days, 20270115));
  EXPECT_FALSE(dueInRange(20270116, TaskRange::Last30Days, 20270115));
  EXPECT_TRUE(dueInRange(20270115, TaskRange::Next30Days, 20270115));
  EXPECT_TRUE(dueInRange(20270214, TaskRange::Next30Days, 20270115));
  EXPECT_FALSE(dueInRange(20270215, TaskRange::Next30Days, 20270115));
  EXPECT_FALSE(dueInRange(20270114, TaskRange::Next30Days, 20270115));
  EXPECT_TRUE(dueInRange(20200101, TaskRange::Next30Days, 0));  // today unknown: Any
  EXPECT_TRUE(dueInRange(20200101, TaskRange::Any, 20270115));
}

// Owner 2026-12-18: rows due outside the range go, undated tasks stay, and
// a subtask whose parent is left out moves to the top level.
TEST(PimTaskList, DateRangeKeepsUndated) {
  store_test::Device device;
  store_test::Device::Session s(device);
  task(s.store, "Old", 1, 20261101);
  task(s.store, "Last week", 1, 20270108);
  task(s.store, "Soon", 1, 20270120);
  task(s.store, "Undated", 2);
  const RecordId later = task(s.store, "Later", 1, 20270401);
  const RecordId part = task(s.store, "Part", 1, 20270118);
  ASSERT_TRUE(s.store.addSubtask(later, part, RecordId{}));

  PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::DueDate, 20270115, CategoryFilter{},
                                   TaskRange::Next30Days);
  ASSERT_EQ(rows.size(), 3u);
  EXPECT_STREQ(titleOf(s.store, rows[0]), "Part");
  EXPECT_EQ(rows[0].depth, 0);
  EXPECT_STREQ(titleOf(s.store, rows[1]), "Soon");
  EXPECT_STREQ(titleOf(s.store, rows[2]), "Undated");

  rows = taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::DueDate, 20270115, CategoryFilter{},
                  TaskRange::Last30Days);
  ASSERT_EQ(rows.size(), 2u);
  EXPECT_STREQ(titleOf(s.store, rows[0]), "Last week");
  EXPECT_STREQ(titleOf(s.store, rows[1]), "Undated");
}

// A repeating task keeps only the rows (missed, next) inside the range.
TEST(PimTaskList, DateRangeOnRepeatingRows) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item bins = store_test::withRoles("Bins", kRoleTask);
  bins.dueDate = 20261229;  // Tuesdays
  bins.repeatRule = "FREQ=WEEKLY;BYDAY=TU";
  ASSERT_TRUE(s.store.createItem(bins));

  PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::Open, TaskSort::DueDate, 20270121, CategoryFilter{},
                                   TaskRange::Last30Days);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_TRUE(rows[0].missed);
  // The next row waits on the missed one, so both are shown.
  rows = taskRows(s.store, RecordId{}, TaskShow::Open, TaskSort::DueDate, 20270121, CategoryFilter{},
                  TaskRange::Next30Days);
  ASSERT_EQ(rows.size(), 2u);
  EXPECT_TRUE(rows[0].missed);
  EXPECT_EQ(rows[0].due, 20270119u);
  EXPECT_EQ(rows[1].due, 20270126u);
  EXPECT_TRUE(rows[1].waitsMissed);
}

TEST(PimTaskList, CompletedWithRange) {
  store_test::Device device;
  store_test::Device::Session s(device);
  task(s.store, "Paint", 1, 20270108, true);
  task(s.store, "Old paint", 1, 20261101, true);
  task(s.store, "Tidy", 2, 0, true);
  task(s.store, "Bins", 1, 20270110);

  const PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::Completed, TaskSort::DueDate, 20270115,
                                         CategoryFilter{}, TaskRange::Last30Days);
  ASSERT_EQ(rows.size(), 2u);
  EXPECT_STREQ(titleOf(s.store, rows[0]), "Paint");
  EXPECT_STREQ(titleOf(s.store, rows[1]), "Tidy");
}

// A repeating task is completed only when its rule has ended; with today
// unknown its dates can't be worked out, so it counts as open.
TEST(PimTaskList, CompletedRepeatingTask) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item once = store_test::withRoles("Once", kRoleTask);
  once.dueDate = 20261201;
  once.repeatRule = "FREQ=DAILY;UNTIL=20261201";  // one day only
  ASSERT_TRUE(s.store.createItem(once));
  Item bins = store_test::withRoles("Bins", kRoleTask);
  bins.dueDate = 20261229;
  bins.repeatRule = "FREQ=WEEKLY;BYDAY=TU";
  ASSERT_TRUE(s.store.createItem(bins));
  ASSERT_TRUE(s.store.handleTaskOccurrence(once.id, 20261201, true));

  PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::Completed, TaskSort::DueDate, 20270121);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_STREQ(titleOf(s.store, rows[0]), "Once");
  EXPECT_TRUE(rows[0].done);
  rows = taskRows(s.store, RecordId{}, TaskShow::Completed, TaskSort::DueDate, 20270121, CategoryFilter{},
                  TaskRange::Next30Days);
  ASSERT_EQ(rows.size(), 1u);  // an ended rule has no date: kept

  EXPECT_TRUE(taskRows(s.store, RecordId{}, TaskShow::Completed, TaskSort::DueDate, 0).empty());
}
