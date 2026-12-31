#include <PimEventEdit.h>
#include <gtest/gtest.h>

#include <string>

using namespace pim;
using namespace pim::ui;

namespace {

std::string when(const Item& e) {
  char text[96];
  formatEventTime(text, sizeof(text), e, 0, DateOrder::DayMonthYear, true, kEnglishDateNames, "All day");
  return text;
}

}  // namespace

// Spec pim-item-screens "New in the Calendar": an appointment at an hour.
TEST(PimEventEdit, NewAppointmentIsAnHour) {
  Item e;
  startEvent(e, 20261208, 14 * 60);
  EXPECT_TRUE(e.has(kRoleEvent));
  EXPECT_EQ(e.startDate, 20261208u);
  EXPECT_FALSE(e.endDate.has_value());
  EXPECT_EQ(*e.startTime, 14 * 60);
  EXPECT_EQ(*e.endTime, 15 * 60);
  EXPECT_EQ(when(e), "14:00-15:00");
  e.endTime.reset();  // imported without an end
  EXPECT_EQ(when(e), "14:00");
  startEvent(e, 20261208, 23 * 60 + 30);
  EXPECT_EQ(*e.endTime, kLastMinute);  // never midnight
}

TEST(PimEventEdit, StartKeepsTheLengthAndEndStaysAfter) {
  Item e;
  startEvent(e, 20261208, 10 * 60);
  ASSERT_TRUE(setEventEnd(e, 11 * 60 + 30));
  setEventStart(e, 13 * 60);
  EXPECT_EQ(*e.endTime, 14 * 60 + 30);
  EXPECT_FALSE(setEventEnd(e, 13 * 60));  // at the start
  EXPECT_FALSE(setEventEnd(e, 12 * 60));  // before it
  EXPECT_EQ(*e.endTime, 14 * 60 + 30);
  setEventStart(e, 23 * 60);
  EXPECT_EQ(*e.endTime, kLastMinute);

  setAllDay(e);
  EXPECT_TRUE(e.allDay);
  EXPECT_FALSE(e.startTime.has_value());
  EXPECT_EQ(when(e), "All day");
  EXPECT_FALSE(setEventEnd(e, 10 * 60));
  setEventStart(e, 9 * 60);  // all day to timed: an hour
  EXPECT_FALSE(e.allDay);
  EXPECT_EQ(*e.endTime, 10 * 60);
}

TEST(PimEventEdit, DateKeepsTheSpan) {
  Item holiday;
  holiday.roles = kRoleEvent;
  holiday.allDay = true;
  holiday.startDate = 20270801;
  holiday.endDate = 20270808;
  EXPECT_EQ(when(holiday), "Sun 1 Aug - Sun 8 Aug");
  setEventDate(holiday, 20270830);
  EXPECT_EQ(holiday.startDate, 20270830u);
  EXPECT_EQ(*holiday.endDate, 20270906u);

  Item trip;
  startEvent(trip, 20261208, 18 * 60);
  trip.endDate = 20261210;
  trip.endTime = 9 * 60;  // ends before its start time, days later
  EXPECT_TRUE(setEventEnd(trip, 8 * 60));
  setEventStart(trip, 20 * 60);
  EXPECT_EQ(*trip.endTime, 8 * 60);  // over several days the end stays
  EXPECT_EQ(when(trip), "Tue 8 Dec 20:00 - Thu 10 Dec 08:00");
  setEventDate(trip, 20261209);
  EXPECT_EQ(*trip.endDate, 20261211u);
}

// A three-day event opened on its second yearly repeat shows that year's days.
TEST(PimEventEdit, OccurrenceKeepsTheSpan) {
  Item fair;
  fair.roles = kRoleEvent;
  fair.allDay = true;
  fair.startDate = 20261230;
  fair.endDate = 20270101;
  EXPECT_EQ(occurrenceEnd(fair, 0), 20270101u);
  EXPECT_EQ(occurrenceEnd(fair, 20271230), 20280101u);
  char text[96];
  formatEventTime(text, sizeof(text), fair, 20271230, DateOrder::DayMonthYear, true, kEnglishDateNames, "All day");
  EXPECT_STREQ(text, "Thu 30 Dec - Sat 1 Jan");
}

TEST(PimEventEdit, MovedSeriesKeepsItsGaps) {
  Item yoga;
  startEvent(yoga, 20261208, 18 * 60);
  ASSERT_TRUE(setEventRepeat(yoga, RepeatChoice::Weekly));
  yoga.excludedDates.push_back(20261222);
  moveSeries(yoga, seriesShift(yoga, 20261215, 20261216));  // Tuesdays to Wednesdays
  EXPECT_EQ(yoga.startDate, 20261209u);
  ASSERT_EQ(yoga.excludedDates.size(), 1u);
  EXPECT_EQ(yoga.excludedDates[0], 20261223u);

  Item imported;  // names its weekday
  startEvent(imported, 20261208, 18 * 60);
  imported.repeatRule = "FREQ=WEEKLY;BYDAY=TU";
  ASSERT_EQ(eventRepeat(imported), RepeatChoice::Weekly);
  moveSeries(imported, seriesShift(imported, 20261208, 20261209));
  EXPECT_EQ(eventRepeat(imported), RepeatChoice::Weekly);
  EXPECT_EQ(std::string(imported.repeatRule.c_str()).find("BYDAY"), std::string::npos);
}

// Monthly on the 15th, its February date moved to 1 March: now the 1st.
TEST(PimEventEdit, MonthlySeriesMovesByMonths) {
  Item rent;
  startEvent(rent, 20270115, 9 * 60);
  ASSERT_TRUE(setEventRepeat(rent, RepeatChoice::Monthly));
  rent.excludedDates.push_back(20270415);
  const SeriesShift shift = seriesShift(rent, 20270215, 20270301);
  moveSeries(rent, shift);
  EXPECT_EQ(rent.startDate, 20270201u);
  EXPECT_EQ(rent.excludedDates[0], 20270501u);
  EXPECT_EQ(eventRepeat(rent), RepeatChoice::Monthly);

  Item birthday;  // yearly, 29 February to 30 March, then clamped
  startEvent(birthday, 20240229, 9 * 60);
  ASSERT_TRUE(setEventRepeat(birthday, RepeatChoice::Yearly));
  const SeriesShift late = seriesShift(birthday, 20280229, 20280331);
  EXPECT_EQ(shiftDate(20240229, late), 20240331u);
  const SeriesShift leap = seriesShift(birthday, 20270301, 20280229);
  EXPECT_EQ(shiftDate(20250301, leap), 20260228u);  // no 29th in 2026
}

TEST(PimEventEdit, RepeatCountsFromTheStart) {
  Item e;
  startEvent(e, 20261208, 18 * 60);
  EXPECT_EQ(eventRepeat(e), RepeatChoice::None);
  ASSERT_TRUE(setEventRepeat(e, RepeatChoice::Weekly));
  EXPECT_EQ(eventRepeat(e), RepeatChoice::Weekly);
  ASSERT_TRUE(setEventRepeat(e, RepeatChoice::Fortnightly));
  EXPECT_EQ(eventRepeat(e), RepeatChoice::Fortnightly);
  EXPECT_FALSE(setEventRepeat(e, RepeatChoice::Other));
  EXPECT_EQ(eventRepeat(e), RepeatChoice::Fortnightly);
  ASSERT_TRUE(setEventRepeat(e, RepeatChoice::None));
  EXPECT_TRUE(e.repeatRule.empty());
}

// tasks-without-notebooks D3: a task given an event time is one item; the
// time can be taken off again, keeping the date the user has been seeing.
TEST(PimEventEdit, TaskEventTime) {
  Item task;
  task.roles = kRoleTask;
  task.dueDate = 20270104;
  startEvent(task, 20270105, 9 * 60);
  EXPECT_EQ(task.roles, kRoleTask | kRoleEvent);
  EXPECT_EQ(*task.startTime, 9 * 60);
  EXPECT_EQ(*task.endTime, 10 * 60);
  EXPECT_EQ(validateItem(task), ItemError::None);

  removeEventTime(task);  // not repeating, with a due date: it stays
  EXPECT_EQ(task.roles, kRoleTask);
  EXPECT_EQ(task.startDate, 0u);
  EXPECT_FALSE(task.startTime.has_value());
  EXPECT_EQ(*task.dueDate, 20270104u);

  Item call;  // no due date: the start's date becomes it
  call.roles = kRoleTask;
  startAllDayEvent(call, 20270106);
  EXPECT_TRUE(call.allDay);
  EXPECT_EQ(call.startDate, 20270106u);
  removeEventTime(call);
  EXPECT_EQ(*call.dueDate, 20270106u);
}

// A repeat counted from the start keeps that anchor when the time goes,
// even where the due date differs; the excluded dates go.
TEST(PimEventEdit, RemovingARepeatingTaskTime) {
  for (const RepeatChoice choice : {RepeatChoice::Weekly, RepeatChoice::Monthly}) {
    Item task;
    task.roles = kRoleTask;
    task.dueDate = 20270104;  // a Monday; the start is a Wednesday
    startEvent(task, 20270106, 18 * 60);
    ASSERT_TRUE(setEventRepeat(task, choice));
    task.excludedDates.push_back(20270113);
    removeEventTime(task);
    EXPECT_EQ(task.roles, kRoleTask);
    EXPECT_EQ(*task.dueDate, 20270106u);
    EXPECT_EQ(repeatChoiceOf(task.repeatRule, *task.dueDate), choice);
    EXPECT_TRUE(task.excludedDates.empty());
    EXPECT_EQ(validateItem(task), ItemError::None);
  }
}
