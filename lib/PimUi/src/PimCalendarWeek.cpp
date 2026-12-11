#include <PimRecurrence.h>

#include <algorithm>

#include "PimCalendar.h"
#include "PimCalendarGrid.h"
#include "PimDateFormat.h"

namespace pim::ui {

namespace {

// Week grid: untimed rows per day above the hours. Landscape has one, so a
// 168 px page still shows two hours.
constexpr int kWeekUntimedRows = 2;
constexpr int kWeekUntimedRowsLandscape = 1;

void weekGridPage(const CalendarLayoutInput& in, CalendarLayout& out, const bool downBar) {
  grid::begin(in, out, kMinTouchSize, downBar);
  grid::Page page{in, out};
  const int labels = in.hours ? in.labelWidth : 0;
  const int left = in.area.x + labels;
  const int width = std::max(0, in.area.width - labels);
  const uint32_t weekStart = startOfWeek(in.date, in.firstWeekday);

  if (in.hours) {
    CalendarBox number;  // in the corner above the hour labels
    number.kind = CalendarBox::Kind::WeekNumber;
    number.date = weekStart;
    number.rect = {in.area.x, in.area.y, in.labelWidth, kMinTouchSize};
    out.boxes.push_back(number);
  }
  grid::dayHeaders(in, out, left, width);

  grid::Column columns[7];
  size_t untimed[7] = {};
  size_t mostUntimed = 0;
  for (int c = 0; c < 7; ++c) {
    grid::Column& column = columns[c];
    column.date = addDays(weekStart, c);
    column.x = left + width * c / 7;
    column.width = left + width * (c + 1) / 7 - column.x;
    if (in.source) column.entries = in.source->entries(column.date, column.count);
    while (untimed[c] < column.count && !column.entries[untimed[c]].timed()) ++untimed[c];
    mostUntimed = std::max(mostUntimed, untimed[c]);
  }

  // Untimed entries above the hours, at most kWeekUntimedRows per day; the
  // last row says how many more when they don't fit. Without hours, every
  // entry has its row, by pages.
  const int rowHeight = std::max<int>(in.rowHeight, kMinTouchSize);
  const bool landscape = in.area.width > in.area.height;
  const size_t cap = !in.hours ? mostUntimed : landscape ? kWeekUntimedRowsLandscape : kWeekUntimedRows;
  const int rows = static_cast<int>(std::min(mostUntimed, cap));
  for (int r = 0; r < rows; ++r) {
    for (int c = 0; c < 7; ++c) {
      if (static_cast<size_t>(r) >= untimed[c]) continue;
      CalendarBox box;
      box.date = columns[c].date;
      box.rect.x = static_cast<int16_t>(columns[c].x);
      box.rect.width = static_cast<int16_t>(columns[c].width);
      if (r == rows - 1 && untimed[c] > static_cast<size_t>(rows)) {
        box.kind = CalendarBox::Kind::MoreRow;
        box.more = static_cast<uint8_t>(std::min<size_t>(untimed[c] - r, 255));
      } else {
        box.kind = CalendarBox::Kind::EntryRow;
        box.entry = static_cast<uint16_t>(r);
      }
      page.whole(box, r * rowHeight, rowHeight);
    }
  }
  out.contentHeight = in.hours ? grid::hours(page, columns, 7, rows * rowHeight) : rows * rowHeight;
}

}  // namespace

void layoutWeekGrid(const CalendarLayoutInput& in, CalendarLayout& out) { grid::paged(in, out, weekGridPage); }

void layoutWeekBoxes(const CalendarLayoutInput& in, CalendarLayout& out) {
  grid::begin(in, out, in.area.height);  // no pages: contentHeight and nextScroll stay 0
  const uint32_t weekStart = startOfWeek(in.date, in.firstWeekday);
  // Portrait: two columns of four, down then across. Landscape: four
  // columns of two, across then down. The eighth cell holds the week number.
  const bool landscape = in.area.width > in.area.height;
  const int columns = landscape ? 4 : 2;
  const int rows = landscape ? 2 : 4;
  const int line = std::max<int>(in.lineHeight, 8);
  for (int cell = 0; cell < 8; ++cell) {
    const int column = landscape ? cell % 4 : cell / 4;
    const int row = landscape ? cell / 4 : cell % 4;
    FrameRect rect;
    rect.x = static_cast<int16_t>(in.area.x + in.area.width * column / columns);
    rect.width = static_cast<int16_t>(in.area.x + in.area.width * (column + 1) / columns - rect.x);
    rect.y = static_cast<int16_t>(in.area.y + in.area.height * row / rows);
    rect.height = static_cast<int16_t>(in.area.y + in.area.height * (row + 1) / rows - rect.y);
    if (cell == 7) {
      CalendarBox number;
      number.kind = CalendarBox::Kind::WeekNumber;
      number.date = weekStart;
      number.rect = rect;
      out.boxes.push_back(number);
      continue;
    }
    CalendarBox day;
    day.kind = CalendarBox::Kind::DayBox;
    day.date = addDays(weekStart, cell);
    day.rect = rect;
    day.selected = day.date == in.date;
    day.today = day.date == in.today;
    out.boxes.push_back(day);

    // Under the date line, the entries as lines, the last saying how many
    // more when they don't all fit.
    size_t count = 0;
    if (in.source) in.source->entries(day.date, count);
    const int fit = std::max(0, rect.height / line - 1);
    const size_t shown = count <= static_cast<size_t>(fit) ? count : static_cast<size_t>(std::max(0, fit - 1));
    for (size_t i = 0; i < shown; ++i) {
      CalendarBox entry;
      entry.kind = CalendarBox::Kind::Line;
      entry.date = day.date;
      entry.entry = static_cast<uint16_t>(i);
      entry.rect = {rect.x, static_cast<int16_t>(rect.y + line * (i + 1)), rect.width, static_cast<int16_t>(line)};
      out.boxes.push_back(entry);
    }
    if (shown < count && fit > 0) {
      CalendarBox more;
      more.kind = CalendarBox::Kind::Line;
      more.date = day.date;
      more.more = static_cast<uint8_t>(std::min<size_t>(count - shown, 255));
      more.rect = {rect.x, static_cast<int16_t>(rect.y + line * (shown + 1)), rect.width, static_cast<int16_t>(line)};
      out.boxes.push_back(more);
    }
  }
}

}  // namespace pim::ui
