// Week grid and Week boxes layouts: spec pim-item-screens "Week grid" and
// "Week boxes".
#include <PimCalendar.h>
#include <gtest/gtest.h>

#include <vector>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

constexpr FrameRect kPortrait{0, 88, 480, 536};
constexpr FrameRect kLandscape{0, 88, 800, 216};

void addEvent(PimStore& store, const char* title, uint32_t date, int start, int end) {
  Item e = store_test::withRoles(title, kRoleEvent);
  e.startDate = date;
  e.startTime = static_cast<uint16_t>(start);
  e.endTime = static_cast<uint16_t>(end);
  ASSERT_TRUE(store.createItem(e));
}

void addAllDay(PimStore& store, const char* title, uint32_t date) {
  Item e = store_test::withRoles(title, kRoleEvent);
  e.startDate = date;
  e.allDay = true;
  ASSERT_TRUE(store.createItem(e));
}

struct Week {
  CalendarDataSource source;
  CalendarLayout layout;
  CalendarLayoutInput in;

  Week(const PimStore& store, CalendarViewId view, uint32_t date, FrameRect area = kPortrait,
       CalendarMode mode = CalendarMode::Events) {
    const CalendarView& v = calendarView(view);
    source.build(store, v.range(date, Weekday::Monday), date, mode);
    in.area = area;
    in.hours = mode == CalendarMode::Events;
    in.date = date;
    in.today = date;
    in.source = &source;
    v.layout(in, layout);
  }

  std::vector<CalendarBox> of(CalendarBox::Kind kind) const {
    std::vector<CalendarBox> out;
    for (const CalendarBox& b : layout.boxes) {
      if (b.kind == kind) out.push_back(b);
    }
    return out;
  }
};

}  // namespace

TEST(PimCalendarWeek, GridHeadersAndWeekNumber) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Week week(s.store, CalendarViewId::WeekGrid, 20261209);
  const std::vector<CalendarBox> number = week.of(CalendarBox::Kind::WeekNumber);
  ASSERT_EQ(number.size(), 1u);
  EXPECT_EQ(weekNumber(number[0].date), 50);  // scenario "Week number"
  const std::vector<CalendarBox> headers = week.of(CalendarBox::Kind::DayHeader);
  ASSERT_EQ(headers.size(), 7u);
  EXPECT_EQ(headers[0].rect.x, 64);  // over the columns, after the labels
  EXPECT_EQ(headers[0].date, 20261207u);
  EXPECT_TRUE(headers[2].selected);
  // Tapping a day's header opens that day.
  const CalendarBox* hit = calendarHit(week.layout, headers[3].rect.x + 2, headers[3].rect.y + 2);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::DayHeader);
  EXPECT_EQ(hit->date, 20261210u);
  // The hour labels only beside the first column.
  for (const CalendarBox& b : week.of(CalendarBox::Kind::HourLine)) EXPECT_EQ(b.label, b.date == 20261207u);
}

TEST(PimCalendarWeek, GridBlocksAndUntimedRows) {
  store_test::Device device;
  store_test::Device::Session s(device);
  addEvent(s.store, "Dentist", 20261209, 14 * 60, 15 * 60);                       // Wednesday
  for (const char* title : {"A", "B", "C"}) addAllDay(s.store, title, 20261212);  // Saturday
  addAllDay(s.store, "D", 20261208);
  Week week(s.store, CalendarViewId::WeekGrid, 20261209);

  const std::vector<CalendarBox> blocks = week.of(CalendarBox::Kind::EventBlock);
  ASSERT_EQ(blocks.size(), 1u);
  EXPECT_EQ(blocks[0].date, 20261209u);
  EXPECT_EQ(blocks[0].rect.x, 64 + 416 * 2 / 7);
  // Tapping the block opens the event.
  const CalendarBox* hit = calendarHit(week.layout, blocks[0].rect.x + 4, blocks[0].rect.y + 4);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::EventBlock);

  // Two untimed rows: Saturday's three become "A" and "2 more".
  const std::vector<CalendarBox> rows = week.of(CalendarBox::Kind::EntryRow);
  ASSERT_EQ(rows.size(), 2u);  // Tuesday's D, Saturday's A
  const std::vector<CalendarBox> more = week.of(CalendarBox::Kind::MoreRow);
  ASSERT_EQ(more.size(), 1u);
  EXPECT_EQ(more[0].date, 20261212u);
  EXPECT_EQ(more[0].more, 2);
  EXPECT_EQ(more[0].rect.y, rows[0].rect.y + 48);

  // An hour in Tuesday's column gives Tuesday and the time.
  for (const CalendarBox& b : week.of(CalendarBox::Kind::HourLine)) {
    if (b.date == 20261208u && b.minutes == 9 * 60) {
      hit = calendarHit(week.layout, b.rect.x + 4, b.rect.y + 4);
      ASSERT_NE(hit, nullptr);
      EXPECT_EQ(hit->date, 20261208u);
      EXPECT_EQ(hit->minutes, 9 * 60);
    }
  }
}

// Scenario "Busy Saturday", and a tap anywhere in a box opens the day.
TEST(PimCalendarWeek, BoxesInPortrait) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (int i = 0; i < 3; ++i) addEvent(s.store, "Match", 20261212, (9 + i) * 60, (10 + i) * 60);
  for (int i = 0; i < 5; ++i) addEvent(s.store, "Call", 20261213, (9 + i) * 60, (10 + i) * 60);
  Week week(s.store, CalendarViewId::WeekBoxes, 20261209);

  const std::vector<CalendarBox> days = week.of(CalendarBox::Kind::DayBox);
  ASSERT_EQ(days.size(), 7u);
  EXPECT_EQ(days[0].rect.x, 0);  // Monday at the top left
  EXPECT_EQ(days[3].rect.y, 88 + 536 * 3 / 4);
  EXPECT_EQ(days[5].date, 20261212u);  // Saturday: right column, second row
  EXPECT_EQ(days[5].rect.x, 240);
  EXPECT_EQ(days[5].rect.y, 88 + 134);
  const std::vector<CalendarBox> number = week.of(CalendarBox::Kind::WeekNumber);
  ASSERT_EQ(number.size(), 1u);
  EXPECT_EQ(number[0].rect.y, 88 + 536 * 3 / 4);

  int saturday = 0;
  int sunday = 0;
  int sundayMore = 0;
  for (const CalendarBox& b : week.of(CalendarBox::Kind::Line)) {
    if (b.date == 20261212u) ++saturday;
    if (b.date == 20261213u) {
      ++sunday;
      sundayMore = b.more;
    }
  }
  EXPECT_EQ(saturday, 3);  // 134 px: the date and three lines of 28
  EXPECT_EQ(sunday, 3);    // two calls and "3 more"
  EXPECT_EQ(sundayMore, 3);

  // On Saturday's first line: drawn only, so the box is hit.
  const CalendarBox* hit = calendarHit(week.layout, days[5].rect.x + 20, days[5].rect.y + 40);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::DayBox);
  EXPECT_EQ(hit->date, 20261212u);
}

TEST(PimCalendarWeek, BoxesInLandscape) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Week week(s.store, CalendarViewId::WeekBoxes, 20261209, kLandscape);
  const std::vector<CalendarBox> days = week.of(CalendarBox::Kind::DayBox);
  ASSERT_EQ(days.size(), 7u);
  EXPECT_EQ(days[3].rect.x, 600);  // Thursday: top right
  EXPECT_EQ(days[3].rect.y, 88);
  EXPECT_EQ(days[4].rect.x, 0);  // Friday: bottom left
  EXPECT_EQ(days[4].rect.y, 88 + 108);
  EXPECT_EQ(week.of(CalendarBox::Kind::WeekNumber)[0].rect.x, 600);
}

TEST(PimCalendarWeek, GridInLandscapeHasWiderColumns) {
  store_test::Device device;
  store_test::Device::Session s(device);
  addEvent(s.store, "A", 20261209, 9 * 60, 10 * 60);
  addEvent(s.store, "B", 20261209, 9 * 60, 10 * 60);
  Week portrait(s.store, CalendarViewId::WeekGrid, 20261209);
  EXPECT_EQ(portrait.of(CalendarBox::Kind::EventBlock).size(), 1u);  // 59 px: one lane, B counted
  EXPECT_EQ(portrait.of(CalendarBox::Kind::EventBlock)[0].more, 1);
  Week landscape(s.store, CalendarViewId::WeekGrid, 20261209, kLandscape);
  EXPECT_EQ(landscape.of(CalendarBox::Kind::EventBlock).size(), 2u);  // 105 px: two lanes
}

// The hour labels belong to no day: a tap there starts nothing.
TEST(PimCalendarWeek, GridLabelsAreNotADay) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Week week(s.store, CalendarViewId::WeekGrid, 20261209);
  const std::vector<CalendarBox> hours = week.of(CalendarBox::Kind::HourLine);
  ASSERT_FALSE(hours.empty());
  EXPECT_EQ(calendarHit(week.layout, 10, hours[0].rect.y + 4), nullptr);
  EXPECT_EQ(hours[0].rect.x, 64);
  EXPECT_TRUE(hours[0].label);
}

// Landscape keeps one untimed row, so a page still shows an hour above the
// bar to the next page.
TEST(PimCalendarWeek, GridInLandscapeHasOneUntimedRow) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (const char* title : {"A", "B"}) addAllDay(s.store, title, 20261212);
  addAllDay(s.store, "C", 20261208);
  Week week(s.store, CalendarViewId::WeekGrid, 20261209, kLandscape);
  EXPECT_EQ(week.of(CalendarBox::Kind::EntryRow).size(), 1u);  // Tuesday's C
  const std::vector<CalendarBox> more = week.of(CalendarBox::Kind::MoreRow);
  ASSERT_EQ(more.size(), 1u);  // Saturday: "2 more"
  EXPECT_EQ(more[0].more, 2);
  int hourRows = 0;
  for (const CalendarBox& b : week.of(CalendarBox::Kind::HourLine)) hourRows += b.date == 20261207u;
  EXPECT_EQ(hourRows, 1);  // 168 px: one row, an hour and the bar
  EXPECT_EQ(week.of(CalendarBox::Kind::PageDown).size(), 1u);
}

// Spec "Switching to tasks": the Week grid lists each day's tasks as rows,
// all of them, with no hours, week number box or label column.
TEST(PimCalendarWeek, TaskGridHasNoHours) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (int i = 0; i < 4; ++i) {
    Item task = store_test::withRoles("Task", kRoleTask);
    task.dueDate = 20261209;  // Wednesday
    ASSERT_TRUE(s.store.createItem(task));
  }
  addEvent(s.store, "Meeting", 20261209, 10 * 60, 11 * 60);
  const Week week(s.store, CalendarViewId::WeekGrid, 20261207, kPortrait, CalendarMode::Tasks);
  EXPECT_TRUE(week.of(CalendarBox::Kind::WeekNumber).empty());
  EXPECT_TRUE(week.of(CalendarBox::Kind::HourLine).empty());
  EXPECT_TRUE(week.of(CalendarBox::Kind::MoreRow).empty());
  const std::vector<CalendarBox> rows = week.of(CalendarBox::Kind::EntryRow);
  ASSERT_EQ(rows.size(), 4u);
  for (const CalendarBox& row : rows) EXPECT_EQ(row.date, 20261209u);
  const std::vector<CalendarBox> headers = week.of(CalendarBox::Kind::DayHeader);
  ASSERT_EQ(headers.size(), 7u);
  EXPECT_EQ(headers[0].rect.x, 0);  // the full width
  EXPECT_EQ(headers[6].rect.x + headers[6].rect.width, 480);
  EXPECT_EQ(week.layout.contentHeight, 4 * kMinTouchSize);
}
