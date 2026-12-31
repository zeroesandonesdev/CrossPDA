#if CROSSPDA_PIM

#include "PimRowText.h"

#include <I18n.h>
#include <PimCalendar.h>
#include <PimDateFormat.h>
#include <PimTrash.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "PimClockIcons.h"

namespace fui = freeink::ui;

namespace pim_rows {

bool clock24h() { return SETTINGS.clockFormat != 1; }

void drawIconText(fui::DrawTarget& target, const fui::Rect rect, const fui::BitmapRef& icon, const char* text,
                  const fui::TextStyle& style, const int16_t gap, const int16_t reserve) {
  int16_t x = rect.x;
  if (icon) {
    target.bitmap(fui::Rect{x, static_cast<int16_t>(rect.y + (rect.height - static_cast<int16_t>(icon.height)) / 2),
                            static_cast<int16_t>(icon.width), static_cast<int16_t>(icon.height)},
                  icon, fui::BitmapMode::Center, fui::Paint::solid(style.color));
  }
  const auto iconWidth = std::max<int16_t>(icon ? static_cast<int16_t>(icon.width) : 0, reserve);
  if (iconWidth > 0) x = static_cast<int16_t>(x + iconWidth + gap);
  if (x < rect.right())
    target.text(fui::Rect{x, rect.y, static_cast<int16_t>(rect.right() - x), rect.height}, text, style);
}

const char* calendarViewName(const pim::ui::CalendarViewId view) {
  switch (view) {
    case pim::ui::CalendarViewId::Day:
      return tr(STR_PIM_VIEW_DAY);
    case pim::ui::CalendarViewId::WeekGrid:
      return tr(STR_PIM_VIEW_WEEK);
    case pim::ui::CalendarViewId::WeekBoxes:
      return tr(STR_PIM_VIEW_BOXES);
    case pim::ui::CalendarViewId::Month:
      break;
  }
  return tr(STR_PIM_VIEW_MONTH);
}

void birthdayText(const bool birthday, const char* name, char* out, const size_t size) {
  std::snprintf(out, size, birthday ? tr(STR_PIM_BIRTHDAY_FORMAT) : tr(STR_PIM_ANNIVERSARY_FORMAT), name);
}

void targetText(const char* name, char* out, const size_t size) {
  if (size == 0) return;
  if (name == nullptr || name[0] == '\0') name = tr(STR_PIM_UNTITLED);
  const char* format = tr(STR_PIM_PROJECT_TARGET_FORMAT);
  const size_t fixed = strlen(format) - 2;  // the format without its "%s"
  char cut[120];
  pim::ui::shortTitle(name, cut, sizeof(cut), size > fixed + 1 ? size - fixed - 1 : 0);
  std::snprintf(out, size, format, cut);
}

fui::BitmapRef targetFlagIcon() { return fui::bitmapFromIcon(icon_clk_lap_20); }

}  // namespace pim_rows

#endif  // CROSSPDA_PIM
