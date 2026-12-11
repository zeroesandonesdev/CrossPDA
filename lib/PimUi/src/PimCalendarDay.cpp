#include <algorithm>

#include "PimCalendar.h"
#include "PimCalendarGrid.h"

namespace pim::ui {

namespace {

void dayPage(const CalendarLayoutInput& in, CalendarLayout& out, const bool downBar) {
  grid::begin(in, out, kMinTouchSize, downBar);
  grid::Page page{in, out};
  grid::dayHeaders(in, out, in.area.x, in.area.width);

  grid::Column column;
  column.date = in.date;
  const int labels = in.hours ? in.labelWidth : 0;
  column.x = in.area.x + labels;
  column.width = std::max(0, in.area.width - labels);
  if (in.source) column.entries = in.source->entries(in.date, column.count);

  // Untimed entries, which the source puts first, then the hours.
  const int rowHeight = std::max<int>(in.rowHeight, kMinTouchSize);
  int y = 0;
  for (size_t i = 0; i < column.count && !column.entries[i].timed(); ++i) {
    CalendarBox box;
    box.kind = CalendarBox::Kind::EntryRow;
    box.date = in.date;
    box.entry = static_cast<uint16_t>(i);
    box.rect.x = in.area.x;
    box.rect.width = in.area.width;
    page.whole(box, y, rowHeight);
    y += rowHeight;
  }
  out.contentHeight = in.hours ? grid::hours(page, &column, 1, y) : y;
}

}  // namespace

void layoutDay(const CalendarLayoutInput& in, CalendarLayout& out) { grid::paged(in, out, dayPage); }

}  // namespace pim::ui
