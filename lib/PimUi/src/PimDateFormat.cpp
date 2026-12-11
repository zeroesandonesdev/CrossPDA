#include "PimDateFormat.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>

namespace pim::ui {

constexpr DateNames kEnglishDateNames = {
    {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"},
    {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},
    "AM",
    "PM",
};

namespace {

// snprintf's result clamped to what was written.
size_t written(int result, size_t size) {
  if (result < 0 || size == 0) return 0;
  return static_cast<size_t>(result) < size ? static_cast<size_t>(result) : size - 1;
}

}  // namespace

size_t formatTime(char* out, size_t size, uint16_t minutes, bool clock24h, const DateNames& names) {
  const int hour = (minutes / 60) % 24;
  const int minute = minutes % 60;
  if (clock24h) return written(snprintf(out, size, "%02d:%02d", hour, minute), size);
  const int hour12 = hour % 12 == 0 ? 12 : hour % 12;
  return written(snprintf(out, size, "%d:%02d %s", hour12, minute, hour < 12 ? names.am : names.pm), size);
}

size_t formatDate(char* out, size_t size, uint32_t date, DateStyle style, DateOrder order, const DateNames& names) {
  const int year = static_cast<int>(date / 10000);
  const int month = static_cast<int>(date / 100 % 100);
  const int day = static_cast<int>(date % 100);
  // A date with no year may be 29 February, so check it against a leap year.
  if (month < 1 || month > 12 || day < 1 || day > daysInMonth(year == 0 ? 2000 : year, month)) {
    return written(snprintf(out, size, "?"), size);
  }
  const char* monthName = names.months[month - 1];

  // No year: no weekday either, and every style shows just the day and month.
  if (year == 0) {
    if (style == DateStyle::Numeric && order == DateOrder::DayMonthYear) {
      return written(snprintf(out, size, "%02d/%02d", day, month), size);
    }
    if (style == DateStyle::Numeric && order == DateOrder::MonthDayYear) {
      return written(snprintf(out, size, "%02d/%02d", month, day), size);
    }
    style = DateStyle::DayMonth;
  }
  const char* weekday = year == 0 ? "" : names.weekdays[weekdayOf(date)];

  switch (order) {
    case DateOrder::DayMonthYear:
      switch (style) {
        case DateStyle::Short:
          return written(snprintf(out, size, "%s %d %s", weekday, day, monthName), size);
        case DateStyle::DayMonth:
          return written(snprintf(out, size, "%d %s", day, monthName), size);
        case DateStyle::Long:
          return written(snprintf(out, size, "%s %d %s %d", weekday, day, monthName, year), size);
        case DateStyle::Numeric:
          return written(snprintf(out, size, "%02d/%02d/%04d", day, month, year), size);
        case DateStyle::Date:
          return written(snprintf(out, size, "%d %s %d", day, monthName, year), size);
      }
      break;
    case DateOrder::MonthDayYear:
      switch (style) {
        case DateStyle::Short:
          return written(snprintf(out, size, "%s %s %d", weekday, monthName, day), size);
        case DateStyle::DayMonth:
          return written(snprintf(out, size, "%s %d", monthName, day), size);
        case DateStyle::Long:
          return written(snprintf(out, size, "%s %s %d, %d", weekday, monthName, day, year), size);
        case DateStyle::Numeric:
          return written(snprintf(out, size, "%02d/%02d/%04d", month, day, year), size);
        case DateStyle::Date:
          return written(snprintf(out, size, "%s %d, %d", monthName, day, year), size);
      }
      break;
    case DateOrder::YearMonthDay:
      switch (style) {
        case DateStyle::Short:
          return written(snprintf(out, size, "%s %02d-%02d", weekday, month, day), size);
        case DateStyle::DayMonth:
          return written(snprintf(out, size, "%02d-%02d", month, day), size);
        case DateStyle::Long:
          return written(snprintf(out, size, "%s %04d-%02d-%02d", weekday, year, month, day), size);
        case DateStyle::Numeric:
        case DateStyle::Date:
          return written(snprintf(out, size, "%04d-%02d-%02d", year, month, day), size);
      }
      break;
  }
  return written(snprintf(out, size, "?"), size);
}

uint32_t startOfWeek(uint32_t date, Weekday first) {
  // weekdayOf: 0 = Monday; Weekday: 1 = Monday.
  const int offset = (weekdayOf(date) - (static_cast<int>(first) - 1) + 7) % 7;
  return addDays(date, -offset);
}

uint32_t yearlyDate(uint16_t monthDay, int year) {
  const int month = monthDay / 100;
  if (month < 1 || month > 12 || monthDay % 100 == 0) return 0;
  const int day = std::min(monthDay % 100, daysInMonth(year, month));
  return static_cast<uint32_t>(year * 10000 + month * 100 + day);
}

Weekday weekdayInColumn(int column, Weekday first) {
  return static_cast<Weekday>(((static_cast<int>(first) - 1 + column) % 7 + 7) % 7 + 1);
}

}  // namespace pim::ui
