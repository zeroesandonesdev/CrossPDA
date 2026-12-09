#include "PimCalendarGrid.h"

#include <PimRecurrence.h>

#include <algorithm>

#include "PimDateFormat.h"

namespace pim::ui::grid {

namespace {

constexpr int kLaneLimit = 16;  // lanes side by side at most, whatever the width

// Where an event block is drawn, in minutes from midnight: from its start to
// its end (one hour with no end), at least `minMinutes` long, within the day.
struct Span {
  int start;
  int end;
};

Span spanOf(const CalendarEntry& e, const int minMinutes) {
  int start = e.startTime;
  int end = e.endTime == ItemSummary::kNoTime || e.endTime <= e.startTime ? start + 60 : e.endTime;
  end = std::max(end, start + minMinutes);
  if (end > 24 * 60) {  // near midnight: keep the length, move the start up
    end = 24 * 60;
    start = std::max(0, end - minMinutes);
  }
  return {start, end};
}

// Places the column's timed events in lanes over the hours.
void blocks(Page& page, const Column& column, const int firstHour, const int gridTop, const int hourHeight,
            const int minMinutes) {
  const int maxLanes = std::min(std::max(1, column.width / kMinTouchSize), kLaneLimit);
  const auto yOf = [&](const int minutes) { return gridTop + (minutes - firstHour * 60) * hourHeight / 60; };
  size_t i = 0;
  while (i < column.count && !column.entries[i].timed()) ++i;  // the source puts untimed first
  // Events are sorted by start. A cluster is a run of events that overlap
  // one another; its lanes share the width. The first pass finds the
  // cluster and its lane count, the second gives the same lanes again and
  // places the blocks. With every lane busy, an event isn't drawn but
  // counted on the last lane's block.
  while (i < column.count) {
    size_t end = i;
    int lanes = 1;
    for (int pass = 0; pass < 2; ++pass) {
      int laneEnd[kLaneLimit] = {};
      int used = 0;
      int clusterEnd = 0;
      int lastLaneBox = -1;
      size_t j = i;
      for (; j < column.count && column.entries[j].timed(); ++j) {
        const Span span = spanOf(column.entries[j], minMinutes);
        if (pass == 0 ? j > i && span.start >= clusterEnd : j == end) break;
        clusterEnd = std::max(clusterEnd, span.end);
        int lane = 0;
        while (lane < used && laneEnd[lane] > span.start) ++lane;
        if (lane == maxLanes) {  // all busy
          CalendarLayout& out = page.out;
          if (pass == 1 && lastLaneBox >= 0 && out.boxes[lastLaneBox].more < 255) ++out.boxes[lastLaneBox].more;
          continue;
        }
        used = std::max(used, lane + 1);
        laneEnd[lane] = span.end;
        if (pass == 0) continue;
        CalendarBox box;
        box.kind = CalendarBox::Kind::EventBlock;
        box.date = column.date;
        box.entry = static_cast<uint16_t>(j);
        box.minutes = column.entries[j].startTime;
        box.rect.x = static_cast<int16_t>(column.x + column.width * lane / lanes);
        box.rect.width = static_cast<int16_t>(column.x + column.width * (lane + 1) / lanes - box.rect.x);
        const int placed = page.cut(box, yOf(span.start), yOf(span.end) - yOf(span.start));
        if (lane == maxLanes - 1) lastLaneBox = placed;
      }
      end = std::max(j, i + 1);  // always moves on
      lanes = std::max(used, 1);
    }
    i = end;
  }
}

}  // namespace

void Page::whole(CalendarBox box, const int y, const int height) {
  if (y < top()) return;
  if (y + height > bottom()) {
    if (out.nextScroll == 0 && y > top()) out.nextScroll = y;
    return;
  }
  box.rect.y = static_cast<int16_t>(out.scrollTop + y - top());
  box.rect.height = static_cast<int16_t>(height);
  out.boxes.push_back(box);
}

int Page::cut(CalendarBox box, const int y, const int height) {
  const int from = std::max(y, top());
  const int to = std::min(y + height, bottom());
  if (to <= from) return -1;
  box.cut = from != y || to != y + height;
  box.rect.y = static_cast<int16_t>(out.scrollTop + from - top());
  box.rect.height = static_cast<int16_t>(to - from);
  out.boxes.push_back(box);
  return static_cast<int>(out.boxes.size()) - 1;
}

void begin(const CalendarLayoutInput& in, CalendarLayout& out, const int fixedTop, const bool downBar) {
  out.boxes.clear();
  int top = in.area.y + fixedTop;
  int height = std::max(0, in.area.height - fixedTop);
  const auto bar = [&](const CalendarBox::Kind kind, const int y) {
    CalendarBox box;
    box.kind = kind;
    box.rect = {in.area.x, static_cast<int16_t>(y), in.area.width, kMinTouchSize};
    out.boxes.push_back(box);
  };
  if (in.scroll > 0 && height >= 2 * kMinTouchSize) {
    bar(CalendarBox::Kind::PageUp, top);
    top += kMinTouchSize;
    height -= kMinTouchSize;
  }
  if (downBar && height >= 2 * kMinTouchSize) {
    height -= kMinTouchSize;
    bar(CalendarBox::Kind::PageDown, top + height);
  }
  out.scrollTop = static_cast<int16_t>(top);
  out.scrollHeight = static_cast<int16_t>(height);
  out.contentHeight = 0;
  out.nextScroll = 0;
}

void paged(const CalendarLayoutInput& in, CalendarLayout& out,
           void (*page)(const CalendarLayoutInput&, CalendarLayout&, bool downBar)) {
  page(in, out, false);
  if (out.nextScroll != 0) page(in, out, true);
}

void dayHeaders(const CalendarLayoutInput& in, CalendarLayout& out, const int x, const int width) {
  const uint32_t weekStart = startOfWeek(in.date, in.firstWeekday);
  for (int i = 0; i < 7; ++i) {
    CalendarBox box;
    box.kind = CalendarBox::Kind::DayHeader;
    box.date = addDays(weekStart, i);
    box.rect.x = static_cast<int16_t>(x + width * i / 7);
    box.rect.width = static_cast<int16_t>(x + width * (i + 1) / 7 - box.rect.x);
    box.rect.y = in.area.y;
    box.rect.height = kMinTouchSize;
    box.selected = box.date == in.date;
    box.today = box.date == in.today;
    out.boxes.push_back(box);
  }
}

int hours(Page& page, const Column* columns, const int columnCount, int y) {
  const CalendarLayoutInput& in = page.in;
  const int hourHeight = std::max<int>(in.hourHeight, kMinTouchSize);
  // Blocks are at least kMinTouchSize tall, so they can be tapped.
  const int minMinutes = (kMinTouchSize * 60 + hourHeight - 1) / hourHeight;
  const bool valid = in.dayStartHour < in.dayEndHour && in.dayEndHour <= 24;
  int firstHour = valid ? in.dayStartHour : CalendarSettings{}.dayStartHour;
  int lastHour = valid ? in.dayEndHour : CalendarSettings{}.dayEndHour;
  for (int c = 0; c < columnCount; ++c) {
    for (size_t i = 0; i < columns[c].count; ++i) {
      if (!columns[c].entries[i].timed()) continue;
      const Span span = spanOf(columns[c].entries[i], minMinutes);
      firstHour = std::min(firstHour, span.start / 60);
      lastHour = std::max(lastHour, (span.end + 59) / 60);
    }
  }

  const int gridTop = y;
  for (int hour = firstHour; hour < lastHour; ++hour) {
    for (int c = 0; c < columnCount && y < page.bottom(); ++c) {
      CalendarBox box;
      box.kind = CalendarBox::Kind::HourLine;
      box.date = columns[c].date;
      box.minutes = static_cast<uint16_t>(hour * 60);
      box.rect.x = static_cast<int16_t>(columnCount == 1 ? in.area.x : columns[c].x);
      box.rect.width = static_cast<int16_t>(columns[c].x + columns[c].width - box.rect.x);
      box.label = c == 0;
      page.whole(box, y, hourHeight);
    }
    y += hourHeight;
  }
  for (int c = 0; c < columnCount; ++c) blocks(page, columns[c], firstHour, gridTop, hourHeight, minMinutes);
  return y;
}

}  // namespace pim::ui::grid

namespace pim::ui {

const CalendarBox* calendarHit(const CalendarLayout& layout, const int16_t x, const int16_t y) {
  for (size_t i = layout.boxes.size(); i-- > 0;) {
    const CalendarBox& box = layout.boxes[i];
    if (CalendarBox::drawnOnly(box.kind)) continue;
    const FrameRect& r = box.rect;
    if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) return &box;
  }
  return nullptr;
}

}  // namespace pim::ui
