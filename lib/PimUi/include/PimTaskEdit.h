#pragma once

// Task editing in the task view (pim-apps-ui design D27): the repeat
// choices, quick due dates and typed dates.
#include <PimItem.h>

#include <cstddef>
#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

// The simple rule picker. Weekdays is "Every X day": weekly on the ticked
// days (design D40). Other is a rule set elsewhere (an import or a sync);
// choosing anything replaces it.
enum class RepeatChoice : uint8_t { None, Daily, Weekly, Fortnightly, Monthly, Yearly, Weekdays, Other };

// `due` is the task's due date, the rule's start: a weekly rule on its
// weekday, or a monthly one on its day, is still the simple choice.
RepeatChoice repeatChoiceOf(const PString& rule, uint32_t due);

// The rule text for a simple choice, counted from the item's date (a
// task's due date, an event's start). It names no weekday or day, so it
// follows that date when it moves. False for None, Weekdays and Other.
bool repeatRuleText(RepeatChoice choice, PString& out);

// Weekdays: bit 0 = Monday ... bit 6 = Sunday. The days of a Weekdays rule
// (0 for any other rule).
uint8_t repeatWeekdays(const PString& rule, uint32_t due);
// "FREQ=WEEKLY;BYDAY=..." for the ticked days; false if none are ticked.
// Only `due`'s own weekday ticked gives plain "FREQ=WEEKLY" (due 0: never).
bool weekdaysRuleText(uint8_t weekdays, uint32_t due, PString& out);
// `weekdays` moved `days` later (earlier if negative), wrapping round the week.
uint8_t rotateWeekdays(uint8_t weekdays, int days);
// The first date on or after `date` on a ticked weekday (`date` if none ticked).
uint32_t firstWeekdayFrom(uint32_t date, uint8_t weekdays);
// Sets a Weekdays rule on `task`, as setRepeat() does for the others; a due
// date on an unticked day moves to the next ticked one.
bool setRepeatWeekdays(Item& task, uint8_t weekdays, uint32_t today);
// "Mon, Thu" with the given short day names, cut to fit `size`.
void weekdaysText(uint8_t weekdays, const char* const* names, char* out, size_t size);

// Sets `task`'s repeat rule, counted from its due date. A task with no due
// date gets `today` as its due date; false (and `task` unchanged) if it has
// none and `today` is 0 (unknown). Other is refused. A monthly rule names no
// day, so it follows the due date if that moves.
bool setRepeat(Item& task, RepeatChoice choice, uint32_t today);

// After a repeating task's rule or due date changes: counts it from today,
// so no date before today shows as missed and none after it is hidden by an
// older handled date. Does nothing if `today` is 0.
void restartRepeat(Item& task, uint32_t today);

// InAWeek is "Week today": the same weekday next week (design D40).
enum class QuickDue : uint8_t { Today, Tomorrow, InAWeek, None };
// The date for `choice` (0 for None, or when `today` is 0).
uint32_t quickDueDate(QuickDue choice, uint32_t today);

// A date typed as two or three numbers with any separators, in the user's
// order ("24 12", "24/12/2026", "2026-12-24" for year-month-day). Without a
// year: the next such date from `today` on (false if `today` is 0; "29 2"
// in a year without one is refused). Two-digit years are 20xx; other years
// need four digits. False if it isn't a real date.
bool parseTypedDate(const char* text, size_t length, DateOrder order, uint32_t today, uint32_t& date);

}  // namespace pim::ui
