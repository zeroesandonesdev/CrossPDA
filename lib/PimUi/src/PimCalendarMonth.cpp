#include <PimRecurrence.h>

#include <algorithm>

#include "PimCalendar.h"
#include "PimCalendarGrid.h"
#include "PimDateFormat.h"

namespace pim::ui {

namespace {

constexpr int kWeekNumberWidth = 40;  // the week numbers at the left: two digits in small text
constexpr int kTitleLines = 2;        // title lines in a portrait day (owner, 2026-12-09)

}  // namespace

void layoutMonth(const CalendarLayoutInput& in, CalendarLayout& out) {
  grid::begin(in, out, in.area.height);  // no pages: contentHeight and nextScroll stay 0
  const DateRange range = calendarView(CalendarViewId::Month).range(in.date, in.firstWeekday);
  const int weeks = (dayNumber(range.last) - dayNumber(range.first) + 1) / 7;
  const int line = std::max<int>(in.lineHeight, 8);
  const int left = in.area.x + kWeekNumberWidth;
  const int width = std::max(0, in.area.width - kWeekNumberWidth);
  const int top = in.area.y + line;  // under the weekday names
  const int height = std::max(0, in.area.height - line);
  const uint32_t month = in.date / 100;
  // Landscape always shows marks: its days are too short for titles (spec).
  const bool titles = in.monthTitles && in.area.width <= in.area.height;

  for (int c = 0; c < 7; ++c) {
    CalendarBox name;
    name.kind = CalendarBox::Kind::WeekdayName;
    name.entry = static_cast<uint16_t>(weekdayInColumn(c, in.firstWeekday));
    name.rect.x = static_cast<int16_t>(left + width * c / 7);
    name.rect.width = static_cast<int16_t>(left + width * (c + 1) / 7 - name.rect.x);
    name.rect.y = in.area.y;
    name.rect.height = static_cast<int16_t>(line);
    out.boxes.push_back(name);
  }

  for (int w = 0; w < weeks; ++w) {
    const uint32_t weekStart = addDays(range.first, 7 * w);
    const int y = top + height * w / weeks;
    const int cellHeight = top + height * (w + 1) / weeks - y;
    CalendarBox number;
    number.kind = CalendarBox::Kind::WeekNumber;
    number.date = weekStart;
    number.rect = {in.area.x, static_cast<int16_t>(y), static_cast<int16_t>(kWeekNumberWidth),
                   static_cast<int16_t>(cellHeight)};
    out.boxes.push_back(number);

    // Title lines under the day number, as many as fit up to kTitleLines.
    const int fit = titles ? std::clamp(cellHeight / line - 1, 0, kTitleLines) : 0;
    for (int c = 0; c < 7; ++c) {
      CalendarBox day;
      day.kind = CalendarBox::Kind::DayBox;
      day.date = addDays(weekStart, c);
      day.rect.x = static_cast<int16_t>(left + width * c / 7);
      day.rect.width = static_cast<int16_t>(left + width * (c + 1) / 7 - day.rect.x);
      day.rect.y = static_cast<int16_t>(y);
      day.rect.height = static_cast<int16_t>(cellHeight);
      day.selected = day.date == in.date;
      day.today = day.date == in.today;
      day.outside = day.date / 100 != month;
      size_t count = 0;
      if (in.source) in.source->entries(day.date, count);
      if (titles) {
        const size_t shown = std::min(count, static_cast<size_t>(fit));
        day.more = static_cast<uint8_t>(std::min<size_t>(count - shown, 255));  // "+N" by the number
        out.boxes.push_back(day);
        for (size_t i = 0; i < shown; ++i) {
          CalendarBox title;
          title.kind = CalendarBox::Kind::Line;
          title.date = day.date;
          title.entry = static_cast<uint16_t>(i);
          title.rect = {day.rect.x, static_cast<int16_t>(y + line * (static_cast<int>(i) + 1)), day.rect.width,
                        static_cast<int16_t>(line)};
          out.boxes.push_back(title);
        }
      } else {
        out.boxes.push_back(day);
        if (count == 0) continue;
        CalendarBox marks;
        marks.kind = CalendarBox::Kind::Marks;
        marks.date = day.date;
        marks.more = static_cast<uint8_t>(std::min<size_t>(count, 255));
        marks.rect = day.rect;
        out.boxes.push_back(marks);
      }
    }
  }
}

}  // namespace pim::ui
