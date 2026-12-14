// The date picker's layout and dates (pim-apps-ui 20.4).
#include <PimDatePicker.h>
#include <PimFrameLayout.h>
#include <PimRecurrence.h>
#include <gtest/gtest.h>

using namespace pim;
using namespace pim::ui;

namespace {

int bottom(const FrameRect& r) { return r.y + r.height; }
int right(const FrameRect& r) { return r.x + r.width; }

bool overlaps(const FrameRect& a, const FrameRect& b) {
  return a.x < right(b) && b.x < right(a) && a.y < bottom(b) && b.y < bottom(a);
}

void expectFingerSized(const FrameRect& r, const FrameRect& area) {
  EXPECT_GE(r.width, kMinTouchSize);
  EXPECT_GE(r.height, kMinTouchSize);
  EXPECT_GE(r.x, area.x);
  EXPECT_GE(r.y, area.y);
  EXPECT_LE(right(r), right(area));
  EXPECT_LE(bottom(r), bottom(area));
}

}  // namespace

TEST(PimDatePicker, DaysInMonthAndLeapYears) {
  EXPECT_EQ(daysInMonth(2027, 1), 31);
  EXPECT_EQ(daysInMonth(2027, 2), 28);
  EXPECT_EQ(daysInMonth(2028, 2), 29);
  EXPECT_EQ(daysInMonth(2100, 2), 28);  // a century is not a leap year...
  EXPECT_EQ(daysInMonth(2000, 2), 29);  // ...unless it divides by 400
  EXPECT_EQ(daysInMonth(2027, 4), 30);
  EXPECT_EQ(daysInMonth(2027, 12), 31);
}

TEST(PimDatePicker, DayKeptWithinTheMonth) {
  EXPECT_EQ(clampDay(2027, 4, 31), 30);
  EXPECT_EQ(clampDay(2027, 2, 30), 28);
  EXPECT_EQ(clampDay(2028, 2, 30), 29);
  EXPECT_EQ(clampDay(2027, 3, 14), 14);
  EXPECT_EQ(clampDay(2027, 3, 0), 1);
}

// The X4 Pro's content area (480 x 800 portrait).
TEST(PimDatePicker, LayoutFitsTheContentAreaForFingers) {
  const PimFrame frame = pimFrame(480, 800);
  DatePickerLayout layout;
  ASSERT_TRUE(layoutDatePicker(frame.content, layout));
  for (const FrameRect& r : layout.years) expectFingerSized(r, frame.content);
  for (const FrameRect& r : layout.months) expectFingerSized(r, frame.content);
  for (const FrameRect& r : layout.days) expectFingerSized(r, frame.content);
  // Nothing overlaps, and each section is below the one before.
  const FrameRect* all[3 + 12 + 31];
  int n = 0;
  for (const FrameRect& r : layout.years) all[n++] = &r;
  for (const FrameRect& r : layout.months) all[n++] = &r;
  for (const FrameRect& r : layout.days) all[n++] = &r;
  for (int i = 0; i < n; ++i) {
    for (int j = i + 1; j < n; ++j) EXPECT_FALSE(overlaps(*all[i], *all[j])) << i << " " << j;
  }
  EXPECT_LT(bottom(layout.years[0]), layout.months[0].y);
  EXPECT_LT(bottom(layout.months[11]), layout.days[0].y);
  // Six months, then six days, to a row.
  EXPECT_EQ(layout.months[5].y, layout.months[0].y);
  EXPECT_GT(layout.months[6].y, layout.months[0].y);
  EXPECT_EQ(layout.days[5].y, layout.days[0].y);
  EXPECT_EQ(layout.days[30].x, layout.days[0].x);  // 31 starts the sixth row
}

TEST(PimDatePicker, TooSmallAnAreaIsRefused) {
  DatePickerLayout layout;
  EXPECT_FALSE(layoutDatePicker(FrameRect{0, 0, 480, 300}, layout));
  EXPECT_FALSE(layoutDatePicker(FrameRect{0, 0, 200, 584}, layout));
}

// Spec "Picking a date next year": 2027, then Mar, then 14.
TEST(PimDatePicker, TapsFindYearMonthAndDay) {
  const PimFrame frame = pimFrame(480, 800);
  DatePickerLayout layout;
  ASSERT_TRUE(layoutDatePicker(frame.content, layout));
  const auto centre = [](const FrameRect& r, int16_t& x, int16_t& y) {
    x = static_cast<int16_t>(r.x + r.width / 2);
    y = static_cast<int16_t>(r.y + r.height / 2);
  };
  int16_t x = 0;
  int16_t y = 0;
  centre(layout.years[1], x, y);
  PickerHit hit = datePickerHit(layout, 31, x, y);
  EXPECT_EQ(hit.kind, PickerHit::Kind::Year);
  EXPECT_EQ(hit.index, 1);
  centre(layout.months[2], x, y);
  hit = datePickerHit(layout, 31, x, y);
  EXPECT_EQ(hit.kind, PickerHit::Kind::Month);
  EXPECT_EQ(hit.index, 3);
  centre(layout.days[13], x, y);
  hit = datePickerHit(layout, daysInMonth(2027, 3), x, y);
  EXPECT_EQ(hit.kind, PickerHit::Kind::Day);
  EXPECT_EQ(hit.index, 14);
  // A day the month doesn't have, and the gaps, hit nothing.
  centre(layout.days[29], x, y);
  EXPECT_EQ(datePickerHit(layout, daysInMonth(2027, 2), x, y).kind, PickerHit::Kind::None);
  EXPECT_EQ(datePickerHit(layout, 31, static_cast<int16_t>(right(layout.days[0]) + 1), layout.days[0].y).kind,
            PickerHit::Kind::None);
}

TEST(PimDatePicker, OtherYearsSpanBackAndAhead) {
  EXPECT_EQ(pickerYearAt(2026, 0), 1976);
  EXPECT_EQ(pickerYearAt(2026, kPickerYearsBack), 2026);
  EXPECT_EQ(pickerYearAt(2026, kPickerYearChoices - 1), 2046);
}
