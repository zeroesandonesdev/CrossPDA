#pragma once

// Calendar views and their data (spec pim-item-screens "Calendar views and
// the view row", design D22). Each view is one class behind CalendarView,
// listed in one registry; CalendarDataSource builds each day's entries once
// for the visible range and every view reads the same lists.
#include <PimStore.h>

#include <cstddef>
#include <cstdint>
#include <utility>

#include "PimEventTime.h"
#include "PimFrameLayout.h"
#include "PimSettings.h"

namespace pim::ui {

class CalendarDataSource;

struct DateRange {
  uint32_t first = 0;  // YYYYMMDD
  uint32_t last = 0;   // inclusive
};

enum class CalendarViewId : uint8_t { Day = 0, WeekGrid = 1, WeekBoxes = 2, Month = 3 };

// What the Calendar shows (spec pim-item-screens "What each Calendar mode
// shows"): events, birthdays and anniversaries, or tasks.
enum class CalendarMode : uint8_t { Events = 0, Tasks = 1 };

// One box a view lays out; the screen draws it by kind and a tap on it
// hits its date, time or entry.
struct CalendarBox {
  enum class Kind : uint8_t {
    DayHeader,    // a day in a strip or column header: opens the day
    HourLine,     // an hour slot: a tap starts a new event at `minutes`
    EntryRow,     // an untimed entry; the screen draws entries(date)[entry]
    EventBlock,   // a timed event in its hours
    MoreRow,      // "N more" (`more`) for a day's untimed entries: opens the day
    DayBox,       // a whole day in Week boxes or Month: its date at the top; opens the day
    Line,         // drawn only: entries(date)[entry]'s time and title, or "N more" if `more`
    WeekNumber,   // drawn only: the number of the week starting `date`
    WeekdayName,  // drawn only: a column's weekday, `entry` = Weekday (1 = Monday; names[entry - 1])
    Marks,        // drawn only: a mark per entry of the day; `more` = how many
    PageUp,       // the bar that shows the page before (owner, 2026-12-09)
    PageDown,     // the bar that shows the next page
  };
  // Boxes a tap never hits: the box under them is hit.
  static constexpr bool drawnOnly(const Kind kind) {
    return kind == Kind::Line || kind == Kind::WeekNumber || kind == Kind::WeekdayName || kind == Kind::Marks;
  }

  FrameRect rect;
  uint32_t date = 0;
  uint16_t minutes = 0;  // hour line or event block: its start, in minutes from midnight
  uint16_t entry = 0;    // index into the data source's entries for `date`
  Kind kind = Kind::DayHeader;
  // Event block: events not drawn (lanes full). MoreRow, Line, Month's
  // DayBox: entries not shown. Marks: how many entries the day has.
  uint8_t more = 0;
  bool selected = false;  // the shown day
  bool today = false;
  bool cut = false;      // event block: part of it is above or below what shows
  bool label = false;    // hour line: the screen draws the hour's label at the area's left
  bool outside = false;  // Month: a day of a neighbouring month, greyed
};
static_assert(sizeof(CalendarBox) == 24, "kept small: a page holds up to ~140");

struct CalendarLayoutInput {
  FrameRect area;  // the content area above the view row
  uint32_t date = 0;
  uint32_t today = 0;
  Weekday firstWeekday = Weekday::Monday;
  const CalendarDataSource* source = nullptr;
  uint8_t dayStartHour = 8;  // before dayEndHour, else the defaults are used
  uint8_t dayEndHour = 18;
  // Rows and hours are at least kMinTouchSize. The defaults suit the
  // organiser's fonts; the Calendar screen uses them as they are.
  int16_t rowHeight = kMinTouchSize;   // an untimed row
  int16_t hourHeight = kMinTouchSize;  // one hour
  int16_t labelWidth = 64;             // the hour labels at the left
  int16_t lineHeight = 28;             // a drawn-only line of small text
  bool monthTitles = false;            // Month: titles in the days, not marks
  // Day and Week grid: false for tasks, which have no times: rows only, with
  // no hours, label column or week-number box (the Week grid becomes a list
  // by date). Week boxes and Month ignore it.
  bool hours = true;
  int32_t scroll = 0;  // where the scrolling part starts: 0 or a nextScroll
};

struct CalendarLayout {
  PVector<CalendarBox> boxes;  // in drawing order; kept between layouts
  int16_t scrollTop = 0;       // screen y of the scrolling part
  int16_t scrollHeight = 0;    // its height on screen
  int32_t contentHeight = 0;   // the height of all its content
  // The scroll that shows the next page: where the first row or hour that
  // didn't fit whole starts; 0 when the rest fits. Rows and hours are never
  // cut; only an event block can be (`cut`). In the Day view and Week
  // grid a PageUp bar (48 px) shows when `scroll` isn't 0 and a PageDown
  // bar when nextScroll isn't, if 96 px is left for them; the screen keeps
  // the earlier page starts for PageUp.
  int32_t nextScroll = 0;
};

// The box a tap at (x, y) hits, the last drawn first, skipping drawn-only
// boxes; null if none.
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

// The registry, in the default order. Adding a view takes one class, an
// entry here, its view-row name (CalendarScreen) and a larger
// CalendarSettings::kViews (a static_assert checks the two agree). An unknown index or id gives the nearest view or
// Day, so a stored setting from another version still opens a view.
size_t calendarViewCount();
const CalendarView& calendarViewAt(size_t index);
const CalendarView& calendarView(CalendarViewId id);

// The week number shown for the week starting `weekStart`: the ISO 8601
// number of the week holding its fourth day, so weeks starting Monday get
// their ISO number.
int weekNumber(uint32_t weekStart);

// One entry on one day.
struct CalendarEntry {
  enum class Kind : uint8_t { Event, Task, Birthday, Anniversary, Target };
  Kind kind = Kind::Event;
  RecordId item{};                            // Target: the project
  uint8_t day = 0;                            // index of the day shown on, from the range's first
  RecordId series{};                          // event: its series, zero for a single event
  uint32_t date = 0;                          // event: this occurrence's start; task: its due date
                                              // (earlier than the day when carried); others: the day
  uint32_t endDate = 0;                       // event: inclusive; others: `date`
  uint32_t occurrence = 0;                    // event: its start date in its own zone, to open it
  uint16_t startTime = ItemSummary::kNoTime;  // event
  uint16_t endTime = ItemSummary::kNoTime;
  bool repeating = false;  // event from a series, or a repeating task
  bool done = false;       // task
  bool carried = false;    // an undone task due earlier, carried to today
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

// The Week grid (spec "Week grid"): the week number (above the hour
// labels) and the seven day headers stay in place; below them, by pages,
// each day's untimed entries in up to two rows (one in landscape), the
// last saying "N more" when there are more, and the hours with each day's
// events in its column. Without hours (Tasks mode) it is a list by pages:
// each day with tasks as a DayHeader on the left (beside its first row,
// and again at a page's top) and its tasks as EntryRows on the right.
void layoutWeekGrid(const CalendarLayoutInput& in, CalendarLayout& out);

// Week boxes (spec "Week boxes"): seven day boxes in date order, the first
// four days then the last three, as two columns in portrait or two rows in
// landscape. Today, if in the week (else the shown day), is twice the size
// of the others in its column or row.
// Each box lists its entries as lines, then how many more; a tap anywhere
// in it opens the day.
void layoutWeekBoxes(const CalendarLayoutInput& in, CalendarLayout& out);

// The Month view (spec "Month view"): the weekday names, then a row per
// week with its number and seven day boxes; days of the neighbouring months
// are `outside`. A day shows marks for its entries, or with `monthTitles`
// in portrait up to two title lines (as many as fit), the rest counted on
// the day box. Landscape always shows marks. No pages.
void layoutMonth(const CalendarLayoutInput& in, CalendarLayout& out);

class CalendarDataSource {
 public:
  // Builds the entries of `mode` for every day in `range` once, from every
  // notebook. A range longer than kMaxDays is cut to kMaxDays from its start
  // (see range()). `today` (0 if unknown) is where undone tasks due earlier
  // are carried to; repeating tasks show only their latest missed date
  // before it. Both modes add projects' target markers (design D10).
  static constexpr uint32_t kMaxDays = 42;  // six weeks: the Month view
  // Events with a time zone are shown in the device's time (`times`).
  void build(const PimStore& store, DateRange range, uint32_t today, CalendarMode mode, const EventTimes& times);
  DateRange range() const { return shown; }
  // The entries of `date`: untimed events, then birthdays, anniversaries
  // and target markers together by title, then timed events by start time;
  // or target markers, carried tasks (the oldest first), then the day's
  // tasks. None outside the range. Valid until the next build().
  const CalendarEntry* entries(uint32_t date, size_t& count) const;
  // All the entries, day by day, and where `date`'s entries start; a screen keeps
  // what it draws for each (titles) in the same order.
  size_t entryCount() const { return all.size(); }
  size_t firstOf(uint32_t date) const;
  void swap(CalendarDataSource& other) noexcept {
    std::swap(shown, other.shown);
    all.swap(other.all);
    dayFirst.swap(other.dayFirst);
  }

 private:
  DateRange shown;
  // Kept between builds so a rebuild of the same size allocates nothing.
  PVector<CalendarEntry> all;  // sorted by day, then in order
  PVector<uint32_t> dayFirst;  // index into `all` per day, plus the end
};

}  // namespace pim::ui
