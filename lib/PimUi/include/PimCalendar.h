#pragma once

// Calendar views and their data (spec pim-item-screens "Calendar views and
// the view row", design D22). Each view is one class behind CalendarView,
// listed in one registry; CalendarDataSource builds each day's entries once
// for the visible range and every view reads the same lists.
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

#include "PimFrameLayout.h"
#include "PimSettings.h"

namespace pim::ui {

class CalendarDataSource;

struct DateRange {
  uint32_t first = 0;  // YYYYMMDD
  uint32_t last = 0;   // inclusive
};

enum class CalendarViewId : uint8_t { Day = 0, WeekGrid = 1, WeekBoxes = 2, Month = 3 };

// One box a view lays out; the screen draws it by kind and a tap on it
// hits its date, time or entry.
struct CalendarBox {
  enum class Kind : uint8_t {
    DayHeader,   // a day in a strip or column header: opens the day
    HourLine,    // an hour slot: a tap starts a new event at `minutes`
    EntryRow,    // an untimed entry; the screen draws entries(date)[entry]
    EventBlock,  // a timed event in its hours
  };
  Kind kind = Kind::DayHeader;
  FrameRect rect;
  uint32_t date = 0;
  uint16_t minutes = 0;   // hour line or event block: its start, in minutes from midnight
  uint16_t entry = 0;     // index into the data source's entries for `date`
  uint8_t more = 0;       // event block: further events drawn under it (lanes full)
  bool selected = false;  // the shown day
  bool today = false;
  bool cut = false;  // event block: part of it is above or below what shows
};

struct CalendarLayoutInput {
  FrameRect area;  // the content area above the view row
  uint32_t date = 0;
  uint32_t today = 0;
  Weekday firstWeekday = Weekday::Monday;
  const CalendarDataSource* source = nullptr;
  uint8_t dayStartHour = 8;  // before dayEndHour, else the defaults are used
  uint8_t dayEndHour = 18;
  // Rows and hours are at least kMinTouchSize; the screen sets them from
  // its density.
  int16_t rowHeight = kMinTouchSize;   // an untimed row
  int16_t hourHeight = kMinTouchSize;  // one hour
  int16_t labelWidth = 64;             // the hour labels at the left
  int32_t scroll = 0;                  // where the scrolling part starts: 0 or a nextScroll
};

struct CalendarLayout {
  PVector<CalendarBox> boxes;  // in drawing order; kept between layouts
  int16_t scrollTop = 0;       // screen y of the scrolling part
  int16_t scrollHeight = 0;    // its height on screen
  int32_t contentHeight = 0;   // the height of all its content
  // The scroll that shows the next page: where the first row or hour that
  // didn't fit whole starts; 0 when the rest fits. Rows and hours are never
  // cut; only an event block can be (`cut`).
  int32_t nextScroll = 0;
};

// The box a tap at (x, y) hits, the last drawn first; null if none.
const CalendarBox* calendarHit(const CalendarLayout& layout, int16_t x, int16_t y);

// The views are constant objects in the registry, never deleted through this
// type, so there is no virtual destructor: that keeps them free of static
// constructors, and out of builds that don't use them.
class CalendarView {
 public:
  virtual CalendarViewId id() const = 0;
  // The dates the view shows around `date`.
  virtual DateRange range(uint32_t date, Weekday first) const = 0;
  // `date` moved one step (a day, a week or a month) forward (+1) or back (-1).
  virtual uint32_t step(uint32_t date, int direction) const = 0;
  // The boxes for `in.date`, from entries the source has built for range().
  virtual void layout(const CalendarLayoutInput& in, CalendarLayout& out) const = 0;

 protected:
  constexpr CalendarView() = default;
  ~CalendarView() = default;
};

// The registry, in the default order. Adding a view is one class and one
// entry here. An unknown index or id gives the nearest view or Day, so a
// stored setting from another version still opens a view.
size_t calendarViewCount();
const CalendarView& calendarViewAt(size_t index);
const CalendarView& calendarView(CalendarViewId id);

// The week number shown for the week starting `weekStart`: the ISO 8601
// number of the week holding its fourth day, so weeks starting Monday get
// their ISO number.
int weekNumber(uint32_t weekStart);

// One entry on one day.
struct CalendarEntry {
  enum class Kind : uint8_t { Event, Task, Birthday, Anniversary };
  Kind kind = Kind::Event;
  RecordId item{};
  uint8_t day = 0;                            // index of the day shown on, from the range's first
  RecordId series{};                          // event: its series, zero for a single event
  uint32_t date = 0;                          // event: this occurrence's start; task: its due date
                                              // (earlier than the day when carried); others: the day
  uint32_t endDate = 0;                       // event: inclusive; others: `date`
  uint16_t startTime = ItemSummary::kNoTime;  // event
  uint16_t endTime = ItemSummary::kNoTime;
  bool repeating = false;  // event from a series, or a repeating task
  bool done = false;       // task
  bool carried = false;    // an undone floating task carried to today
  bool marked = false;     // the item has a body or attached items

  // In an hour slot: a one-day event with a start time. Multi-day events
  // are untimed on every day they cover, but keep their times.
  bool timed() const { return startTime != ItemSummary::kNoTime && date == endDate; }
};

// The Day view (spec pim-item-screens "Day view"): a strip of the week's
// days, which stays in place, then the untimed entries and the hours with
// the timed events in them, by pages. The hours grow to take in events
// before the start or after the end; events that overlap share the width
// in lanes at least kMinTouchSize wide.
void layoutDay(const CalendarLayoutInput& in, CalendarLayout& out);

class CalendarDataSource {
 public:
  // Builds the entries of every day in `range` once. A range longer than
  // kMaxDays is cut to kMaxDays from its start (see range()). `today` (0 if
  // unknown) is where undone floating tasks due earlier are carried to;
  // repeating tasks show only their latest missed date before it.
  static constexpr uint32_t kMaxDays = 42;  // six weeks: the Month view
  void build(const PimStore& store, DateRange range, uint32_t today);
  DateRange range() const { return shown; }
  // The entries of `date`, untimed first (events, birthdays and
  // anniversaries, carried tasks, other tasks), then timed events by start
  // time; none outside the range. Valid until the next build().
  const CalendarEntry* entries(uint32_t date, size_t& count) const;

 private:
  DateRange shown;
  // Kept between builds so a rebuild of the same size allocates nothing.
  PVector<CalendarEntry> all;  // sorted by day, then in order
  PVector<uint32_t> dayFirst;  // index into `all` per day, plus the end
};

}  // namespace pim::ui
