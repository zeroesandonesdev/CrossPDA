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
