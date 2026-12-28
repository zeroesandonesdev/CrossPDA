#pragma once

// What a project shows (pim-projects design D9): its members in four
// groups, in this order, each with its count (D5: counts, not progress).
// Only explicit members ("in project" links); trashed members and private
// ones while the PIN hasn't been entered are left out. An item with two
// roles is in each matching group. Event dates are the device's (design
// D19), as the Agenda and Calendar show them.
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

#include "PimEventTime.h"

namespace pim::ui {

enum class ProjectGroup : uint8_t { OpenTasks, Events, Notes, Contacts };
constexpr size_t kProjectGroupCount = 4;

// How far ahead an event's next date is looked for: ten years, which bounds
// the walk for a series whose dates are all excluded or far off.
constexpr int32_t kEventLookAheadDays = 3653;

struct ProjectRow {
  RecordId id{};
  // Open tasks: the due date; a repeating task's missed date if it has one,
  // else its next, as the Tasks list ticks them (0: none). Events: the
  // device date of the next occurrence, or of the last one when Earlier.
  uint32_t date = 0;
  uint16_t time = ItemSummary::kNoTime;  // Events: that occurrence's device start time
  bool earlier = false;                  // Events: no occurrence on or after today
  bool missed = false;                   // Open tasks: `date` is a repeating task's missed date
  bool repeating = false;                // in the store's repeat index
};

// The caller owns the rows (PSRAM vectors).
struct ProjectGroups {
  PVector<ProjectRow> rows[kProjectGroupCount];
  const PVector<ProjectRow>& of(ProjectGroup group) const { return rows[static_cast<size_t>(group)]; }
  size_t count(ProjectGroup group) const { return of(group).size(); }
};

// Fills `out` (cleared first). Open tasks use taskOpen() (PimList.h), and are
// ordered by due date (none last), then priority, then title. Events: those
// with an occurrence still going on `today` or later (a changed occurrence
// counts for its series) by that date and time; then Earlier ones, newest
// first; a series with no date found either way is upcoming with no date.
// Notes by change, newest first; contacts by last name, as the Contacts app.
// `today` 0 (unknown): repeating tasks are open with no date, and every
// event is upcoming with no date.
void projectGroups(const PimStore& store, const EventTimes& times, const RecordId& project, uint32_t today,
                   ProjectGroups& out);

}  // namespace pim::ui
