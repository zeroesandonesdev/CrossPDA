#pragma once

// Shared by the calendar layouts (PimCalendarDay, Week and Month .cpp):
// pages of the scrolling part and the hours grid with event blocks.
#include "PimCalendar.h"

namespace pim::ui::grid {

// The part that scrolls, in its own y (0 = its top) and on screen.
struct Page {
  const CalendarLayoutInput& in;
  CalendarLayout& out;

  int top() const { return in.scroll; }
  int bottom() const { return in.scroll + out.scrollHeight; }
  // A row or an hour: shown only whole. The first that doesn't fit below
  // starts the next page.
  void whole(CalendarBox box, int y, int height);
  // An event block: cut to what shows. Returns its index in out.boxes, or -1.
  int cut(CalendarBox box, int y, int height);
};

// One day's column of the hours grid.
struct Column {
  uint32_t date = 0;
  const CalendarEntry* entries = nullptr;
  size_t count = 0;
  int x = 0;      // where its blocks start
  int width = 0;  // their width
};

// Starts a layout: clears `out` and sets the scrolling part below `fixedTop`
// pixels of the area, less a PageUp bar at its top when `in.scroll` isn't 0
// and a PageDown bar at its bottom with `downBar`, each only if 96 px is
// left (otherwise only holding Left or Right turns the page).
void begin(const CalendarLayoutInput& in, CalendarLayout& out, int fixedTop, bool downBar = false);

// Lays out a paged view: once, and again with a PageDown bar if the rest
// didn't fit.
void paged(const CalendarLayoutInput& in, CalendarLayout& out,
           void (*page)(const CalendarLayoutInput&, CalendarLayout&, bool downBar));

// The week's seven day headers across `x` to `x + width`, at the area's top,
// kMinTouchSize tall.
void dayHeaders(const CalendarLayoutInput& in, CalendarLayout& out, int x, int width);

// The hours from `y` in the scrolling part, for the columns side by side,
// with their timed events in lanes at least kMinTouchSize wide. With one
// column (the Day view) its hour lines start at the area's left, so a tap on
// a label is that hour; with several, a label belongs to no day. Returns the
// y below the last hour.
int hours(Page& page, const Column* columns, int columnCount, int y);

}  // namespace pim::ui::grid
