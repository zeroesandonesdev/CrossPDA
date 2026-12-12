#pragma once

// The Today timeline, built a page at a time (spec pim-timeline, design D9).
// The timeline runs from the reach back to the reach ahead. Past entries
// (side 0) come before the Now block, future entries (side 1) after it:
// - past: events that have started (each day of a multi-day event), notes at
//   their latest creation or change, tasks at their completion;
// - future: events from now on, open tasks on their due date (overdue ones
//   on today, oldest first, with their due date; a repeating task on its
//   missed date if it has one, else its next), and contacts' birthdays and
//   anniversaries, all day.
// A page is filled from its anchor in one direction, a window of dates at a
// time: a week, doubled after each window that added nothing, up to 56 days.
// A window keeps only the page's worth of rows nearest the anchor. The time index (notes, completed tasks) is read only
// within each window. Events, due tasks and birthdays are found by going through every item once per window, so a page
// costs (items x windows read); the reach only matters through the number of windows. A page never holds both sides:
// the screen draws the Now block between them.
//
// Restoring a page: the history keeps the request's anchor (toAnchor), not
// the rows. Calling buildTimelinePage again with that anchor, the same
// direction, and the same today and nowMinute gives the same page (unless
// the store changed): entries move between the sides as Now moves.
#include <PimStore.h>

#include <cstdint>

#include "PimHistory.h"
#include "PimSettings.h"

namespace pim::ui {

// Converts stored times (milliseconds since 1970, UTC) to the local date and
// minute of the day, and back.
class LocalTime {
 public:
  virtual void split(int64_t ms, uint32_t& date, uint16_t& minute) const = 0;
  virtual int64_t join(uint32_t date, uint16_t minute) const = 0;

 protected:
  ~LocalTime() = default;
};

// A fixed offset from UTC, in minutes, for the tests. The device uses a
// ZoneTime on its own rule (PimTimeZone.h, PimRowText.h).
class FixedOffsetTime final : public LocalTime {
 public:
  explicit FixedOffsetTime(int32_t offsetMinutes = 0) : offset(offsetMinutes) {}
  void split(int64_t ms, uint32_t& date, uint16_t& minute) const override;
  int64_t join(uint32_t date, uint16_t minute) const override;

 private:
  int32_t offset;
};

// A place on the timeline; entries are ordered by these fields in turn, and
// no two entries share a key.
struct TimelineKey {
  uint8_t side = 1;     // 0: past, 1: future
  uint32_t date = 0;    // YYYYMMDD; 0 with side 1: the Now point
  int16_t minute = -2;  // -1: all day; -2: before every entry of the day
  // At one time: the Calendar's order (PimCalendar.cpp order()): events,
  // birthdays, anniversaries, overdue tasks, tasks due, then done tasks and
  // notes. The Calendar ranks birthdays and anniversaries together; here
  // they differ, so a contact's two dates on one day have two keys.
  uint8_t order = 0;
  // Event: the day of the occurrence (0 = its first), as overlapping
  // occurrences of one series can share a day. Overdue task: its due date,
  // as a day number, so the oldest comes first.
  uint32_t sub = 0;
  // Last, ties are broken by record ID, where the Calendar uses the title
  // first: a kept anchor holds only the ID and packed time, and a title can
  // change before the page is restored, so ordering by it could move the
  // anchor.
  RecordId item{};

  bool operator<(const TimelineKey& other) const;
  bool operator==(const TimelineKey& other) const;
};

// The Now point: forward from it is the future, backward the past.
inline TimelineKey nowKey() { return TimelineKey{}; }
// The Now point packs to a zero ScrollAnchor, and a zero anchor reads as Now.
ScrollAnchor toAnchor(const TimelineKey& key);
TimelineKey fromAnchor(const ScrollAnchor& anchor);

struct TimelineRow {
  enum class Kind : uint8_t {
    DayHeader,
    Birthday,     // a contact's birthday, all day
    Anniversary,  // a contact's anniversary, all day
    Event,        // a day of an event occurrence
    TaskDue,      // an open task on its due date, or overdue on today
    TaskDone,     // a task at its completion (or later edit, if it is a note too)
    Note,         // a note at its latest creation or change
  };
  Kind kind = Kind::DayHeader;
  // The row's place: its day is key.date, its time key.minute, its item
  // key.item. A header has the key of the first entry under it.
  TimelineKey key;
  uint32_t occurrence = 0;  // Event: the occurrence's start date, to open it
  uint16_t dayIndex = 0;    // Event: this day of the occurrence, 0 = first
  uint16_t dayCount = 1;    // Event: the days it covers
  uint32_t dueDate = 0;     // TaskDue: the due date; before key.date if overdue
};

// What is shown (spec "What the timeline shows is configurable", "Reach").
using TimelineFilter = TimelineSettings;
// The stored settings as a filter, with the days capped at 365.
TimelineFilter timelineFilter(const HomeSettings& settings);

class EventTimes;  // PimEventTime.h

struct TimelineRequest {
  TimelineKey anchor;     // exclusive: the page starts just past it
  bool forward = true;    // towards the future
  uint16_t maxRows = 12;  // entries and day headers
  uint32_t today = 0;     // the local date and minute of now
  uint16_t nowMinute = 0;
};

struct TimelinePage {
  PVector<TimelineRow> rows;  // in time order, oldest first; each day starts with its header
  // The first and last entries' keys: the anchors for the pages before and after.
  TimelineKey first;
  TimelineKey last;
  // Whether there are entries before and after the page. The flag for the
  // side the page came from (moreBefore going forward, moreAfter going back)
  // is always true: that page may be Now or empty.
  bool moreBefore = false;
  bool moreAfter = false;
  // The page stopped at Now: the next page that way is the Now page.
  bool reachesNow = false;
};

// For tests: what building a page read.
struct TimelineStats {
  uint32_t windows = 0;       // date windows read
  size_t timedVisited = 0;    // time-index entries visited
  size_t maxCandidates = 0;   // the most rows one window held
  size_t maxOccurrences = 0;  // the most event occurrences one window read
};

// Builds one page, in the device's time (`times`, which also moves events
// with a time zone). Notebook IDs in the filter that no longer exist are
// ignored; if none is left, every notebook is shown.
void buildTimelinePage(const PimStore& store, const EventTimes& times, const TimelineFilter& filter,
                       const TimelineRequest& request, TimelinePage& page, TimelineStats* stats = nullptr);

}  // namespace pim::ui
