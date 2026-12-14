#include "PimDateEntry.h"

#include <PimRecurrence.h>

#include <algorithm>

namespace pim::ui {

namespace {

// Where each part starts in the digits, and how long it is.
struct Part {
  uint8_t start;
  uint8_t length;
};
struct Parts {
  Part day;
  Part month;
  Part year;
};

Parts partsOf(const DateOrder order) {
  switch (order) {
    case DateOrder::MonthDayYear:
      return Parts{{2, 2}, {0, 2}, {4, 4}};
    case DateOrder::YearMonthDay:
      return Parts{{6, 2}, {4, 2}, {0, 4}};
    case DateOrder::DayMonthYear:
      break;
  }
  return Parts{{0, 2}, {2, 2}, {4, 4}};
}

// The part's value if all its digits are there, else -1.
int partValue(const Part part, const char* digits, const size_t count) {
  if (count < static_cast<size_t>(part.start + part.length)) return -1;
  int value = 0;
  for (int i = 0; i < part.length; ++i) value = value * 10 + (digits[part.start + i] - '0');
  return value;
}

}  // namespace

const char* datePattern(const DateOrder order) {
  switch (order) {
    case DateOrder::MonthDayYear:
      return "MM/DD/YYYY";
    case DateOrder::YearMonthDay:
      return "YYYY-MM-DD";
    case DateOrder::DayMonthYear:
      break;
  }
  return "DD/MM/YYYY";
}

size_t fillDatePattern(const DateOrder order, const char* digits, size_t count, char* out, const size_t size) {
  if (size == 0) return 0;
  const char* pattern = datePattern(order);
  count = std::min(count, kDateDigits);
  size_t written = 0;
  size_t used = 0;
  for (const char* p = pattern; *p != '\0' && used < count && written + 1 < size; ++p) {
    out[written++] = (*p == '/' || *p == '-') ? *p : digits[used++];
  }
  out[written] = '\0';
  return written;
}

bool dateDigitFits(const DateOrder order, const char* digits, const size_t count, const char digit) {
  if (digit < '0' || digit > '9' || count >= kDateDigits) return false;
  char next[kDateDigits];
  std::copy(digits, digits + count, next);
  next[count] = digit;
  const size_t typed = count + 1;
  const Parts parts = partsOf(order);
  // The first digit of a two-digit part limits what it can become.
  const auto firstOf = [&](const Part part) { return typed == part.start + 1u ? digit - '0' : -1; };
  if (firstOf(parts.month) > 1 || firstOf(parts.day) > 3) return false;
  const int month = partValue(parts.month, next, typed);
  const int day = partValue(parts.day, next, typed);
  const int year = partValue(parts.year, next, typed);  // four digits only
  if (month == 0 || month > 12 || day == 0 || day > 31 || (year >= 0 && year < 1900)) return false;
  // Until the year is in, 2000 (a leap year) lets 29 February through.
  const int monthDays = month > 0 ? daysInMonth(year >= 0 ? year : 2000, month) : 31;
  if (firstOf(parts.day) * 10 > monthDays) return false;  // 3 in February
  return day < 0 || day <= monthDays;
}

bool dateDigitsComplete(const DateOrder order, const size_t count) {
  if (order == DateOrder::YearMonthDay) return count == kDateDigits;
  return count == 4 || count == 6 || count == kDateDigits;
}

size_t dateDigitsOf(const char* text, const size_t length, char* out) {
  size_t count = 0;
  for (size_t i = 0; i < length && count < kDateDigits; ++i) {
    if (text[i] >= '0' && text[i] <= '9') out[count++] = text[i];
  }
  return count;
}

}  // namespace pim::ui
