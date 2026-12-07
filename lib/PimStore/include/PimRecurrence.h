#pragma once

#include <cstddef>
#include <cstdint>

#include "PimMemory.h"

namespace pim {

// Dates are YYYYMMDD numbers (docs/pim-record-format.md, "Value types").
// A day number counts days from 1970-01-01, so date arithmetic is simple.
int32_t dayNumber(uint32_t date);
uint32_t dateFromDay(int32_t day);
int weekdayOf(uint32_t date);  // 0 = Monday ... 6 = Sunday
uint32_t addDays(uint32_t date, int32_t days);
int daysInMonth(int year, int month);

// The repeat patterns of spec pim-recurrence, as iCalendar RRULE text using
// only FREQ, INTERVAL, BYDAY, BYMONTHDAY and UNTIL (design D9).
struct RepeatRule {
  enum class Freq : uint8_t { Daily, Weekly, Monthly, Yearly };

  Freq freq = Freq::Daily;
  uint8_t interval = 1;    // 1-99
  uint8_t weekdays = 0;    // weekly: bit 0 = Monday ... bit 6 = Sunday; 0 = the start's weekday
  uint8_t monthDay = 0;    // monthly: 1-31; 0 = not used
  uint8_t ordinal = 0;     // monthly: the 1st-4th `ordinalDay`; 0 = not used
  uint8_t ordinalDay = 0;  // 0 = Monday ... 6 = Sunday
  uint32_t until = 0;      // last possible date, included; 0 = for ever

  bool operator==(const RepeatRule&) const = default;
};

// Returns false for anything outside the supported subset.
bool parseRule(const char* text, size_t len, RepeatRule& out);
// The longest text formatRule() writes, plus its NUL (80 characters, e.g.
// weekly, interval 99, all seven days, with UNTIL).
constexpr size_t kMaxRuleText = 96;
// Writes the rule in a fixed order: FREQ;INTERVAL;BYDAY;BYMONTHDAY;UNTIL,
// leaving out INTERVAL=1 and unused parts. Returns 0 if `outLen` is too small.
size_t formatRule(const RepeatRule& rule, char* out, size_t outLen);

// Calls `visit(date)` for each occurrence start of a series starting on
// `start`, in order, whose days [date, date + spanDays] overlap [from, to].
// `excluded` dates (sorted or not) are skipped. Stops early if `visit`
// returns false. Returns false if the rule can't produce dates from `start`.
template <typename Visit>
bool forEachOccurrence(const RepeatRule& rule, uint32_t start, uint32_t spanDays, uint32_t from, uint32_t to,
                       const uint32_t* excluded, size_t excludedCount, Visit visit);

// The next occurrence on or after `date` (0 if none).
uint32_t nextOccurrence(const RepeatRule& rule, uint32_t start, uint32_t date);
// The latest occurrence on or before `date` (0 if none).
uint32_t previousOccurrence(const RepeatRule& rule, uint32_t start, uint32_t date);

namespace detail {
// Steps through the occurrences of one rule from a given lower bound.
class OccurrenceWalker {
 public:
  OccurrenceWalker(const RepeatRule& rule, uint32_t start, uint32_t lowerBound);
  // The next occurrence start, or 0 when the series has ended.
  uint32_t next();

 private:
  bool fillPeriod();  // dates of the current period into `pending`

  RepeatRule rule;
  uint32_t start;
  int32_t startDay;
  uint32_t lowerBound;
  int64_t period = 0;  // days, weeks, months or years since the start's period
  uint32_t pending[7] = {};
  int pendingCount = 0;
  int pendingIndex = 0;
  int emptyPeriods = 0;
  bool started = false;
};
}  // namespace detail

template <typename Visit>
bool forEachOccurrence(const RepeatRule& rule, uint32_t start, uint32_t spanDays, uint32_t from, uint32_t to,
                       const uint32_t* excluded, size_t excludedCount, Visit visit) {
  if (start == 0 || to < from) return start != 0;
  // An occurrence that starts spanDays before `from` still overlaps it.
  const uint32_t lower = dayNumber(from) - static_cast<int32_t>(spanDays) > dayNumber(start)
                             ? addDays(from, -static_cast<int32_t>(spanDays))
                             : start;
  detail::OccurrenceWalker walker(rule, start, lower);
  for (uint32_t date = walker.next(); date != 0 && date <= to; date = walker.next()) {
    bool skip = false;
    for (size_t i = 0; i < excludedCount && !skip; ++i) skip = excluded[i] == date;
    if (!skip && !visit(date)) break;
  }
  return true;
}

}  // namespace pim
