#pragma once

// Today (spec pim-home, design D9): the Now page of widgets, how its rows
// and the timeline's are marked, and where the screen is, kept in the
// history. The timeline pages come from PimTimeline.
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

#include "PimEventTime.h"
#include "PimHistory.h"
#include "PimSettings.h"
#include "PimTimeline.h"

namespace pim::ui {

// Where Today is: the Now page, or a timeline page built from `anchor`
// going `forward` or back (the request, as PimTimeline.h says to keep it).
struct TodayPlace {
  bool now = true;
  bool forward = true;
  TimelineKey anchor;
};
// The Now page packs to a zero anchor, and a zero anchor reads as the Now
// page, so a fresh history entry opens there.
ScrollAnchor toAnchor(const TodayPlace& place);
TodayPlace todayPlace(const ScrollAnchor& anchor);

// One entry of a list widget.
struct WidgetEntry {
  enum class Kind : uint8_t { Event, Birthday, Anniversary, Task, Note, Notebook };
  Kind kind = Kind::Event;
  RecordId item{};
  // Event: its occurrence's start date (to open it). Task: its due date (0:
  // none; before today: overdue). Birthday, anniversary: the day.
  uint32_t date = 0;
  uint32_t day = 0;                        // event: the day it is listed on
  uint32_t occurrence = 0;                 // event: its start date in its own zone, to open it
  uint16_t minute = ItemSummary::kNoTime;  // event: its start, on its first day only
  uint16_t dayCount = 1;                   // event: the days it covers
};

// The list widgets' entries: the first `limit` in `out`, in the order shown;
// each returns how many there are in all, for "N more".
// Schedule: events (not birthdays) from today for `days` days. Each day
// lists untimed entries first, then by start time, as the timeline does: a
// multi-day event is at its start time on its first day and untimed on the
// others.
size_t scheduleEntries(const PimStore& store, uint32_t today, uint8_t days, size_t limit, PVector<WidgetEntry>& out,
                       const EventTimes& times);
// Due tasks not done: overdue ones (the oldest first, if `shown` includes
// them), today's, then for AllOpen later ones by due date and undated ones
// by title.
size_t dueTaskEntries(const PimStore& store, uint32_t today, DueTasksShown shown, size_t limit,
                      PVector<WidgetEntry>& out);
// Notes, the latest created or changed first.
size_t recentNoteEntries(const PimStore& store, size_t limit, PVector<WidgetEntry>& out);
// Birthdays and anniversaries from today for 7 days, by day.
size_t birthdayEntries(const PimStore& store, uint32_t today, size_t limit, PVector<WidgetEntry>& out);

// The icon at a row's left (owner, 2026-12-11: icons, not words, mark kinds).
// Rain: an outdoor event with a rain warning (spec pim-weather).
enum class RowMark : uint8_t { None, Event, TaskOpen, TaskDone, TaskOverdue, Note, Birthday, Anniversary, Rain };
// The text at a row's right: a time, a date, or both; All day; Day n of m.
struct RowWhen {
  enum class Kind : uint8_t { None, Time, Date, DateTime, AllDay, DayOf };
  Kind kind = Kind::None;
  uint32_t date = 0;
  uint16_t minute = 0;
  uint16_t dayIndex = 0;  // DayOf: 0 = the first day
  uint16_t dayCount = 1;
};
RowMark timelineMark(const TimelineRow& row);
RowWhen timelineWhen(const TimelineRow& row);
// A widget entry listed on a Now page shown on `today`.
RowMark widgetMark(const WidgetEntry& entry, uint32_t today);
RowWhen widgetWhen(const WidgetEntry& entry, uint32_t today);

// One line of the Now page.
struct NowLine {
  enum class Kind : uint8_t {
    Single,   // a one-line widget: date and battery, reading, quick note
    Heading,  // a list widget's name; `more` entries did not fit
    Entry,    // entry `entry` of the widget's list
  };
  WidgetKind widget = WidgetKind::DateClock;
  Kind kind = Kind::Single;
  uint16_t entry = 0;
  uint16_t more = 0;
};

bool singleLineWidget(WidgetKind widget);
// Lays out `count` widgets (top to bottom; `entries[i]` is widget i's total
// entries, ignored for one-line widgets) in at most `maxLines` lines. Each
// widget gets one line (a list widget its heading); widgets that don't fit
// are left out from the bottom. The lines left go to the list widgets' entries
// one at a time, top widget first, so each shows some before any shows all;
// a heading says how many did not fit. Returns the lines written to `out`,
// which holds at least `maxLines`. An entry line's index is below maxLines.
size_t layoutNowBlock(const WidgetKind* widgets, const uint16_t* entries, size_t count, size_t maxLines, NowLine* out);

}  // namespace pim::ui
