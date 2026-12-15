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
// Tasks mode: the date column, wide enough for "Wed 9" over the weather.
constexpr int kWeekTaskDateWidth = 2 * kMinTouchSize;

void weekGridPage(const CalendarLayoutInput& in, CalendarLayout& out, const bool downBar) {
  grid::begin(in, out, kMinTouchSize, downBar);
  grid::Page page{in, out};
  const int left = in.area.x + in.labelWidth;
  const int width = std::max(0, in.area.width - in.labelWidth);
  const uint32_t weekStart = startOfWeek(in.date, in.firstWeekday);

  CalendarBox number;  // in the corner above the hour labels
  number.kind = CalendarBox::Kind::WeekNumber;
  number.date = weekStart;
  number.rect = {in.area.x, in.area.y, in.labelWidth, kMinTouchSize};
  out.boxes.push_back(number);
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
  // last row says how many more when they don't fit.
  const int rowHeight = std::max<int>(in.rowHeight, kMinTouchSize);
  const bool landscape = in.area.width > in.area.height;
  const size_t cap = landscape ? kWeekUntimedRowsLandscape : kWeekUntimedRows;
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
  out.contentHeight = grid::hours(page, columns, 7, rows * rowHeight);
}

// Tasks mode (spec "Tasks by day"): a list by pages, each day with tasks
// as its date on the left beside its first row (again at a page's top) and
// its tasks under one another on the right. Days with none are left out.
void weekTaskPage(const CalendarLayoutInput& in, CalendarLayout& out, const bool downBar) {
  grid::begin(in, out, 0, downBar);
  grid::Page page{in, out};
  const int dateWidth = std::min<int>(kWeekTaskDateWidth, in.area.width / 2);
  const int rowHeight = std::max<int>(in.rowHeight, kMinTouchSize);
  const uint32_t weekStart = startOfWeek(in.date, in.firstWeekday);
  int y = 0;
  for (int d = 0; d < 7; ++d) {
    const uint32_t date = addDays(weekStart, d);
    size_t count = 0;
    if (in.source) in.source->entries(date, count);
    for (size_t i = 0; i < count; ++i, y += rowHeight) {
      if (i == 0 || y == page.top()) {
        CalendarBox day;
        day.kind = CalendarBox::Kind::DayHeader;
        day.date = date;
        day.selected = date == in.date;
        day.today = date == in.today;
        day.rect.x = in.area.x;
        day.rect.width = static_cast<int16_t>(dateWidth);
        page.whole(day, y, rowHeight);
      }
      CalendarBox row;
      row.kind = CalendarBox::Kind::EntryRow;
      row.date = date;
      row.entry = static_cast<uint16_t>(i);
      row.rect.x = static_cast<int16_t>(in.area.x + dateWidth);
      row.rect.width = static_cast<int16_t>(in.area.width - dateWidth);
      page.whole(row, y, rowHeight);
    }
  }
  out.contentHeight = y;
}

}  // namespace

void layoutWeekGrid(const CalendarLayoutInput& in, CalendarLayout& out) {
  grid::paged(in, out, in.hours ? weekGridPage : weekTaskPage);
}

void layoutWeekBoxes(const CalendarLayoutInput& in, CalendarLayout& out) {
  grid::begin(in, out, in.area.height);  // no pages: contentHeight and nextScroll stay 0
  const uint32_t weekStart = startOfWeek(in.date, in.firstWeekday);
  // The first four days, then the last three; the big day weighs 2.
  const bool landscape = in.area.width > in.area.height;
  const int along = landscape ? in.area.width : in.area.height;
  const int line = std::max<int>(in.lineHeight, 8);
  const int32_t first = dayNumber(weekStart);
  const bool todayShown = in.today >= weekStart && in.today <= addDays(weekStart, 6);
  const int big = static_cast<int>(dayNumber(todayShown ? in.today : in.date) - first);
  const auto weight = [big](const int d) { return d == big ? 2 : 1; };
  for (int cell = 0; cell < 7; ++cell) {
    const int group = cell < 4 ? 0 : 1;
    int total = 0;
    int before = 0;
    for (int d = group * 4; d <= (group == 0 ? 3 : 6); ++d) {
      total += weight(d);
      if (d < cell) before += weight(d);
    }
    const int start = along * before / total;
    const int end = along * (before + weight(cell)) / total;
    FrameRect rect;
    if (landscape) {
      rect.x = static_cast<int16_t>(in.area.x + start);
      rect.width = static_cast<int16_t>(end - start);
      rect.y = static_cast<int16_t>(in.area.y + in.area.height * group / 2);
      rect.height = static_cast<int16_t>(in.area.y + in.area.height * (group + 1) / 2 - rect.y);
    } else {
      rect.x = static_cast<int16_t>(in.area.x + in.area.width * group / 2);
      rect.width = static_cast<int16_t>(in.area.x + in.area.width * (group + 1) / 2 - rect.x);
      rect.y = static_cast<int16_t>(in.area.y + start);
      rect.height = static_cast<int16_t>(end - start);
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
