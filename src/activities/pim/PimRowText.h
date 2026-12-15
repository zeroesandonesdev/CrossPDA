#pragma once

#if CROSSPDA_PIM

#include <FreeInkUICore.h>
#include <FreeInkUIIcon.h>
#include <PimTimeline.h>
#include <PimToday.h>

#include <cstddef>

#include "PimDeviceTime.h"

namespace pim::ui {
enum class CalendarViewId : uint8_t;  // PimCalendar.h
}

// Row text and marks shared by organiser screens: Today's widget names, the
// kind icons and right-hand times of Today's rows, birthday titles, the
// clock format and time zone, and an icon drawn before its text.
namespace pim_rows {

// CrossPoint's clock format setting.
bool clock24h();

// `icon` at the left of `rect`, centred on its height and drawn in the
// style's colour, then `text` `gap` pixels after it. `reserve` keeps that
// much room for the icon even without one, so lines line up.
void drawIconText(freeink::ui::DrawTarget& target, freeink::ui::Rect rect, const freeink::ui::BitmapRef& icon,
                  const char* text, const freeink::ui::TextStyle& style, int16_t gap, int16_t reserve = 0);

// A Today widget's name, as its heading and in its settings.
const char* widgetName(pim::ui::WidgetKind widget);
// A Calendar view's name, as on its view-row button and its Settings row.
const char* calendarViewName(pim::ui::CalendarViewId view);
// The 20 px icon for a row kind, or null for none (day headers).
const freeink::ui::BitmapRef* markIcon(pim::ui::RowMark mark);
// "11:00", "7 Dec", "7 Dec 11:00", "All day" or "Day 2 of 3"; "" for none.
void formatWhen(const pim::ui::RowWhen& when, char* out, size_t size);
// "Ann Lee's birthday" or "...'s anniversary".
void birthdayText(bool birthday, const char* name, char* out, size_t size);

}  // namespace pim_rows

#endif  // CROSSPDA_PIM
