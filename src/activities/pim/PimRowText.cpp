#if CROSSPDA_PIM

#include "PimRowText.h"

#include <I18n.h>
#include <PimDateFormat.h>

#include <cstdio>

#include "CrossPointSettings.h"
#include "PimListIcons.h"
#include "PimService.h"

namespace fui = freeink::ui;
using pim::ui::RowMark;
using pim::ui::RowWhen;

namespace pim_rows {

namespace {

const fui::BitmapRef kEvent = fui::bitmapFromIcon(icon_pim_event_20);
const fui::BitmapRef kTaskOpen = fui::bitmapFromIcon(icon_pim_task_open_20);
const fui::BitmapRef kTaskDone = fui::bitmapFromIcon(icon_pim_task_done_20);
const fui::BitmapRef kTaskOverdue = fui::bitmapFromIcon(icon_pim_task_overdue_20);
const fui::BitmapRef kNote = fui::bitmapFromIcon(icon_pim_note_20);
const fui::BitmapRef kBirthday = fui::bitmapFromIcon(icon_pim_birthday_20);
const fui::BitmapRef kAnniversary = fui::bitmapFromIcon(icon_pim_anniversary_20);

}  // namespace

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
  }
  return "";
}

const fui::BitmapRef* markIcon(const RowMark mark) {
  switch (mark) {
    case RowMark::Event:
      return &kEvent;
    case RowMark::TaskOpen:
      return &kTaskOpen;
    case RowMark::TaskDone:
      return &kTaskDone;
    case RowMark::TaskOverdue:
      return &kTaskOverdue;
    case RowMark::Note:
      return &kNote;
    case RowMark::Birthday:
      return &kBirthday;
    case RowMark::Anniversary:
      return &kAnniversary;
    case RowMark::None:
      break;
  }
  return nullptr;
}

void formatWhen(const RowWhen& when, char* out, const size_t size) {
  out[0] = '\0';
  const bool clock24h = SETTINGS.clockFormat != 1;
  const pim::ui::DateOrder order = PIM_SERVICE.settings().appearance.dateOrder;
  char date[pim::ui::kDateTextSize];
  char time[16];
  switch (when.kind) {
    case RowWhen::Kind::Time:
      pim::ui::formatTime(out, size, when.minute, clock24h, pim::ui::kEnglishDateNames);
      return;
    case RowWhen::Kind::Date:
      pim::ui::formatDate(out, size, when.date, pim::ui::DateStyle::DayMonth, order, pim::ui::kEnglishDateNames);
      return;
    case RowWhen::Kind::DateTime:
      pim::ui::formatDate(date, sizeof(date), when.date, pim::ui::DateStyle::DayMonth, order,
                          pim::ui::kEnglishDateNames);
      pim::ui::formatTime(time, sizeof(time), when.minute, clock24h, pim::ui::kEnglishDateNames);
      std::snprintf(out, size, "%s %s", date, time);
      return;
    case RowWhen::Kind::AllDay:
      std::snprintf(out, size, "%s", tr(STR_PIM_ALL_DAY));
      return;
    case RowWhen::Kind::DayOf:
      std::snprintf(out, size, tr(STR_PIM_DAY_OF_FORMAT), static_cast<unsigned>(when.dayIndex + 1),
                    static_cast<unsigned>(when.dayCount));
      return;
    case RowWhen::Kind::None:
      return;
  }
}

void birthdayText(const bool birthday, const char* name, char* out, const size_t size) {
  std::snprintf(out, size, birthday ? tr(STR_PIM_BIRTHDAY_FORMAT) : tr(STR_PIM_ANNIVERSARY_FORMAT), name);
}

}  // namespace pim_rows

#endif  // CROSSPDA_PIM
