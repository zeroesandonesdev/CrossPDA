#if CROSSPDA_PIM

#include "PimRowText.h"

#include <I18n.h>
#include <PimCalendar.h>
#include <PimDateFormat.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"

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

const char* widgetName(const pim::ui::WidgetKind widget) {
  switch (widget) {
    case pim::ui::WidgetKind::DateClock:
      return tr(STR_PIM_DATE);
    case pim::ui::WidgetKind::Reading:
      return tr(STR_PIM_CONTINUE_READING);
    case pim::ui::WidgetKind::Schedule:
      return tr(STR_PIM_CALENDAR);
    case pim::ui::WidgetKind::DueTasks:
      return tr(STR_PIM_DUE_TASKS);
    case pim::ui::WidgetKind::RecentNotes:
      return tr(STR_PIM_NOTES);
    case pim::ui::WidgetKind::PinnedNotebooks:
      return tr(STR_PIM_PINNED);
    case pim::ui::WidgetKind::Birthdays:
      return tr(STR_PIM_BIRTHDAYS);
    case pim::ui::WidgetKind::QuickNote:
      return tr(STR_PIM_QUICK_NOTE);
    case pim::ui::WidgetKind::Weather:
      return tr(STR_PIM_WEATHER);
  }
  return "";
}

void birthdayText(const bool birthday, const char* name, char* out, const size_t size) {
  std::snprintf(out, size, birthday ? tr(STR_PIM_BIRTHDAY_FORMAT) : tr(STR_PIM_ANNIVERSARY_FORMAT), name);
}

}  // namespace pim_rows

#endif  // CROSSPDA_PIM
