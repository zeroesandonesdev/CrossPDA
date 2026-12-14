#pragma once

// The date picker's layout (spec pim-text-entry "Date picker", design D40):
// a row of years (this year, next year, Other...), the twelve months in two
// rows of six, then the chosen month's days six to a row. Every box is at
// least kMinTouchSize square-ish, sized for fingers. Pure: the screen draws
// the boxes and asks datePickerHit() what a tap hit.
#include <cstdint>

#include "PimFrameLayout.h"

namespace pim::ui {

constexpr int kPickerYears = 3;  // this year, next year, Other...
constexpr int kPickerMonthColumns = 6;
constexpr int kPickerDayColumns = 6;
constexpr int kPickerDayRows = 6;  // 31 days, six to a row

struct DatePickerLayout {
  FrameRect years[kPickerYears];
  FrameRect months[12];
  FrameRect days[31];  // day 1 first; only the month's days are drawn
};

// Lays the picker out in `area`. False (and `out` unusable) if the rows
// would be shorter than kMinTouchSize or the columns narrower.
bool layoutDatePicker(FrameRect area, DatePickerLayout& out);

struct PickerHit {
  enum class Kind : uint8_t { None, Year, Month, Day };
  Kind kind = Kind::None;
  int index = 0;  // Year: 0-2 (2 is Other...); Month: 1-12; Day: 1-31
};

// What a tap at (x, y) hit. Days past `dayCount` (the month's length) are
// not hit.
PickerHit datePickerHit(const DatePickerLayout& layout, int dayCount, int16_t x, int16_t y);

// `day` kept within `month` of `year` (31 in April becomes 30).
int clampDay(int year, int month, int day);

// The years Other... offers: `thisYear` - kPickerYearsBack to `thisYear` +
// kPickerYearsAhead, oldest first.
constexpr int kPickerYearsBack = 50;
constexpr int kPickerYearsAhead = 20;
constexpr int kPickerYearChoices = kPickerYearsBack + 1 + kPickerYearsAhead;
inline int pickerYearAt(const int thisYear, const int index) { return thisYear - kPickerYearsBack + index; }

}  // namespace pim::ui
