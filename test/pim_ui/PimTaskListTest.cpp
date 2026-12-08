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

TEST(PimTaskList, NotebookFilterAndOrphanedSubtasks) {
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

  PVector<TaskRow> rows = taskRows(s.store, home, TaskShow::All, TaskSort::Priority, 20270101);
  ASSERT_EQ(rows.size(), 2u);  // a subtask shows under its parent, whatever its notebook
  EXPECT_EQ(rows[1].depth, 1);
  rows = taskRows(s.store, work, TaskShow::All, TaskSort::Priority, 20270101);
  ASSERT_EQ(rows.size(), 1u);  // its parent is not listed here: top level
  EXPECT_EQ(rows[0].id, child.id);
  EXPECT_EQ(rows[0].depth, 0);

  Item stored;
  ASSERT_TRUE(s.store.getItem(parent.id, stored));
  stored.done = true;
  ASSERT_TRUE(s.store.saveItem(stored));
  rows = taskRows(s.store, RecordId{}, TaskShow::Open, TaskSort::Priority, 20270101);
  ASSERT_EQ(rows.size(), 1u);  // an open subtask of a done parent stays in sight
  EXPECT_EQ(rows[0].id, child.id);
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
