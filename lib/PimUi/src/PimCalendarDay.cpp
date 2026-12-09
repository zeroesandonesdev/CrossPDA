#include <PimRecurrence.h>

#include <algorithm>

#include "PimCalendar.h"
#include "PimDateFormat.h"

namespace pim::ui {

namespace {

constexpr int16_t kStripHeight = kMinTouchSize;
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

// The part that scrolls, in its own y (0 = its top) and on screen.
struct Page {
  const CalendarLayoutInput& in;
  CalendarLayout& out;

  int top() const { return in.scroll; }
  int bottom() const { return in.scroll + out.scrollHeight; }

  // A row or an hour: shown only whole. The first that doesn't fit below
  // starts the next page.
  void whole(CalendarBox box, const int y, const int height) {
    if (y < top()) return;
    if (y + height > bottom()) {
      if (out.nextScroll == 0 && y > top()) out.nextScroll = y;
      return;
    }
    box.rect.y = static_cast<int16_t>(out.scrollTop + y - top());
    box.rect.height = static_cast<int16_t>(height);
    out.boxes.push_back(box);
  }

  // An event block: cut to what shows. Returns its index, or -1.
  int cut(CalendarBox box, const int y, const int height) {
    const int from = std::max(y, top());
    const int to = std::min(y + height, bottom());
    if (to <= from) return -1;
    box.cut = from != y || to != y + height;
    box.rect.y = static_cast<int16_t>(out.scrollTop + from - top());
    box.rect.height = static_cast<int16_t>(to - from);
    out.boxes.push_back(box);
    return static_cast<int>(out.boxes.size()) - 1;
  }
};

}  // namespace

const CalendarBox* calendarHit(const CalendarLayout& layout, const int16_t x, const int16_t y) {
  for (size_t i = layout.boxes.size(); i-- > 0;) {
    const FrameRect& r = layout.boxes[i].rect;
    if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) return &layout.boxes[i];
  }
  return nullptr;
}

void layoutDay(const CalendarLayoutInput& in, CalendarLayout& out) {
  out.boxes.clear();
  const FrameRect& area = in.area;
  out.scrollTop = static_cast<int16_t>(area.y + kStripHeight);
  out.scrollHeight = static_cast<int16_t>(std::max(0, area.height - kStripHeight));
  out.contentHeight = 0;
  out.nextScroll = 0;
  Page page{in, out};

  // The strip of the week's days.
  const uint32_t weekStart = startOfWeek(in.date, in.firstWeekday);
  for (int i = 0; i < 7; ++i) {
    CalendarBox box;
    box.kind = CalendarBox::Kind::DayHeader;
    box.date = addDays(weekStart, i);
    box.rect.x = static_cast<int16_t>(area.x + area.width * i / 7);
    box.rect.width = static_cast<int16_t>(area.x + area.width * (i + 1) / 7 - box.rect.x);
    box.rect.y = area.y;
    box.rect.height = kStripHeight;
    box.selected = box.date == in.date;
    box.today = box.date == in.today;
    out.boxes.push_back(box);
  }

  size_t count = 0;
  const CalendarEntry* entries = in.source ? in.source->entries(in.date, count) : nullptr;
  const int rowHeight = std::max<int>(in.rowHeight, kMinTouchSize);
  const int hourHeight = std::max<int>(in.hourHeight, kMinTouchSize);
  // Blocks are at least kMinTouchSize tall, so they can be tapped.
  const int minMinutes = (kMinTouchSize * 60 + hourHeight - 1) / hourHeight;
  const bool hoursValid = in.dayStartHour < in.dayEndHour && in.dayEndHour <= 24;
  int firstHour = hoursValid ? in.dayStartHour : CalendarSettings{}.dayStartHour;
  int lastHour = hoursValid ? in.dayEndHour : CalendarSettings{}.dayEndHour;

  // The source puts every untimed entry before the timed ones.
  int y = 0;
  size_t firstTimed = 0;
  for (size_t i = 0; i < count; ++i) {
    if (entries[i].timed()) {
      const Span span = spanOf(entries[i], minMinutes);
      firstHour = std::min(firstHour, span.start / 60);
      lastHour = std::max(lastHour, (span.end + 59) / 60);
      continue;
    }
    firstTimed = i + 1;
    CalendarBox box;
    box.kind = CalendarBox::Kind::EntryRow;
    box.date = in.date;
    box.entry = static_cast<uint16_t>(i);
    box.rect.x = area.x;
    box.rect.width = area.width;
    page.whole(box, y, rowHeight);
    y += rowHeight;
  }

  // The hours, then the events over them.
  const int gridTop = y;
  for (int hour = firstHour; hour < lastHour; ++hour) {
    CalendarBox box;
    box.kind = CalendarBox::Kind::HourLine;
    box.date = in.date;
    box.minutes = static_cast<uint16_t>(hour * 60);
    box.rect.x = area.x;
    box.rect.width = area.width;
    page.whole(box, y, hourHeight);
    y += hourHeight;
  }
  out.contentHeight = y;

  const int left = area.x + in.labelWidth;
  const int width = std::max(0, area.width - in.labelWidth);
  const int maxLanes = std::min(std::max(1, width / kMinTouchSize), kLaneLimit);
  const auto yOf = [&](const int minutes) { return gridTop + (minutes - firstHour * 60) * hourHeight / 60; };
  // Events are sorted by start. A cluster is a run of events that overlap
  // one another; its lanes share the width. The first pass finds the
  // cluster and its lane count, the second gives the same lanes again and
  // places the blocks. With every lane busy, an event isn't drawn but
  // counted on the last lane's block.
  size_t i = firstTimed;
  while (i < count) {
    size_t end = i;
    int lanes = 1;
    for (int pass = 0; pass < 2; ++pass) {
      int laneEnd[kLaneLimit] = {};
      int used = 0;
      int clusterEnd = 0;
      int lastLaneBox = -1;
      size_t j = i;
      for (; j < count && entries[j].timed(); ++j) {
        const Span span = spanOf(entries[j], minMinutes);
        if (pass == 0 ? j > i && span.start >= clusterEnd : j == end) break;
        clusterEnd = std::max(clusterEnd, span.end);
        int lane = 0;
        while (lane < used && laneEnd[lane] > span.start) ++lane;
        if (lane == maxLanes) {  // all busy
          if (pass == 1 && lastLaneBox >= 0 && out.boxes[lastLaneBox].more < 255) ++out.boxes[lastLaneBox].more;
          continue;
        }
        used = std::max(used, lane + 1);
        laneEnd[lane] = span.end;
        if (pass == 0) continue;
        CalendarBox box;
        box.kind = CalendarBox::Kind::EventBlock;
        box.date = in.date;
        box.entry = static_cast<uint16_t>(j);
        box.minutes = entries[j].startTime;
        box.rect.x = static_cast<int16_t>(left + width * lane / lanes);
        box.rect.width = static_cast<int16_t>(left + width * (lane + 1) / lanes - box.rect.x);
        const int placed = page.cut(box, yOf(span.start), yOf(span.end) - yOf(span.start));
        if (lane == maxLanes - 1) lastLaneBox = placed;
      }
      end = std::max(j, i + 1);  // always moves on
      lanes = std::max(used, 1);
    }
    i = end;
  }
}

}  // namespace pim::ui
