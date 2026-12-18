#pragma once

// The Agenda as one timeline (owner 2026-12-18): the days of the reach run
// on from page to page, each day starting with its date line, and the
// pages are cut around the current time. Page 0 starts at "now" - today's
// all-day entries, the Now line, then what comes next - and later pages
// follow it; earlier pages hold what happened before now, back to the
// first day of the reach. A page that starts inside a day repeats that
// day's date line at its top. Days are read only when a page reaches them
// (spec pim-timeline "Agenda pages appear quickly").
#include <cstddef>
#include <cstdint>
#include <functional>

#include "PimAgenda.h"

namespace pim::ui {

struct AgendaLine {
  enum class Kind : uint8_t { Day, Now, Entry };
  Kind kind = Kind::Entry;
  uint32_t date = 0;      // the day the line belongs to
  bool repeated = false;  // Day: repeated at the top of a page that starts inside the day
  AgendaEntry entry;      // Entry
};

// Today's lines: the date, the timed entries before `nowMinute`, then (the
// "now" point, returned) the all-day entries, the Now line and the rest
// (floating tasks are at the current minute, so after Now). Another day:
// the date, then its entries; returns the line count.
size_t agendaDayLines(const PVector<AgendaEntry>& entries, uint32_t date, bool today, uint16_t nowMinute,
                      PVector<AgendaLine>& out);

class AgendaTimeline {
 public:
  // Reads one day's entries, in time order.
  using DayReader = std::function<void(uint32_t date, PVector<AgendaEntry>& out)>;

  // Starts again from now: only today is read. `today` 0 (the clock is not
  // set): no pages. `rows`: the lines the now page and later ones hold,
  // `pastRows` the earlier ones (each at least 2).
  void reset(uint32_t today, uint16_t nowMinute, uint32_t firstDay, uint32_t lastDay, size_t rows, size_t pastRows,
             DayReader read);

  // Page `page` (0: the now page; below 0: the past) into `out`, the nearest
  // page that exists if it doesn't; returns the page shown.
  int show(int page, PVector<AgendaLine>& out);
  bool hasPage(int page);
  size_t daysRead() const { return daysRead_; }
  // Whether a timed entry of today is at or after `from` and before `to`
  // (minutes): moving the Now line on to `to` would put it before Now.
  bool entryPassed(uint16_t from, uint16_t to) const;

 private:
  void readDay(uint32_t date, bool append);
  // Reads days until `count` lines follow `index`, or the reach ends.
  void readAfter(size_t index, size_t count);
  // Reads one more day before the first; false at the reach's start.
  bool readBefore();
  struct Span {
    size_t first = 0;  // the page's lines: [first, end)
    size_t end = 0;
  };
  // The page starting at line `first`; false if there are no lines there.
  bool forwardPage(size_t first, Span& page);
  // The page ending before line `end` (a date line just before it whose day
  // goes on at `end` is left out: the next page repeats it); false if none.
  bool backwardPage(size_t end, Span& page);
  // Moves page 0 on so that it holds the Now line.
  void keepNowOnPage(Span& page);
  // Finds the pages up to `page`; false if it doesn't exist.
  bool reach(int page);

  DayReader read_;
  PVector<AgendaLine> lines_;
  PVector<AgendaEntry> scratch_;
  uint32_t today_ = 0;
  uint16_t nowMinute_ = 0;
  uint32_t firstDay_ = 0;
  uint32_t lastDay_ = 0;
  uint32_t readFirst_ = 0;  // the days read so far
  uint32_t readLast_ = 0;
  size_t rows_ = 2;
  size_t pastRows_ = 2;
  size_t daysRead_ = 0;
  PVector<Span> future_;  // page p at [p]
  PVector<Span> past_;    // page -(k + 1) at [k]
  size_t nowAt_ = 0;
};

// The history's anchor for an Agenda page: 0 is the now page; otherwise
// the day it was shown on and the page, so another day opens at now.
int64_t agendaAnchor(uint32_t today, int page);
void agendaPlace(int64_t anchor, uint32_t& today, int& page);

}  // namespace pim::ui
