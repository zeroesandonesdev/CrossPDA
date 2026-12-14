#pragma once

// A date typed on the number pad (spec pim-text-entry "Dates typed on a
// number pad"): the digits fill the pattern of the user's date order, and
// the separators come by themselves.
//   order            pattern      OK after
//   day-month-year   DD/MM/YYYY   4 (no year), 6 (two-digit year) or 8 digits
//   month-day-year   MM/DD/YYYY   the same
//   year-month-day   YYYY-MM-DD   8 digits
// The typed text is read by parseTypedDate() or parseContactDate(), which
// decide what a missing or two-digit year means.
#include <cstddef>

#include "PimSettings.h"

namespace pim::ui {

constexpr size_t kDateDigits = 8;
constexpr size_t kDatePatternSize = 11;  // "DD/MM/YYYY" and its NUL

// "DD/MM/YYYY", "MM/DD/YYYY" or "YYYY-MM-DD".
const char* datePattern(DateOrder order);

// The digits laid into the pattern, with a separator before each digit that
// starts a part: "2403" is "24/03". Digits past kDateDigits are dropped.
// Returns the length written (cut to fit `size`). The pattern's remaining
// letters are datePattern(order) + that length.
size_t fillDatePattern(DateOrder order, const char* digits, size_t count, char* out, size_t size);

// Whether `digit` may follow `digits` (count of them): no month above 12 or
// day above 31, no month or day 00, no day past the month's end once both
// are typed, and no four-digit year before 1900. 29 February waits for a
// four-digit year; a two-digit one is left to the parser.
bool dateDigitFits(DateOrder order, const char* digits, size_t count, char digit);

// Whether `count` digits make a date OK can take (see the table above).
bool dateDigitsComplete(DateOrder order, size_t count);

// The digits of `text` (a date as formatDate() writes it), at most
// kDateDigits; the rest are dropped. Returns how many were written to `out`.
size_t dateDigitsOf(const char* text, size_t length, char* out);

}  // namespace pim::ui
