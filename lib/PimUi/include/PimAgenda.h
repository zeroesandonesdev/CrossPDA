#pragma once

// The Agenda (spec pim-timeline, design D40): one day per page, the day's
// entries in time order, not grouped by kind. A page is built when shown,
// from that day alone: its event occurrences, the time index for that day,
// one pass over the items for due tasks and birthdays, the alarms and the
// reading log. What each day lists:
// - alarms that are on, today and later: a repeating one on each of its
//   weekdays, a one-time one on the day it will ring (nextAlarmTime);
// - events: a timed one at its start on its first day, at the top of the
//   day otherwise (all day, and later days of a multi-day event). An
//   event's creation is not an entry, so one made today for tomorrow is on
//   tomorrow only;
// - tasks due that day, as the Calendar's Tasks mode (and the old Today)
//   lists them (PimStore::tasksDueBetween): a dated task on its due date, a
//   repeating one on each date due but before today only on its latest
//   missed date, and every undone task due earlier, floating or not, on
//   today too; and on today only, every undone task with no due date
//   (owner, 2026-12-15), after the dated ones, in the Tasks list's default
//   order. A task has no time of its own: today's are at the current
//   minute (floating), the oldest due first; other days' at the top. A task that is also an event is listed
//   once, as its occurrence;
// - tasks done that day, at their completion;
// - birthdays and anniversaries, at the top of the day;
// - notes and contacts at their latest creation or change, if it was that
//   day (an item that is also a task or event is listed as that instead);
// - books opened that day (PimReadingLog.h), at the time of opening.
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

#include "PimReadingLog.h"
#include "PimSettings.h"

namespace pim::ui {

class EventTimes;  // PimEventTime.h

constexpr uint8_t kMaxAgendaReach = 7;

// What the Agenda shows (Settings, Organiser, Agenda view).
struct AgendaFilter {
  uint8_t daysBack = kMaxAgendaReach;  // 0 (None) to 7
  uint8_t daysAhead = kMaxAgendaReach;
  bool dueTasks = true;        // Tasks: All, or Due only
  bool completedTasks = true;  // Tasks: All, or Completed only
  bool notes = true;           // notes created or edited
  bool birthdays = true;       // birthdays and anniversaries
  // Only these notebooks and those below them; empty, or none left: all.
  PVector<RecordId> notebooks;
  // Only these categories of each kind (AgendaKind); a kind with every
  // ticked tag gone and None not ticked shows all. Entries are filtered by
  // the kind they are listed as: an event that is also a task by Events, a
  // contact's birthday or anniversary by Contacts. Alarms and reading are
  // never filtered.
  AgendaCategories categories[kAgendaKinds];
};
// `stored` as the store has it now: each tag as its category
// (categoryOfTag()), once, and tags that no longer exist dropped. A kind
// with nothing ticked left reads as all.
AgendaCategories liveAgendaCategories(const PimStore& store, const AgendaCategories& stored);
// The stored settings, with the days capped at 7 (the Today timeline's
// 30 and 90 day defaults read as 7).
AgendaFilter agendaFilter(const TimelineSettings& settings);
// The first and last days Earlier and Later reach from `today`.
uint32_t firstAgendaDay(uint32_t today, const AgendaFilter& filter);
uint32_t lastAgendaDay(uint32_t today, const AgendaFilter& filter);

struct AgendaEntry {
  enum class Kind : uint8_t { Alarm, Event, Birthday, Anniversary, Task, TaskDone, Note, Contact, Reading };
  Kind kind = Kind::Event;
  int16_t minute = -1;      // local minute of the day; -1: the top of the day
  bool floating = false;    // today's task, at the current minute
  RecordId item{};          // Event, Birthday, Anniversary, Task, TaskDone, Note, Contact
  uint32_t occurrence = 0;  // Event: its start date in its own zone, to open it
  uint16_t dayIndex = 0;    // Event: this day of the occurrence, 0 = the first
  uint16_t dayCount = 1;    // Event: the days it covers
  uint32_t dueDate = 0;     // Task: the date it is due (0: none); before today: overdue
  uint16_t index = 0;       // Alarm: in the alarms; Reading: in the openings; undated Task: its place
};

struct AgendaDay {
  uint32_t date = 0;   // YYYYMMDD, the page's day
  uint32_t today = 0;  // the local date and minute now
  uint16_t nowMinute = 0;
  const PVector<Alarm>* alarms = nullptr;
  const PVector<ReadingOpen>* reading = nullptr;
};

// For tests: what building a day read.
struct AgendaStats {
  size_t timedVisited = 0;  // time-index entries visited
  size_t occurrences = 0;   // event occurrences read
};

// The day's entries in time order, in the device's time (`times`). Days
// outside the reach still build (the screen keeps to it).
void buildAgendaDay(const PimStore& store, const EventTimes& times, const AgendaFilter& filter, const AgendaDay& day,
                    PVector<AgendaEntry>& out, AgendaStats* stats = nullptr);

// The first entry at or after `nowMinute` (floating tasks are at it), or
// the last entry: where today's page opens.
size_t agendaNowIndex(const PVector<AgendaEntry>& entries, uint16_t nowMinute);

// A day with more entries than `rows` lines is shown in parts: a part after
// the first starts with an Earlier line, and a part with entries left after
// it ends with a More line. `rows` counts both lines; at least 3.
struct AgendaPart {
  size_t first = 0;  // the first entry shown
  size_t count = 0;
  bool earlier = false;  // an Earlier line comes first
  size_t more = 0;       // entries after the part; a More line if not 0
};
size_t agendaPartCount(size_t total, size_t rows);
// Part `part` (past the last: the last).
AgendaPart agendaPart(size_t total, size_t rows, size_t part);
// The part holding entry `index`.
size_t agendaPartOf(size_t total, size_t rows, size_t index);

// The history's anchor for a page: 0 is today's page, opened at the current
// time (so after midnight it is the new today). Parts above 63 are kept as 63.
constexpr uint8_t kMaxAgendaPart = 63;
int64_t agendaAnchor(uint32_t date, uint8_t part);
void agendaPlace(int64_t anchor, uint32_t& date, uint8_t& part);

}  // namespace pim::ui
