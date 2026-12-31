#pragma once

#if CROSSPDA_PIM

#include <FreeInkUICore.h>
#include <FreeInkUIIcon.h>
#include <PimSettings.h>

#include <cstddef>

#include "PimDeviceTime.h"

namespace pim::ui {
enum class CalendarViewId : uint8_t;  // PimCalendar.h
}

// Row text shared by organiser screens: Today's widget names (kept for
// their settings until the Agenda view settings replace them), birthday
// titles, the clock format and time zone, and an icon drawn before its text.
namespace pim_rows {

// CrossPoint's clock format setting.
bool clock24h();

// `icon` at the left of `rect`, centred on its height and drawn in the
// style's colour, then `text` `gap` pixels after it. `reserve` keeps that
// much room for the icon even without one, so lines line up.
void drawIconText(freeink::ui::DrawTarget& target, freeink::ui::Rect rect, const freeink::ui::BitmapRef& icon,
                  const char* text, const freeink::ui::TextStyle& style, int16_t gap, int16_t reserve = 0);

// A Calendar view's name, as on its view-row button and its Settings row.
const char* calendarViewName(pim::ui::CalendarViewId view);
// "Ann Lee's birthday" or "...'s anniversary".
void birthdayText(bool birthday, const char* name, char* out, size_t size);
// "Target: Bathroom renovation" (design D10): an empty name reads Untitled,
// a long one is cut between characters.
void targetText(const char* name, char* out, size_t size);
// The target marker's flag, defined once (PimClockIcons.h's clk-lap).
freeink::ui::BitmapRef targetFlagIcon();

}  // namespace pim_rows

#endif  // CROSSPDA_PIM
