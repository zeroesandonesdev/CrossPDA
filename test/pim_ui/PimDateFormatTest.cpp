#include <gtest/gtest.h>

#include <string>
#include <tuple>

#include "PimDateFormat.h"

using namespace pim::ui;

namespace {

constexpr uint32_t kSat6Dec2025 = 20251206;

std::string timeText(uint16_t minutes, bool clock24h) {
  char buf[kDateTextSize];
  formatTime(buf, sizeof(buf), minutes, clock24h, kEnglishDateNames);
  return buf;
}

std::string dateText(uint32_t date, DateStyle style, DateOrder order) {
  char buf[kDateTextSize];
  formatDate(buf, sizeof(buf), date, style, order, kEnglishDateNames);
  return buf;
}

}  // namespace

// Every combination of the three format settings (spec pim-appearance,
// "Date and time formats are user settings"): 2 clocks x 7 first days x 3 orders.
class DateFormatCombination : public ::testing::TestWithParam<std::tuple<bool, int, int>> {};

TEST_P(DateFormatCombination, FollowsEverySetting) {
  const bool clock24h = std::get<0>(GetParam());
  const Weekday first = static_cast<Weekday>(std::get<1>(GetParam()));
  const DateOrder order = static_cast<DateOrder>(std::get<2>(GetParam()));

  // Time depends only on the clock setting.
  EXPECT_EQ(timeText(14 * 60 + 32, clock24h), clock24h ? "14:32" : "2:32 PM");

  // Dates depend only on the order.
  static const char* kShort[] = {"Sat 6 Dec", "Sat Dec 6", "Sat 12-06"};
  static const char* kDayMonth[] = {"6 Dec", "Dec 6", "12-06"};
  static const char* kLong[] = {"Sat 6 Dec 2025", "Sat Dec 6, 2025", "Sat 2025-12-06"};
  static const char* kNumeric[] = {"06/12/2025", "12/06/2025", "2025-12-06"};
  static const char* kDate[] = {"6 Dec 2025", "Dec 6, 2025", "2025-12-06"};
  const int o = static_cast<int>(order);
  EXPECT_EQ(dateText(kSat6Dec2025, DateStyle::Short, order), kShort[o]);
  EXPECT_EQ(dateText(kSat6Dec2025, DateStyle::DayMonth, order), kDayMonth[o]);
  EXPECT_EQ(dateText(kSat6Dec2025, DateStyle::Long, order), kLong[o]);
  EXPECT_EQ(dateText(kSat6Dec2025, DateStyle::Numeric, order), kNumeric[o]);
  EXPECT_EQ(dateText(kSat6Dec2025, DateStyle::Date, order), kDate[o]);

  // The week of Saturday 6 December 2025 starts on the chosen day.
  static const uint32_t kWeekStart[] = {20251201, 20251202, 20251203, 20251204, 20251205, 20251206, 20251130};
  EXPECT_EQ(startOfWeek(kSat6Dec2025, first), kWeekStart[static_cast<int>(first) - 1]);
  EXPECT_EQ(weekdayInColumn(0, first), first);
  EXPECT_EQ(static_cast<int>(weekdayInColumn(6, first)), (static_cast<int>(first) + 5) % 7 + 1);
}

INSTANTIATE_TEST_SUITE_P(AllSettings, DateFormatCombination,
                         ::testing::Combine(::testing::Bool(), ::testing::Range(1, 8), ::testing::Range(0, 3)));

// Spec defaults: 24-hour, Monday, day-month-year.
TEST(DateFormat, DefaultsGiveTheSpecExample) {
  const AppearanceSettings defaults;
  EXPECT_EQ(timeText(14 * 60 + 32, defaults.clock24h), "14:32");
  EXPECT_EQ(dateText(kSat6Dec2025, DateStyle::Short, defaults.dateOrder), "Sat 6 Dec");
  EXPECT_EQ(startOfWeek(kSat6Dec2025, defaults.firstWeekday), 20251201u);
  EXPECT_EQ(timeText(13 * 60, defaults.clock24h), "13:00");
}

TEST(DateFormat, TimeEdges) {
  EXPECT_EQ(timeText(0, true), "00:00");
  EXPECT_EQ(timeText(9 * 60 + 5, true), "09:05");
  EXPECT_EQ(timeText(1439, true), "23:59");
  EXPECT_EQ(timeText(0, false), "12:00 AM");
  EXPECT_EQ(timeText(9 * 60 + 5, false), "9:05 AM");
  EXPECT_EQ(timeText(12 * 60, false), "12:00 PM");
  EXPECT_EQ(timeText(23 * 60 + 59, false), "11:59 PM");
}

TEST(DateFormat, DateWithoutYearHasNoWeekdayOrYear) {
  const uint32_t birthday = 314;  // 0000-03-14
  EXPECT_EQ(dateText(birthday, DateStyle::Short, DateOrder::DayMonthYear), "14 Mar");
  EXPECT_EQ(dateText(birthday, DateStyle::Long, DateOrder::MonthDayYear), "Mar 14");
  EXPECT_EQ(dateText(birthday, DateStyle::Numeric, DateOrder::DayMonthYear), "14/03");
  EXPECT_EQ(dateText(birthday, DateStyle::Numeric, DateOrder::MonthDayYear), "03/14");
  EXPECT_EQ(dateText(birthday, DateStyle::Numeric, DateOrder::YearMonthDay), "03-14");
}

TEST(DateFormat, ColumnsWrapBothWays) {
  EXPECT_EQ(weekdayInColumn(1, Weekday::Sunday), Weekday::Monday);
  EXPECT_EQ(weekdayInColumn(-1, Weekday::Monday), Weekday::Sunday);
}

TEST(DateFormat, WeekStartAcrossMonthAndYear) {
  // Thursday 1 January 2026; a Monday week starts in the old year.
  EXPECT_EQ(startOfWeek(20260101, Weekday::Monday), 20251229u);
  EXPECT_EQ(startOfWeek(20260101, Weekday::Sunday), 20251228u);
  EXPECT_EQ(startOfWeek(20260101, Weekday::Thursday), 20260101u);
}

TEST(DateFormat, InvalidDateAndShortBuffer) {
  EXPECT_EQ(dateText(20251300, DateStyle::Short, DateOrder::DayMonthYear), "?");
  EXPECT_EQ(dateText(20250231, DateStyle::Short, DateOrder::DayMonthYear), "?");
  EXPECT_EQ(dateText(20250229, DateStyle::Short, DateOrder::DayMonthYear), "?");
  EXPECT_EQ(dateText(20240229, DateStyle::DayMonth, DateOrder::DayMonthYear), "29 Feb");
  EXPECT_EQ(dateText(229, DateStyle::DayMonth, DateOrder::DayMonthYear), "29 Feb");  // no year
  char small[6];
  const size_t n =
      formatDate(small, sizeof(small), kSat6Dec2025, DateStyle::Long, DateOrder::DayMonthYear, kEnglishDateNames);
  EXPECT_EQ(n, 5u);
  EXPECT_STREQ(small, "Sat 6");
}
