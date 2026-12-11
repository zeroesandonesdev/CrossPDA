#pragma once

// Date and time text for the organiser screens, following the user's formats
// (spec pim-appearance, "Date and time formats are user settings"). Writes into
// the caller's buffer, so a redraw allocates nothing.
//
// Date styles, for Saturday 6 December 2025:
//   order            Short       DayMonth  Long              Numeric     Date
//   day-month-year   Sat 6 Dec   6 Dec     Sat 6 Dec 2025    06/12/2025  6 Dec 2025
//   month-day-year   Sat Dec 6   Dec 6     Sat Dec 6, 2025   12/06/2025  Dec 6, 2025
//   year-month-day   Sat 12-06   12-06     Sat 2025-12-06    2025-12-06  2025-12-06
// A date with year 0000 (a birthday with no year) has no weekday and no year.
#include <cstddef>
#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

// Abbreviated names; weekdays start at Monday.
struct DateNames {
  const char* weekdays[7];
  const char* months[12];
  const char* am;
  const char* pm;
};
extern const DateNames kEnglishDateNames;

enum class DateStyle : uint8_t { Short, DayMonth, Long, Numeric, Date };

// Fits every style with names up to 8 bytes (bytes, not characters: UTF-8).
constexpr size_t kDateTextSize = 32;

// minutes: since local midnight, 0-1439. 24-hour "09:05"; 12-hour "9:05 AM", as HalClock::formatTime.
// Both return the length written (truncated to fit).
size_t formatTime(char* out, size_t size, uint16_t minutes, bool clock24h, const DateNames& names);
// date: YYYYMMDD.
size_t formatDate(char* out, size_t size, uint32_t date, DateStyle style, DateOrder order, const DateNames& names);

// The date the week containing `date` starts on, for the user's first day.
uint32_t startOfWeek(uint32_t date, Weekday first);
// The weekday shown in week-view column 0-6.
Weekday weekdayInColumn(int column, Weekday first);

// A birthday or anniversary (month * 100 + day) in `year`, as YYYYMMDD; a day
// past the month's end (29 February in a common year) falls on its last day.
// 0 if the month or day is not valid.
uint32_t yearlyDate(uint16_t monthDay, int year);

}  // namespace pim::ui
