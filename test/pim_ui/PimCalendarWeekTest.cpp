// Week grid and Week boxes layouts: spec pim-item-screens "Week grid" and
// "Week boxes".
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
    source.build(store, v.range(date, Weekday::Monday), date, mode, kStoredTimes);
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
// Saturday is shown: twice the height of Friday and Sunday.
TEST(PimCalendarWeek, BoxesInPortrait) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (int i = 0; i < 3; ++i) addEvent(s.store, "Match", 20261212, (9 + i) * 60, (10 + i) * 60);
  for (int i = 0; i < 5; ++i) addEvent(s.store, "Call", 20261213, (9 + i) * 60, (10 + i) * 60);
  Week week(s.store, CalendarViewId::WeekBoxes, 20261212);

  const std::vector<CalendarBox> days = week.of(CalendarBox::Kind::DayBox);
  ASSERT_EQ(days.size(), 7u);
  EXPECT_EQ(days[0].rect.x, 0);  // Monday at the top left
  EXPECT_EQ(days[0].rect.y, 88);
  EXPECT_EQ(days[3].rect.y, 88 + 402);  // Thursday: the left column's last
  EXPECT_EQ(days[3].rect.height, 134);
  EXPECT_EQ(days[4].rect.x, 240);  // Friday: the right column's first
  EXPECT_EQ(days[4].rect.y, 88);
  EXPECT_EQ(days[5].date, 20261212u);
  EXPECT_TRUE(days[5].selected);
  EXPECT_EQ(days[5].rect.y, 88 + 134);
  EXPECT_EQ(days[5].rect.height, 268);
  EXPECT_EQ(days[6].rect.y + days[6].rect.height, 88 + 536);  // no space left over
  EXPECT_TRUE(week.of(CalendarBox::Kind::WeekNumber).empty());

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
  EXPECT_EQ(saturday, 3);
  EXPECT_EQ(sunday, 3);  // 134 px: the date, two calls and "3 more"
  EXPECT_EQ(sundayMore, 3);

  // On Saturday's first line: drawn only, so the box is hit.
  const CalendarBox* hit = calendarHit(week.layout, days[5].rect.x + 20, days[5].rect.y + 40);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::DayBox);
  EXPECT_EQ(hit->date, 20261212u);
}

// Scenario "Today is largest", for every shown day: the shown day is twice
// the others in its column, and the columns fill the area with no gaps.
TEST(PimCalendarWeek, BoxesShownDayIsDouble) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (const FrameRect area : {kPortrait, kLandscape}) {
    const bool landscape = area.width > area.height;
    for (int shown = 0; shown < 7; ++shown) {
      const uint32_t date = 20261207 + static_cast<uint32_t>(shown);
      const Week week(s.store, CalendarViewId::WeekBoxes, date, area);
      const std::vector<CalendarBox> days = week.of(CalendarBox::Kind::DayBox);
      ASSERT_EQ(days.size(), 7u);
      const auto size = [&](const CalendarBox& b) { return landscape ? b.rect.width : b.rect.height; };
      const int group = shown < 4 ? 0 : 4;
      const int other = shown == group ? group + 1 : group;
      EXPECT_NEAR(size(days[shown]), 2 * size(days[other]), 2) << shown;
      for (int first : {0, 4}) {
        const int last = first == 0 ? 3 : 6;
        const int from = landscape ? days[first].rect.x : days[first].rect.y;
        const int to =
            landscape ? days[last].rect.x + days[last].rect.width : days[last].rect.y + days[last].rect.height;
        EXPECT_EQ(from, landscape ? area.x : area.y);
        EXPECT_EQ(to, landscape ? area.x + area.width : area.y + area.height);
        for (int d = first; d < last; ++d) {
          EXPECT_EQ(landscape ? days[d].rect.x + days[d].rect.width : days[d].rect.y + days[d].rect.height,
                    landscape ? days[d + 1].rect.x : days[d + 1].rect.y);
        }
      }
    }
  }
}

TEST(PimCalendarWeek, BoxesInLandscape) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Week week(s.store, CalendarViewId::WeekBoxes, 20261209, kLandscape);  // Wednesday
  const std::vector<CalendarBox> days = week.of(CalendarBox::Kind::DayBox);
  ASSERT_EQ(days.size(), 7u);
  EXPECT_EQ(days[2].rect.x, 320);  // Wednesday: twice as wide in the top row
  EXPECT_EQ(days[2].rect.width, 320);
  EXPECT_EQ(days[3].rect.x, 640);  // Thursday: top right
  EXPECT_EQ(days[3].rect.y, 88);
  EXPECT_EQ(days[4].rect.x, 0);  // Friday: bottom left
  EXPECT_EQ(days[4].rect.y, 88 + 108);
  EXPECT_TRUE(week.of(CalendarBox::Kind::WeekNumber).empty());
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

void addTask(PimStore& store, const char* title, uint32_t due) {
  Item task = store_test::withRoles(title, kRoleTask);
  task.dueDate = due;
  ASSERT_TRUE(store.createItem(task));
}

// Scenario "Tasks by day": the Week grid in Tasks mode is a list, each date
// on the left beside its tasks, days without tasks left out; no hours, week
// number, day strip or events.
TEST(PimCalendarWeek, TasksByDay) {
  store_test::Device device;
  store_test::Device::Session s(device);
  addTask(s.store, "Bins", 20261208);  // Tuesday
  addTask(s.store, "Post", 20261208);
  addTask(s.store, "Shop", 20261211);  // Friday
  addEvent(s.store, "Meeting", 20261209, 10 * 60, 11 * 60);
  const Week week(s.store, CalendarViewId::WeekGrid, 20261207, kPortrait, CalendarMode::Tasks);
  EXPECT_TRUE(week.of(CalendarBox::Kind::WeekNumber).empty());
  EXPECT_TRUE(week.of(CalendarBox::Kind::HourLine).empty());
  EXPECT_TRUE(week.of(CalendarBox::Kind::MoreRow).empty());

  const std::vector<CalendarBox> dates = week.of(CalendarBox::Kind::DayHeader);
  ASSERT_EQ(dates.size(), 2u);
  EXPECT_EQ(dates[0].date, 20261208u);
  EXPECT_EQ(dates[1].date, 20261211u);
  EXPECT_EQ(dates[0].rect.x, 0);
  EXPECT_EQ(dates[0].rect.y, kPortrait.y);  // no day strip above
  EXPECT_EQ(dates[1].rect.y, kPortrait.y + 2 * kMinTouchSize);

  const std::vector<CalendarBox> rows = week.of(CalendarBox::Kind::EntryRow);
  ASSERT_EQ(rows.size(), 3u);
  const uint32_t days[] = {20261208, 20261208, 20261211};
  for (size_t i = 0; i < rows.size(); ++i) {
    EXPECT_EQ(rows[i].date, days[i]);
    EXPECT_EQ(rows[i].rect.y, kPortrait.y + static_cast<int>(i) * kMinTouchSize);
    EXPECT_EQ(rows[i].rect.x, dates[0].rect.width);  // right of the dates
    EXPECT_EQ(rows[i].rect.x + rows[i].rect.width, 480);
  }
  EXPECT_EQ(rows[1].entry, 1);
  EXPECT_EQ(week.layout.contentHeight, 3 * kMinTouchSize);

  // A date opens its day; a task opens the task.
  const CalendarBox* hit = calendarHit(week.layout, dates[1].rect.x + 2, dates[1].rect.y + 2);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::DayHeader);
  EXPECT_EQ(hit->date, 20261211u);
  hit = calendarHit(week.layout, rows[2].rect.x + 2, rows[2].rect.y + 2);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::EntryRow);
}

// A day's tasks that run onto the next page show the date again at its top.
TEST(PimCalendarWeek, TasksByDayPages) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (int i = 0; i < 6; ++i) addTask(s.store, "Task", 20261209);  // Wednesday
  constexpr FrameRect kShort{0, 88, 480, 4 * kMinTouchSize};
  Week week(s.store, CalendarViewId::WeekGrid, 20261207, kShort, CalendarMode::Tasks);
  // Three rows fit above the PageDown bar.
  ASSERT_EQ(week.of(CalendarBox::Kind::PageDown).size(), 1u);
  EXPECT_EQ(week.of(CalendarBox::Kind::EntryRow).size(), 3u);
  EXPECT_EQ(week.of(CalendarBox::Kind::DayHeader).size(), 1u);
  ASSERT_EQ(week.layout.nextScroll, 3 * kMinTouchSize);
  week.in.scroll = week.layout.nextScroll;
  calendarView(CalendarViewId::WeekGrid).layout(week.in, week.layout);
  const std::vector<CalendarBox> dates = week.of(CalendarBox::Kind::DayHeader);
  ASSERT_EQ(dates.size(), 1u);
  EXPECT_EQ(dates[0].date, 20261209u);
  const std::vector<CalendarBox> rows = week.of(CalendarBox::Kind::EntryRow);
  ASSERT_FALSE(rows.empty());
  EXPECT_EQ(dates[0].rect.y, rows[0].rect.y);
  EXPECT_EQ(rows[0].entry, 3);
}

// An empty week lays out nothing: the screen says "No tasks here" where
// the list would start.
TEST(PimCalendarWeek, TasksByDayEmpty) {
  store_test::Device device;
  store_test::Device::Session s(device);
  addEvent(s.store, "Meeting", 20261209, 10 * 60, 11 * 60);  // not a task
  const Week week(s.store, CalendarViewId::WeekGrid, 20261207, kPortrait, CalendarMode::Tasks);
  EXPECT_TRUE(week.layout.boxes.empty());
  EXPECT_EQ(week.layout.contentHeight, 0);
  EXPECT_EQ(week.layout.nextScroll, 0);
  EXPECT_EQ(week.layout.scrollTop, kPortrait.y);
}

// After a page turn, the run-on day's date is at the top and the next day's
// date starts mid-page beside its first task.
TEST(PimCalendarWeek, TasksByDayNextDayMidPage) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (int i = 0; i < 4; ++i) addTask(s.store, "Mon", 20261207);
  for (int i = 0; i < 2; ++i) addTask(s.store, "Wed", 20261209);
  constexpr FrameRect kShort{0, 88, 480, 4 * kMinTouchSize};
  Week week(s.store, CalendarViewId::WeekGrid, 20261207, kShort, CalendarMode::Tasks);
  ASSERT_EQ(week.layout.nextScroll, 3 * kMinTouchSize);  // three Monday rows, then PageDown
  week.in.scroll = week.layout.nextScroll;
  calendarView(CalendarViewId::WeekGrid).layout(week.in, week.layout);
  EXPECT_EQ(week.of(CalendarBox::Kind::PageUp).size(), 1u);
  EXPECT_TRUE(week.of(CalendarBox::Kind::PageDown).empty());  // the rest fits
  const std::vector<CalendarBox> rows = week.of(CalendarBox::Kind::EntryRow);
  ASSERT_EQ(rows.size(), 3u);
  EXPECT_EQ(rows[0].date, 20261207u);
  EXPECT_EQ(rows[0].entry, 3);
  EXPECT_EQ(rows[1].date, 20261209u);
  EXPECT_EQ(rows[1].entry, 0);
  const std::vector<CalendarBox> dates = week.of(CalendarBox::Kind::DayHeader);
  ASSERT_EQ(dates.size(), 2u);
  EXPECT_EQ(dates[0].date, 20261207u);
  EXPECT_EQ(dates[0].rect.y, rows[0].rect.y);
  EXPECT_EQ(dates[0].rect.y, week.layout.scrollTop);
  EXPECT_EQ(dates[1].date, 20261209u);
  EXPECT_EQ(dates[1].rect.y, rows[1].rect.y);
  EXPECT_EQ(rows[1].rect.y, week.layout.scrollTop + kMinTouchSize);
}

// Today is the big box when it is in the week, whatever day is shown; with
// weeks starting Sunday the groups are Sunday-Wednesday and Thursday-Saturday.
// A 107 px box (the big day in its column) holds one line and "N more".
TEST(PimCalendarWeek, BoxesTodayAndSundayStart) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (int i = 0; i < 4; ++i) addEvent(s.store, "Call", 20261208, (9 + i) * 60, (10 + i) * 60);  // Tuesday
  CalendarDataSource source;
  source.build(s.store, calendarView(CalendarViewId::WeekBoxes).range(20261207, Weekday::Monday), 20261209,
               CalendarMode::Events, kStoredTimes);
  CalendarLayout layout;
  CalendarLayoutInput in;
  in.area = kPortrait;
  in.date = 20261212;   // Saturday shown
  in.today = 20261209;  // Wednesday: today wins
  in.source = &source;
  layoutWeekBoxes(in, layout);
  std::vector<CalendarBox> days;
  int tuesday = 0;
  int tuesdayMore = 0;
  for (const CalendarBox& b : layout.boxes) {
    if (b.kind == CalendarBox::Kind::DayBox) days.push_back(b);
    if (b.kind == CalendarBox::Kind::Line && b.date == 20261208u) {
      ++tuesday;
      tuesdayMore = b.more;
    }
  }
  ASSERT_EQ(days.size(), 7u);
  EXPECT_EQ(days[2].rect.height, 2 * days[0].rect.height);   // Wednesday
  EXPECT_NEAR(days[5].rect.height, days[4].rect.height, 1);  // Saturday is not
  EXPECT_EQ(days[1].rect.height, 107);
  EXPECT_EQ(tuesday, 2);  // one call and "3 more"
  EXPECT_EQ(tuesdayMore, 3);

  in.today = 20261201;  // another week: the shown day
  in.firstWeekday = Weekday::Sunday;
  layoutWeekBoxes(in, layout);
  days.clear();
  for (const CalendarBox& b : layout.boxes) {
    if (b.kind == CalendarBox::Kind::DayBox) days.push_back(b);
  }
  ASSERT_EQ(days.size(), 7u);
  EXPECT_EQ(days[0].date, 20261206u);  // Sunday first
  EXPECT_EQ(days[4].date, 20261210u);  // Thursday heads the right column
  EXPECT_EQ(days[4].rect.x, 240);
  EXPECT_EQ(days[6].date, 20261212u);  // Saturday, shown: twice Thursday
  EXPECT_EQ(days[6].rect.height, 2 * days[4].rect.height);
}
