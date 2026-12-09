#pragma once

// Task editing in the task view (pim-apps-ui design D27): the repeat
// choices, quick due dates and typed dates.
#include <PimItem.h>

#include <cstddef>
#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

// The simple rule picker. Other is a rule set elsewhere (an import or a
// sync); choosing anything replaces it.
enum class RepeatChoice : uint8_t { None, Daily, Weekly, Fortnightly, Monthly, Yearly, Other };

// `due` is the task's due date, the rule's start: a weekly rule on its
// weekday, or a monthly one on its day, is still the simple choice.
RepeatChoice repeatChoiceOf(const PString& rule, uint32_t due);

// The rule text for a simple choice, counted from the item's date (a
// task's due date, an event's start). It names no weekday or day, so it
// follows that date when it moves. False for None and Other.
bool repeatRuleText(RepeatChoice choice, PString& out);

// Sets `task`'s repeat rule, counted from its due date. A task with no due
// date gets `today` as its due date; false (and `task` unchanged) if it has
// none and `today` is 0 (unknown). Other is refused. A monthly rule names no
// day, so it follows the due date if that moves.
bool setRepeat(Item& task, RepeatChoice choice, uint32_t today);

// After a repeating task's rule or due date changes: counts it from today,
// so no date before today shows as missed and none after it is hidden by an
// older handled date. Does nothing if `today` is 0.
void restartRepeat(Item& task, uint32_t today);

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
