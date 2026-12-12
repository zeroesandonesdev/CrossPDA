// Day view layout: spec pim-item-screens "Day view", "Day view hours are a
// user setting", "New in the Calendar" (Tap an empty hour).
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

constexpr FrameRect kArea{0, 88, 480, 536};  // portrait content less the view row

bool addEvent(PimStore& store, const char* title, uint32_t date, int start, int end) {
  Item e = store_test::withRoles(title, kRoleEvent);
  e.startDate = date;
  e.startTime = static_cast<uint16_t>(start);
  e.endTime = static_cast<uint16_t>(end);
  return store.createItem(e);
}

struct Day {
  CalendarDataSource source;
  CalendarLayout layout;
  CalendarLayoutInput in;

  Day(const PimStore& store, uint32_t date, int16_t scroll = 0) {
    source.build(store, calendarView(CalendarViewId::Day).range(date, Weekday::Monday), date, CalendarMode::Events,
                 kStoredTimes);
    in.area = kArea;
    in.date = date;
    in.today = date;
    in.source = &source;
    in.scroll = scroll;
    calendarView(CalendarViewId::Day).layout(in, layout);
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

TEST(PimCalendarDay, WeekdayStrip) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Day day(s.store, 20261207);  // Monday
  const std::vector<CalendarBox> strip = day.of(CalendarBox::Kind::DayHeader);
  ASSERT_EQ(strip.size(), 7u);
  EXPECT_EQ(strip[0].date, 20261207u);
  EXPECT_TRUE(strip[0].selected);
  EXPECT_TRUE(strip[0].today);
  EXPECT_EQ(strip[6].rect.x + strip[6].rect.width, 480);
  // Scenario "Weekday strip": Thursday is tapped.
  const CalendarBox* hit = calendarHit(day.layout, strip[3].rect.x + 5, strip[3].rect.y + 5);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::DayHeader);
  EXPECT_EQ(hit->date, 20261210u);
}

TEST(PimCalendarDay, UntimedRowsThenHours) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item holiday = store_test::withRoles("Holiday", kRoleEvent);
  holiday.startDate = 20270801;
  holiday.endDate = 20270808;
  holiday.allDay = true;
  ASSERT_TRUE(s.store.createItem(holiday));
  Day day(s.store, 20270803);

  const std::vector<CalendarBox> rows = day.of(CalendarBox::Kind::EntryRow);
  ASSERT_EQ(rows.size(), 1u);  // scenario "Multi-day event": at the top
  EXPECT_EQ(rows[0].rect.y, kArea.y + 48);
  const std::vector<CalendarBox> hours = day.of(CalendarBox::Kind::HourLine);
  ASSERT_FALSE(hours.empty());
  EXPECT_EQ(hours[0].minutes, 8 * 60);  // the default start
  EXPECT_EQ(hours[0].rect.y, rows[0].rect.y + 48);
  EXPECT_EQ(day.layout.contentHeight, 48 + 10 * 48);  // 08:00 to 18:00

  // Scenario "Tap an empty hour": the 14:00 line gives the time.
  const CalendarBox& two = hours[6];
  const CalendarBox* hit = calendarHit(day.layout, 300, two.rect.y + 2);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::HourLine);
  EXPECT_EQ(hit->minutes, 14 * 60);
  EXPECT_EQ(hit->date, 20270803u);
}

// Scenario "Early event": 06:30 is shown before 08:00.
TEST(PimCalendarDay, HoursGrowForEarlyAndLateEvents) {
  store_test::Device device;
  store_test::Device::Session s(device);
  ASSERT_TRUE(addEvent(s.store, "Early", 20270803, 6 * 60 + 30, 7 * 60));
  ASSERT_TRUE(addEvent(s.store, "Late", 20270803, 21 * 60, 22 * 60 + 15));
  Day day(s.store, 20270803);
  EXPECT_EQ(day.layout.contentHeight, (23 - 6) * 48);
  const std::vector<CalendarBox> hours = day.of(CalendarBox::Kind::HourLine);
  EXPECT_EQ(hours.front().minutes, 6 * 60);
  const std::vector<CalendarBox> blocks = day.of(CalendarBox::Kind::EventBlock);
  ASSERT_GE(blocks.size(), 1u);
  EXPECT_EQ(blocks[0].rect.y, hours[0].rect.y + 24);  // half past
  EXPECT_EQ(blocks[0].rect.height, 48);               // half an hour, drawn finger-sized
  EXPECT_EQ(blocks[0].rect.x, 64);                    // after the labels

  // Tapping the block opens the event, not the hour under it.
  const CalendarBox* hit = calendarHit(day.layout, 200, blocks[0].rect.y + 4);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::EventBlock);
  size_t count = 0;
  const CalendarEntry* entries = day.source.entries(20270803, count);
  EXPECT_EQ(s.store.summary(entries[hit->entry].item)->title, "Early");
}

TEST(PimCalendarDay, OverlappingEventsShareTheWidth) {
  store_test::Device device;
  store_test::Device::Session s(device);
  ASSERT_TRUE(addEvent(s.store, "A", 20270803, 9 * 60, 10 * 60));
  ASSERT_TRUE(addEvent(s.store, "B", 20270803, 9 * 60 + 30, 10 * 60 + 30));
  ASSERT_TRUE(addEvent(s.store, "C", 20270803, 11 * 60, 12 * 60));
  Day day(s.store, 20270803);
  const std::vector<CalendarBox> blocks = day.of(CalendarBox::Kind::EventBlock);
  ASSERT_EQ(blocks.size(), 3u);
  EXPECT_EQ(blocks[0].rect.x, 64);
  EXPECT_EQ(blocks[0].rect.width, 208);
  EXPECT_EQ(blocks[1].rect.x, 272);
  EXPECT_EQ(blocks[1].rect.x + blocks[1].rect.width, 480);
  EXPECT_EQ(blocks[2].rect.x, 64);  // alone again: the whole width
  EXPECT_EQ(blocks[2].rect.width, 416);
}

// Owner 2026-12-09: bars show the page before and after.
TEST(PimCalendarDay, PagesShowWholeRowsAndHours) {
  store_test::Device device;
  store_test::Device::Session s(device);
  ASSERT_TRUE(addEvent(s.store, "Long", 20270803, 8 * 60, 10 * 60));
  CalendarDataSource source;
  CalendarLayout layout;
  CalendarLayoutInput in;
  in.area = kArea;
  in.date = 20270803;
  in.source = &source;
  in.dayStartHour = 0;
  in.dayEndHour = 24;
  source.build(s.store, DateRange{20270803, 20270803}, 0, CalendarMode::Events, kStoredTimes);
  layoutDay(in, layout);
  // The first page: no bar above, a bar below; nine whole hours in 440 px.
  EXPECT_EQ(layout.scrollTop, kArea.y + 48);
  EXPECT_EQ(layout.scrollHeight, kArea.height - 48 - 48);
  EXPECT_EQ(layout.contentHeight, 24 * 48);
  EXPECT_EQ(layout.nextScroll, 9 * 48);  // 09:00 starts the next page
  const auto count = [&](CalendarBox::Kind kind) {
    size_t n = 0;
    for (const CalendarBox& b : layout.boxes) n += b.kind == kind;
    return n;
  };
  EXPECT_EQ(count(CalendarBox::Kind::PageUp), 0u);
  ASSERT_EQ(count(CalendarBox::Kind::PageDown), 1u);
  for (const CalendarBox& b : layout.boxes) {
    if (b.kind == CalendarBox::Kind::DayHeader) {
      EXPECT_EQ(b.rect.y, kArea.y);  // the strip stays
    } else if (b.kind == CalendarBox::Kind::PageDown) {
      EXPECT_EQ(b.rect.y, kArea.y + kArea.height - 48);
      EXPECT_EQ(b.rect.height, 48);
    } else {
      EXPECT_GE(b.rect.y, layout.scrollTop);
      EXPECT_LE(b.rect.y + b.rect.height, layout.scrollTop + layout.scrollHeight);
      if (b.kind == CalendarBox::Kind::HourLine) {
        EXPECT_EQ(b.rect.height, 48);
      }
    }
  }
  // The 08:00-10:00 event is cut at the page's end.
  const CalendarBox* block = calendarHit(layout, 300, layout.scrollTop + 8 * 48 + 10);
  ASSERT_NE(block, nullptr);
  EXPECT_EQ(block->kind, CalendarBox::Kind::EventBlock);
  EXPECT_TRUE(block->cut);
  EXPECT_EQ(block->minutes, 8 * 60);
  // Tapping the bar below gives the bar.
  const CalendarBox* down = calendarHit(layout, 200, kArea.y + kArea.height - 10);
  ASSERT_NE(down, nullptr);
  EXPECT_EQ(down->kind, CalendarBox::Kind::PageDown);

  // The next page has both bars and starts at 09:00 under the top one.
  in.scroll = layout.nextScroll;
  layoutDay(in, layout);
  EXPECT_EQ(count(CalendarBox::Kind::PageUp), 1u);
  EXPECT_EQ(layout.scrollTop, kArea.y + 96);
  EXPECT_EQ(layout.scrollHeight, kArea.height - 48 * 3);  // 392: eight hours
  const CalendarBox* hit = calendarHit(layout, 30, layout.scrollTop);
  ASSERT_NE(hit, nullptr);
  EXPECT_EQ(hit->kind, CalendarBox::Kind::HourLine);
  EXPECT_EQ(hit->minutes, 9 * 60);
  EXPECT_EQ(layout.nextScroll, 17 * 48);
  in.scroll = layout.nextScroll;
  layoutDay(in, layout);
  EXPECT_EQ(layout.nextScroll, 0);  // the last page: 17:00-24:00 fits in 440 px
  EXPECT_EQ(count(CalendarBox::Kind::PageDown), 0u);
  EXPECT_EQ(count(CalendarBox::Kind::PageUp), 1u);
}

// With every lane busy, the rest are counted on the last lane's block.
TEST(PimCalendarDay, FullLanesCountTheRest) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (int i = 0; i < 10; ++i) ASSERT_TRUE(addEvent(s.store, "Meeting", 20270803, 9 * 60, 10 * 60));
  Day day(s.store, 20270803);
  const std::vector<CalendarBox> blocks = day.of(CalendarBox::Kind::EventBlock);
  ASSERT_EQ(blocks.size(), 8u);  // 416 px: eight lanes of 52
  for (const CalendarBox& b : blocks) EXPECT_GE(b.rect.width, 48);
  EXPECT_EQ(blocks.back().more, 2);
}

TEST(PimCalendarDay, NearMidnightAndLongDays) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item late = store_test::withRoles("Late", kRoleEvent);
  late.startDate = 20270803;
  late.startTime = 23 * 60 + 45;  // no end
  ASSERT_TRUE(s.store.createItem(late));
  for (int i = 0; i < 800; ++i) {
    Item allDay = store_test::withRoles("All day", kRoleEvent);
    allDay.startDate = 20270803;
    allDay.allDay = true;
    ASSERT_TRUE(s.store.createItem(allDay));
  }
  CalendarDataSource source;
  CalendarLayout layout;
  CalendarLayoutInput in;
  in.area = kArea;
  in.date = 20270803;
  in.source = &source;
  source.build(s.store, DateRange{20270803, 20270803}, 0, CalendarMode::Events, kStoredTimes);
  layoutDay(in, layout);
  EXPECT_EQ(layout.contentHeight, 800 * 48 + (24 - 8) * 48);  // no int16 wrap
  EXPECT_EQ(layout.nextScroll, 9 * 48);                       // 440 px under the strip, less the bar below

  // The last page holds the 23:00 hour and the block, drawn 23:00-24:00.
  in.scroll = layout.contentHeight - 48;
  layoutDay(in, layout);
  const CalendarBox* block = nullptr;
  for (const CalendarBox& b : layout.boxes) {
    if (b.kind == CalendarBox::Kind::EventBlock) block = &b;
  }
  ASSERT_NE(block, nullptr);
  EXPECT_EQ(block->minutes, 23 * 60 + 45);
  EXPECT_EQ(block->rect.y, layout.scrollTop);
  EXPECT_EQ(block->rect.height, 48);
}

// Spec "Tasks of the day": a list of the day's tasks, with no hours.
TEST(PimCalendarDay, TasksHaveNoHours) {
  store_test::Device device;
  store_test::Device::Session s(device);
  for (const char* title : {"Archive", "Bins"}) {
    Item task = store_test::withRoles(title, kRoleTask);
    task.dueDate = 20270803;
    ASSERT_TRUE(s.store.createItem(task));
  }
  CalendarDataSource source;
  source.build(s.store, DateRange{20270802, 20270808}, 20270803, CalendarMode::Tasks, kStoredTimes);
  CalendarLayout layout;
  CalendarLayoutInput in;
  in.area = kArea;
  in.date = 20270803;
  in.source = &source;
  in.hours = false;
  layoutDay(in, layout);
  int rows = 0;
  for (const CalendarBox& b : layout.boxes) {
    EXPECT_NE(b.kind, CalendarBox::Kind::HourLine);
    if (b.kind == CalendarBox::Kind::EntryRow) {
      ++rows;
      EXPECT_EQ(b.rect.x, 0);
      EXPECT_EQ(b.rect.width, 480);
    }
  }
  EXPECT_EQ(rows, 2);
  EXPECT_EQ(layout.contentHeight, 2 * kMinTouchSize);
}
