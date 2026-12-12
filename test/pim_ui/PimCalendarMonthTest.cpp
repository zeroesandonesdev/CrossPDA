// Month view layout: spec pim-item-screens "Month view" and "Calendar views
// and the view row" (One tap to month).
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

constexpr FrameRect kPortrait{0, 88, 480, 536};
constexpr FrameRect kLandscape{0, 88, 800, 216};

void addAllDay(PimStore& store, const char* title, uint32_t date) {
  Item e = store_test::withRoles(title, kRoleEvent);
  e.startDate = date;
  e.allDay = true;
  ASSERT_TRUE(store.createItem(e));
}

struct Month {
  CalendarDataSource source;
  CalendarLayout layout;
  CalendarLayoutInput in;

  Month(const PimStore& store, uint32_t date, bool titles = false, FrameRect area = kPortrait) {
    const CalendarView& v = calendarView(CalendarViewId::Month);
    source.build(store, v.range(date, Weekday::Monday), 20261209, CalendarMode::Events, kStoredTimes);
    in.area = area;
    in.date = date;
    in.today = 20261209;
    in.source = &source;
    in.monthTitles = titles;
    v.layout(in, layout);
  }

  std::vector<CalendarBox> of(CalendarBox::Kind kind) const {
    std::vector<CalendarBox> out;
    for (const CalendarBox& b : layout.boxes) {
      if (b.kind == kind) out.push_back(b);
    }
    return out;
  }

  const CalendarBox* day(uint32_t date) const {
    for (const CalendarBox& b : layout.boxes) {
      if (b.kind == CalendarBox::Kind::DayBox && b.date == date) return &b;
    }
    return nullptr;
  }
};

}  // namespace

// Scenario "One tap to month": December with the 6th marked.
TEST(PimCalendarMonth, GridOfWeeks) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Month month(s.store, 20261206);
  const std::vector<CalendarBox> names = month.of(CalendarBox::Kind::WeekdayName);
  ASSERT_EQ(names.size(), 7u);
  EXPECT_EQ(names[0].entry, static_cast<uint16_t>(Weekday::Monday));
  EXPECT_EQ(names[6].entry, static_cast<uint16_t>(Weekday::Sunday));

  const std::vector<CalendarBox> weeks = month.of(CalendarBox::Kind::WeekNumber);
  ASSERT_EQ(weeks.size(), 5u);  // 30 November to 3 January
  EXPECT_EQ(weekNumber(weeks[0].date), 49);
  EXPECT_EQ(weekNumber(weeks[4].date), 53);
  EXPECT_EQ(month.of(CalendarBox::Kind::DayBox).size(), 35u);

  ASSERT_NE(month.day(20261206), nullptr);
  EXPECT_TRUE(month.day(20261206)->selected);
  EXPECT_TRUE(month.day(20261209)->today);
  EXPECT_TRUE(month.day(20261130)->outside);  // greyed
  EXPECT_TRUE(month.day(20270103)->outside);
  EXPECT_FALSE(month.day(20261231)->outside);
  EXPECT_EQ(month.day(20261130)->rect.x, 40);       // after the week numbers
  EXPECT_EQ(month.day(20261130)->rect.y, 88 + 28);  // under the weekday names

  // Tapping a day opens its Day view.
  const CalendarBox* d = month.day(20261217);
  const CalendarBox* hit = calendarHit(month.layout, d->rect.x + 5, d->rect.y + 5);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::DayBox);
  EXPECT_EQ(hit->date, 20261217u);
}

TEST(PimCalendarMonth, SixWeekMonth) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Month month(s.store, 20270815);  // 1 August 2027 is a Sunday
  EXPECT_EQ(month.of(CalendarBox::Kind::WeekNumber).size(), 6u);
  EXPECT_EQ(month.day(20270726)->rect.height, (536 - 28) / 6);
}

TEST(PimCalendarMonth, MarksForEachDay) {
  store_test::Device device;
  store_test::Device::Session s(device);
  addAllDay(s.store, "A", 20261210);
  addAllDay(s.store, "B", 20261210);
  Month month(s.store, 20261206);
  const std::vector<CalendarBox> marks = month.of(CalendarBox::Kind::Marks);
  ASSERT_EQ(marks.size(), 1u);
  EXPECT_EQ(marks[0].date, 20261210u);
  EXPECT_EQ(marks[0].more, 2);
  EXPECT_TRUE(month.of(CalendarBox::Kind::Line).empty());
  // The marks are drawn only: a tap there opens the day.
  const CalendarBox* hit = calendarHit(month.layout, marks[0].rect.x + 5, marks[0].rect.y + 30);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::DayBox);
}

// Scenario "Titles in cells": two lines in portrait, the rest counted.
TEST(PimCalendarMonth, TitlesInPortrait) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (const char* title : {"A", "B", "C"}) addAllDay(s.store, title, 20261210);
  addAllDay(s.store, "D", 20261211);
  Month month(s.store, 20261206, true);
  int tenth = 0;
  int eleventh = 0;
  for (const CalendarBox& b : month.of(CalendarBox::Kind::Line)) {
    tenth += b.date == 20261210u;
    eleventh += b.date == 20261211u;
  }
  EXPECT_EQ(tenth, 2);
  EXPECT_EQ(month.day(20261210)->more, 1);  // "+1" by the day number
  EXPECT_EQ(eleventh, 1);
  EXPECT_EQ(month.day(20261211)->more, 0);
  EXPECT_TRUE(month.of(CalendarBox::Kind::Marks).empty());
}

// Landscape: the whole month in short cells, marks even with titles chosen.
TEST(PimCalendarMonth, LandscapeShowsMarks) {
  store_test::Device device;
  store_test::Device::Session s(device);
  addAllDay(s.store, "A", 20261210);
  Month month(s.store, 20261206, true, kLandscape);
  EXPECT_EQ(month.of(CalendarBox::Kind::DayBox).size(), 35u);
  const CalendarBox* day = month.day(20261210);
  EXPECT_GE(day->rect.height, (216 - 28) / 5);  // 37-38 px: under 48, the owner's choice
  EXPECT_LE(day->rect.height, (216 - 28) / 5 + 1);
  EXPECT_GE(day->rect.width, 108);
  EXPECT_TRUE(month.of(CalendarBox::Kind::Line).empty());
  EXPECT_EQ(month.of(CalendarBox::Kind::Marks).size(), 1u);
}

// The rules hold whatever the font: two title lines at most in portrait,
// marks in landscape.
TEST(PimCalendarMonth, SmallTextKeepsTheRules) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (const char* title : {"A", "B", "C", "D", "E"}) addAllDay(s.store, title, 20270210);
  CalendarDataSource source;
  CalendarLayout layout;
  CalendarLayoutInput in;
  in.date = 20270210;  // February 2027: four weeks, the tallest days
  in.source = &source;
  in.monthTitles = true;
  in.lineHeight = 16;
  source.build(s.store, calendarView(CalendarViewId::Month).range(in.date, Weekday::Monday), 0, CalendarMode::Events,
               kStoredTimes);

  in.area = kPortrait;
  layoutMonth(in, layout);
  size_t lines = 0;
  for (const CalendarBox& b : layout.boxes) lines += b.kind == CalendarBox::Kind::Line;
  EXPECT_EQ(lines, 2u);

  in.area = kLandscape;
  layoutMonth(in, layout);
  lines = 0;
  size_t marks = 0;
  for (const CalendarBox& b : layout.boxes) {
    lines += b.kind == CalendarBox::Kind::Line;
    marks += b.kind == CalendarBox::Kind::Marks;
  }
  EXPECT_EQ(lines, 0u);
  EXPECT_EQ(marks, 1u);
}

TEST(PimCalendarMonth, SundayFirst) {
  store_test::Device device;
  store_test::Device::Session s(device);
  CalendarDataSource source;
  CalendarLayout layout;
  CalendarLayoutInput in;
  in.area = kPortrait;
  in.date = 20270815;
  in.firstWeekday = Weekday::Sunday;
  in.source = &source;
  source.build(s.store, calendarView(CalendarViewId::Month).range(in.date, Weekday::Sunday), 0, CalendarMode::Events,
               kStoredTimes);
  layoutMonth(in, layout);
  std::vector<CalendarBox> names;
  size_t weeks = 0;
  uint32_t firstDay = 0;
  for (const CalendarBox& b : layout.boxes) {
    if (b.kind == CalendarBox::Kind::WeekdayName) names.push_back(b);
    if (b.kind == CalendarBox::Kind::WeekNumber) ++weeks;
    if (b.kind == CalendarBox::Kind::DayBox && firstDay == 0) firstDay = b.date;
  }
  ASSERT_EQ(names.size(), 7u);
  EXPECT_EQ(names[0].entry, static_cast<uint16_t>(Weekday::Sunday));
  EXPECT_EQ(names[1].entry, static_cast<uint16_t>(Weekday::Monday));
  EXPECT_EQ(weeks, 5u);  // 1 August 2027 is a Sunday: five weeks from it
  EXPECT_EQ(firstDay, 20270801u);
}
