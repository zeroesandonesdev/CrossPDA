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
  bool repeating = false;                // has a rule (kRepeats), as TaskRow::repeating
};

// The caller owns the rows (PSRAM vectors).
struct ProjectGroups {
  PVector<ProjectRow> rows[kProjectGroupCount];
  const PVector<ProjectRow>& of(ProjectGroup group) const { return rows[static_cast<size_t>(group)]; }
  size_t count(ProjectGroup group) const { return of(group).size(); }
};

// The project's members the screens show: explicit members only, not
// trashed, and private ones only while private items are shown. Sorted by
// ID, so it can be searched (memberTaskRows() in PimList.h).
PVector<RecordId> projectMembers(const PimStore& store, const RecordId& project);

// Fills `out` (cleared first) from projectMembers(). Open tasks use taskOpen() (PimList.h), and are
// ordered by due date (none last), then priority, then title. Events: those
// with an occurrence still going on `today` or later (a changed occurrence
// counts for its series) by that date and time; then Earlier ones, newest
// first; a series with no date found either way is upcoming with no date.
// Notes by change, newest first; contacts by last name, as the Contacts app.
// `today` 0 (unknown): repeating tasks are open with no date, and every
// event is upcoming with no date.
void projectGroups(const PimStore& store, const EventTimes& times, const RecordId& project, uint32_t today,
                   ProjectGroups& out);
// The same from `members`, as projectMembers() gives them, for a caller
// that also needs the list (memberTaskRows()).
void projectGroups(const PimStore& store, const EventTimes& times, const PVector<RecordId>& members, uint32_t today,
                   ProjectGroups& out);

// The Project view's pages (design D11, D18). After the header, each group
// with rows is a heading, then its rows; empty groups have no heading. Every
// page with rows starts with a heading: the group's own when the page starts
// at its first row, else its "(continued)" heading. A heading is never last
// on a page: it moves to the next page with its first row. Each page after
// the first holds at least one row, however small the sizes. ("Overview"
// is historical: the view's first tab before D18.)
struct OverviewPage {
  uint8_t group = kProjectGroupCount;  // the page's first group; kProjectGroupCount: no rows on it
  uint16_t row = 0;                    // its first row there; above 0, the heading is "(continued)"
};
struct OverviewSizes {
  int16_t firstHeight = 0;  // page 1, below the header
  int16_t height = 0;       // later pages
  int16_t headingHeight = 0;
  int16_t rowHeight = 0;
  uint8_t maxTaps = 255;                               // tap areas a page's headings and rows may use
  uint8_t firstTaps = 0;                               // of those, used on page 1 above the sections
  uint8_t headingTaps = 1;                             // a heading's tap areas (0: not tapped)
  uint8_t rowTaps[kProjectGroupCount] = {1, 1, 1, 1};  // a row's, by group (a task row and its tick box: 2)
};
// Fills `out` (cleared first, at least one page) for groups of `counts`
// rows. Page 1 has no rows (the header alone, or the empty project) when no
// group has rows or a heading and a row don't fit under the header.
void overviewPages(const size_t (&counts)[kProjectGroupCount], const OverviewSizes& sizes, PVector<OverviewPage>& out);

// The members Delete names as kept (design D11): tasks (done ones too),
// events, notes and contacts, in ProjectGroup order; an item with two roles
// counts in both. Counts projectMembers().
void projectMemberCounts(const PimStore& store, const RecordId& project, size_t (&counts)[kProjectGroupCount]);

// The projects (none trashed; private ones only while shown), by target
// date, those without one last, then by title ignoring case (design D18:
// no status filter). The caller owns the PSRAM vector.
PVector<RecordId> projectList(const PimStore& store);

// An item's projects (design D11, D18), for its Projects row and Details >
// Projects: the projects `item` is in, then every other project, each part in projectList()'s order, so a list cut to
// 40 keeps every membership unless the item is in more than 40 projects. Trashed projects, and private ones while
// hidden, are left out.
struct ProjectChoice {
  RecordId id{};
  bool member = false;
};
PVector<ProjectChoice> projectChoices(const PimStore& store, const RecordId& item);
// Whether `member` is in `project` (an "in project" link).
bool inProject(const PimStore& store, const RecordId& member, const RecordId& project);
// Every item in a listed project (none trashed; private ones only while
// shown), sorted by ID, once each: what the Tasks list's No project leaves
// out (D17). A trashed project's members count as in no project.
PVector<RecordId> anyProjectMembers(const PimStore& store);

}  // namespace pim::ui
