#include <PimRecurrence.h>
#include <PimTaskEdit.h>
#include <gtest/gtest.h>

#include <cstring>

using namespace pim;
using namespace pim::ui;

namespace {

bool parse(const char* text, DateOrder order, uint32_t today, uint32_t& date) {
  return parseTypedDate(text, strlen(text), order, today, date);
}

}  // namespace

TEST(PimTaskEdit, RepeatChoicesRoundTrip) {
  for (RepeatChoice choice : {RepeatChoice::Daily, RepeatChoice::Weekly, RepeatChoice::Fortnightly,
                              RepeatChoice::Monthly, RepeatChoice::Yearly}) {
    Item task;
    task.roles = kRoleTask;
    task.dueDate = 20261231;
    ASSERT_TRUE(setRepeat(task, choice, 20261208));
    EXPECT_EQ(repeatChoiceOf(task.repeatRule, *task.dueDate), choice) << task.repeatRule.c_str();
    EXPECT_EQ(*task.dueDate, 20261231u);  // counted from the due date
  }
  const uint32_t tuesday = 20261208;
  EXPECT_EQ(repeatChoiceOf(PString("FREQ=WEEKLY;BYDAY=TU"), tuesday), RepeatChoice::Weekly);  // its own weekday
  // Other weekdays are Every X day (design D40).
  EXPECT_EQ(repeatChoiceOf(PString("FREQ=WEEKLY;BYDAY=WE"), tuesday), RepeatChoice::Weekdays);
  EXPECT_EQ(repeatChoiceOf(PString("FREQ=MONTHLY;BYMONTHDAY=9"), tuesday), RepeatChoice::Other);
  EXPECT_EQ(repeatChoiceOf(PString("FREQ=WEEKLY;BYDAY=MO,TH"), tuesday), RepeatChoice::Weekdays);
  EXPECT_EQ(repeatChoiceOf(PString("FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,TH"), tuesday), RepeatChoice::Other);
  EXPECT_EQ(repeatChoiceOf(PString("FREQ=DAILY;UNTIL=20270101"), tuesday), RepeatChoice::Other);
  EXPECT_EQ(repeatChoiceOf(PString("FREQ=DAILY;INTERVAL=3"), tuesday), RepeatChoice::Other);
  EXPECT_EQ(repeatChoiceOf(PString("nonsense"), tuesday), RepeatChoice::Other);
  EXPECT_EQ(repeatChoiceOf(PString(), tuesday), RepeatChoice::None);
}

TEST(PimTaskEdit, RepeatNeedsADate) {
  Item task;
  task.roles = kRoleTask;
  EXPECT_FALSE(setRepeat(task, RepeatChoice::Weekly, 0));  // no due date, today unknown
  EXPECT_TRUE(task.repeatRule.empty());
  ASSERT_TRUE(setRepeat(task, RepeatChoice::Weekly, 20261208));
  EXPECT_EQ(*task.dueDate, 20261208u);  // today becomes the due date
  task.lastHandled = 20261208;
  ASSERT_TRUE(setRepeat(task, RepeatChoice::None, 20261208));
  EXPECT_TRUE(task.repeatRule.empty());
  EXPECT_FALSE(task.lastHandled.has_value());
  EXPECT_FALSE(setRepeat(task, RepeatChoice::Other, 20261208));
}

TEST(PimTaskEdit, QuickDueDates) {
  EXPECT_EQ(quickDueDate(QuickDue::Today, 20261231), 20261231u);
  EXPECT_EQ(quickDueDate(QuickDue::Tomorrow, 20261231), 20270101u);
  EXPECT_EQ(quickDueDate(QuickDue::InAWeek, 20261228), 20270104u);
  EXPECT_EQ(quickDueDate(QuickDue::None, 20261231), 0u);
  EXPECT_EQ(quickDueDate(QuickDue::Today, 0), 0u);
}

TEST(PimTaskEdit, TypedDates) {
  uint32_t date = 0;
  ASSERT_TRUE(parse("24 12", DateOrder::DayMonthYear, 20261208, date));
  EXPECT_EQ(date, 20261224u);
  ASSERT_TRUE(parse("3/1", DateOrder::DayMonthYear, 20261208, date));
  EXPECT_EQ(date, 20270103u);  // passed this year: next year
  ASSERT_TRUE(parse("12/24", DateOrder::MonthDayYear, 20261208, date));
  EXPECT_EQ(date, 20261224u);
  ASSERT_TRUE(parse("24.12.27", DateOrder::DayMonthYear, 20261208, date));
  EXPECT_EQ(date, 20271224u);
  ASSERT_TRUE(parse("2027-02-28", DateOrder::YearMonthDay, 20261208, date));
  EXPECT_EQ(date, 20270228u);
  ASSERT_TRUE(parse("29 2 2028", DateOrder::DayMonthYear, 20261208, date));
  EXPECT_EQ(date, 20280229u);
  EXPECT_FALSE(parse("29 2 2027", DateOrder::DayMonthYear, 20261208, date));
  EXPECT_FALSE(parse("32 1", DateOrder::DayMonthYear, 20261208, date));
  EXPECT_FALSE(parse("24", DateOrder::DayMonthYear, 20261208, date));
  EXPECT_FALSE(parse("1 2 3 4", DateOrder::DayMonthYear, 20261208, date));
  EXPECT_FALSE(parse("24 12", DateOrder::DayMonthYear, 0, date));  // no year and today unknown
  EXPECT_FALSE(parse("123456 1", DateOrder::DayMonthYear, 20261208, date));
}

TEST(PimTaskEdit, MonthlyFollowsTheDueDate) {
  Item task;
  task.roles = kRoleTask;
  task.dueDate = 20261208;
  ASSERT_TRUE(setRepeat(task, RepeatChoice::Monthly, 20261208));
  task.dueDate = 20261224;  // moved
  EXPECT_EQ(repeatChoiceOf(task.repeatRule, *task.dueDate), RepeatChoice::Monthly);
  RepeatRule rule;
  ASSERT_TRUE(parseRule(task.repeatRule.data(), task.repeatRule.size(), rule));
  EXPECT_EQ(nextOccurrence(rule, *task.dueDate, 20270101), 20270124u);
}

TEST(PimTaskEdit, ChangingARepeatCountsFromToday) {
  Item task;
  task.roles = kRoleTask;
  task.dueDate = 20261101;  // long ago
  ASSERT_TRUE(setRepeat(task, RepeatChoice::Daily, 20261208));
  ASSERT_TRUE(task.lastHandled.has_value());
  EXPECT_EQ(*task.lastHandled, 20261207u);  // nothing missed before today
  task.lastHandled = 20261222;               // handled ahead
  restartRepeat(task, 20261208);
  EXPECT_EQ(*task.lastHandled, 20261207u);  // nothing after today hidden
  Item once;
  once.roles = kRoleTask;
  restartRepeat(once, 20261208);
  EXPECT_FALSE(once.lastHandled.has_value());  // not repeating
}
