#pragma once

#if CROSSPDA_PIM

#include <FreeInkUIIcon.h>
#include <PimToday.h>

#include <cstddef>

// Row text and marks shared by organiser screens: Today's widget names, the
// kind icons and right-hand times of Today's rows, and birthday titles.
namespace pim_rows {

// A Today widget's name, as its heading and in its settings.
const char* widgetName(pim::ui::WidgetKind widget);
// The 20 px icon for a row kind, or null for none (day headers).
const freeink::ui::BitmapRef* markIcon(pim::ui::RowMark mark);
// "11:00", "7 Dec", "7 Dec 11:00", "All day" or "Day 2 of 3"; "" for none.
void formatWhen(const pim::ui::RowWhen& when, char* out, size_t size);
// "Ann Lee's birthday" or "...'s anniversary".
void birthdayText(bool birthday, const char* name, char* out, size_t size);

}  // namespace pim_rows

#endif  // CROSSPDA_PIM
