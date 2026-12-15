#include "PimDateEntry.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <cstring>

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

Parts partsOf(const DateOrder order, const bool noYear) {
  if (noYear) {  // no year part: its start is past every digit
    return order == DateOrder::DayMonthYear ? Parts{{0, 2}, {2, 2}, {kDateDigits, 0}}
                                            : Parts{{2, 2}, {0, 2}, {kDateDigits, 0}};
  }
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
  if (part.length == 0 || count < static_cast<size_t>(part.start + part.length)) return -1;
  int value = 0;
  for (int i = 0; i < part.length; ++i) value = value * 10 + (digits[part.start + i] - '0');
  return value;
}

}  // namespace

const char* datePattern(const DateOrder order, const bool noYear) {
  if (noYear) {
    switch (order) {
      case DateOrder::MonthDayYear:
        return "MM/DD";
      case DateOrder::YearMonthDay:
        return "MM-DD";
      case DateOrder::DayMonthYear:
        break;
    }
    return "DD/MM";
  }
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

size_t dateDigitLimit(const bool noYear) { return noYear ? 4 : kDateDigits; }

size_t digitsKeptWithoutYear(const DateOrder order, const size_t count) {
  return order == DateOrder::YearMonthDay ? 0 : std::min<size_t>(count, 4);
}

const char* datePatternRest(const DateOrder order, const bool noYear, const size_t filled) {
  const char* pattern = datePattern(order, noYear);
  return pattern + std::min(filled, strlen(pattern));
}

size_t fillDatePattern(const DateOrder order, const char* digits, size_t count, char* out, const size_t size,
                       const bool noYear) {
  if (size == 0) return 0;
  const char* pattern = datePattern(order, noYear);
  count = std::min(count, dateDigitLimit(noYear));
  size_t written = 0;
  size_t used = 0;
  for (const char* p = pattern; *p != '\0' && used < count && written + 1 < size; ++p) {
    out[written++] = (*p == '/' || *p == '-') ? *p : digits[used++];
  }
  out[written] = '\0';
  return written;
}

bool dateDigitFits(const DateOrder order, const char* digits, const size_t count, const char digit,
                   const bool noYear) {
  if (digit < '0' || digit > '9' || count >= dateDigitLimit(noYear)) return false;
  char next[kDateDigits];
  std::copy(digits, digits + count, next);
  next[count] = digit;
  const size_t typed = count + 1;
  const Parts parts = partsOf(order, noYear);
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

bool dateDigitsComplete(const DateOrder order, const size_t count, const bool noYear) {
  if (noYear) return count == 4;
  if (order == DateOrder::YearMonthDay) return count == kDateDigits;
  return count == 4 || count == 6 || count == kDateDigits;
}

size_t startingDateDigits(const DateOrder order, const char* text, const size_t length, const bool canLeaveYear,
                          char* digits, bool& noYear) {
  char shown[kDateDigits];
  const size_t count = dateDigitsOf(text, length, shown);
  const auto fits = [&](const bool withoutYear) {
    size_t typed = 0;
    while (typed < count && dateDigitFits(order, digits, typed, shown[typed], withoutYear)) {
      digits[typed] = shown[typed];
      ++typed;
    }
    return typed == count && dateDigitsComplete(order, typed, withoutYear);
  };
  // Four digits are a day and month in every order (a year alone isn't a
  // date), so with the key a year-less date opens with No year on.
  noYear = canLeaveYear && count == dateDigitLimit(true) && fits(true);
  if (noYear || fits(false)) return count;
  return 0;
}

size_t dateDigitsOf(const char* text, const size_t length, char* out) {
  size_t count = 0;
  for (size_t i = 0; i < length && count < kDateDigits; ++i) {
    if (text[i] >= '0' && text[i] <= '9') out[count++] = text[i];
  }
  return count;
}

}  // namespace pim::ui
