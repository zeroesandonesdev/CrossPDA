// Projects and file items in the app queries (pim-projects tasks 3.3-3.5):
// a project is never listed as a task, the target marker query takes no
// notebook, file items are left out of search and the link search, and a
// project's members are grouped as in D9; target markers show in the
// Agenda and the Calendar (task 4.5).
#include <PimAgenda.h>
#include <PimCalendar.h>
#include <PimCategories.h>
#include <PimContacts.h>
#include <PimEventTime.h>
#include <PimLinks.h>
#include <PimList.h>
#include <PimProjects.h>
#include <PimSearchResults.h>
#include <PimTimeZone.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../pim_store/StoreFixture.h"
#include "TimezoneTable.h"

using namespace pim;
using namespace pim::ui;

namespace {

constexpr uint32_t kToday = 20270129;
const FixedOffsetTime kUtc;
const EventTimes kTimes(kUtc, nullptr);

bool listsItem(const PVector<AgendaEntry>& entries, const RecordId& id) {
  for (const AgendaEntry& e : entries) {
    if (e.item == id) return true;
  }
  return false;
}

}  // namespace

TEST(PimProjects, NoTaskQueryListsAProject) {
  store_test::Device device;
  device.clock.now = kUtc.join(kToday, 9 * 60);
  store_test::Device::Session s(device);
  Item project = store_test::withRoles("Bathroom", kRoleProject);
  project.projectTarget = kToday;
  Item undated = store_test::withRoles("Garden", kRoleProject);
  Item task = store_test::withRoles("Order tiles", kRoleTask);
  task.dueDate = kToday;
  for (Item* i : {&project, &undated, &task}) ASSERT_TRUE(s.store.createItem(*i));

  // The Tasks list, with every task shown.
  const PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::Priority, kToday);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_EQ(rows[0].id, task.id);

  // The Calendar's Tasks mode: the task, and the project only as its
  // target marker.
  CalendarDataSource source;
  source.build(s.store, DateRange{kToday, kToday}, kToday, CalendarMode::Tasks, kTimes);
  size_t count = 0;
  const CalendarEntry* entries = source.entries(kToday, count);
  ASSERT_EQ(count, 2u);
  EXPECT_EQ(entries[0].kind, CalendarEntry::Kind::Target);
  EXPECT_EQ(entries[0].item, project.id);
  EXPECT_EQ(entries[1].kind, CalendarEntry::Kind::Task);
  EXPECT_EQ(entries[1].item, task.id);

  // The Agenda's day: due and undated tasks, done tasks, notes and contacts.
  AgendaDay day;
  day.date = kToday;
  day.today = kToday;
  day.nowMinute = 10 * 60;
  PVector<AgendaEntry> out;
  buildAgendaDay(s.store, kTimes, AgendaFilter{}, day, out);
  EXPECT_TRUE(listsItem(out, task.id));
  for (const AgendaEntry& e : out) {
    if (e.item == project.id) {
      EXPECT_EQ(e.kind, AgendaEntry::Kind::Target);
    }
  }
  EXPECT_FALSE(listsItem(out, undated.id));
}

// Design D10: a marker on its target date in the Agenda's all-day part and
// in both Calendar modes, whatever the Agenda's notebook filter; none for a
// trashed project.
TEST(PimProjects, TargetMarkersInTheAgendaAndCalendar) {
  store_test::Device device;
  device.clock.now = kUtc.join(kToday, 9 * 60);
  store_test::Device::Session s(device);
  Item project = store_test::withRoles("Bathroom renovation", kRoleProject);
  project.projectTarget = kToday;
  Item trashed = store_test::withRoles("Shed", kRoleProject);
  trashed.projectTarget = kToday;
  Item later = store_test::withRoles("Garden", kRoleProject);
  later.projectTarget = 20270130;
  Item fair = store_test::withRoles("Fair", kRoleEvent);
  fair.allDay = true;
  fair.startDate = kToday;
  Item call = store_test::withRoles("Call the tiler", kRoleEvent);
  call.startDate = kToday;
  call.startTime = 8 * 60;
  call.endTime = 9 * 60;
  for (Item* i : {&project, &trashed, &later, &fair, &call}) ASSERT_TRUE(s.store.createItem(*i));
  ASSERT_TRUE(s.store.trashItem(trashed.id));
  RecordId work{};
  ASSERT_TRUE(s.store.createNotebook("Work", RecordId{}, work));

  AgendaFilter filter;
  filter.notebooks.push_back(work);
  AgendaDay day;
  day.date = kToday;
  day.today = kToday;
  day.nowMinute = 10 * 60;
  PVector<AgendaEntry> out;
  buildAgendaDay(s.store, kTimes, filter, day, out);
  ASSERT_EQ(out.size(), 1u);  // the events are outside the notebook filter
  EXPECT_EQ(out[0].kind, AgendaEntry::Kind::Target);
  EXPECT_EQ(out[0].item, project.id);
  EXPECT_EQ(out[0].minute, -1);

  // Unfiltered: in the all-day part, after the all-day event and before
  // the timed one.
  out.clear();
  buildAgendaDay(s.store, kTimes, AgendaFilter{}, day, out);
  ASSERT_EQ(out.size(), 3u);
  EXPECT_EQ(out[0].item, fair.id);
  EXPECT_EQ(out[1].item, project.id);
  EXPECT_EQ(out[1].kind, AgendaEntry::Kind::Target);
  EXPECT_EQ(out[2].item, call.id);

  for (const CalendarMode mode : {CalendarMode::Events, CalendarMode::Tasks}) {
    CalendarDataSource source;
    source.build(s.store, DateRange{kToday, 20270130}, kToday, mode, kTimes);
    size_t count = 0;
    const CalendarEntry* entries = source.entries(kToday, count);
    const size_t first = mode == CalendarMode::Events ? 1 : 0;  // after the all-day event
    ASSERT_EQ(count, mode == CalendarMode::Events ? 3u : 1u);
    EXPECT_EQ(entries[first].kind, CalendarEntry::Kind::Target);
    EXPECT_EQ(entries[first].item, project.id);
    entries = source.entries(20270130, count);
    ASSERT_EQ(count, 1u);
    EXPECT_EQ(entries[0].item, later.id);
  }
}

// A project's notebook is zero (design D4), and the marker query takes no
// notebook filter (design D10).
TEST(PimProjects, TargetMarkerQueryTakesNoNotebook) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item project = store_test::withRoles("Bathroom", kRoleProject);
  project.projectTarget = kToday;
  ASSERT_TRUE(s.store.createItem(project));
  EXPECT_TRUE(isZeroId(s.store.notebookOf(*s.store.summary(project.id))));
  const PVector<PimStore::TargetMarker> markers = s.store.targetsBetween(kToday, kToday);
  ASSERT_EQ(markers.size(), 1u);
  EXPECT_EQ(markers[0].project, project.id);
}

TEST(PimProjects, SearchAndLinkSearchLeaveOutFiles) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note = store_test::withRoles("Quote notes", kRoleNote);
  Item file = store_test::withRoles("Quote", kRoleFile);
  Item fileNote = store_test::withRoles("Quote copy", kRoleFile | kRoleNote);
  Item task = store_test::withRoles("Ask for a quote", kRoleTask);
  for (Item* i : {&note, &file, &fileNote, &task}) ASSERT_TRUE(s.store.createItem(*i));

  const PVector<SearchRow> rows = searchRows(s.store, PString("quote"), kRoleNote, 20);
  for (const SearchRow& row : rows) {
    EXPECT_NE(row.id, file.id);
    EXPECT_NE(row.id, fileNote.id);
  }
  for (const uint8_t roles : {uint8_t{0}, uint8_t{kRoleNote}}) {
    for (const RecordId& id : linkableItems(s.store, task.id, roles, 20, true)) {
      EXPECT_NE(id, file.id);
      EXPECT_NE(id, fileNote.id);
    }
    const PVector<RecordId> matches = linkableMatches(s.store, task.id, PString("quote"), roles, 20, true);
    EXPECT_TRUE(store_test::contains(matches, note.id));
    EXPECT_FALSE(store_test::contains(matches, fileNote.id));
  }
  EXPECT_FALSE(store_test::contains(linkableItems(s.store, task.id, kRoleNote, 20, true), fileNote.id));
  EXPECT_TRUE(store_test::contains(linkableItems(s.store, task.id, kRoleNote, 20, true), note.id));
}

namespace {

struct ProjectCase {
  store_test::Device device;
  store_test::Device::Session s{device};
  RecordId project;
  const EventTimes* times = &kTimes;

  ProjectCase() {
    Item p = store_test::withRoles("Bathroom renovation", kRoleProject);
    EXPECT_TRUE(s.store.createItem(p));
    project = p.id;
  }
  RecordId add(Item item, bool member = true) {
    EXPECT_TRUE(s.store.createItem(item));
    if (member) {
      EXPECT_TRUE(s.store.addToProject(item.id, project));
    }
    return item.id;
  }
  RecordId task(const char* title, uint32_t due, uint8_t priority = 2, bool done = false) {
    Item t = store_test::withRoles(title, kRoleTask);
    if (due != 0) t.dueDate = due;
    t.priority = priority;
    t.done = done;
    return add(t);
  }
  RecordId event(const char* title, uint32_t start, uint32_t end = 0, const char* rule = nullptr) {
    Item e = store_test::withRoles(title, kRoleEvent);
    e.allDay = true;
    e.startDate = start;
    if (end != 0) e.endDate = end;
    if (rule != nullptr) e.repeatRule = rule;
    return add(e);
  }
  std::vector<std::string> titles(ProjectGroup group, uint32_t today) const {
    ProjectGroups groups;
    projectGroups(s.store, *times, project, today, groups);
    std::vector<std::string> out;
    for (const ProjectRow& row : groups.of(group)) {
      out.push_back(std::string(s.store.summary(row.id)->title.c_str()) + (row.earlier ? " (earlier)" : "") + " " +
                    std::to_string(row.date));
    }
    return out;
  }
};

using Titles = std::vector<std::string>;

}  // namespace

// Design D9: the four groups, their orders and counts.
TEST(PimProjects, GroupsInOrderWithCounts) {
  ProjectCase c;
  c.task("Order tiles", 20270201, 2);
  c.task("Book plumber", 20270201, 1);
  c.task("Pick grout", 0);
  c.task("Measure", 20270130);
  c.task("Strip wallpaper", 20270120, 1, true);  // done: not an open task
  c.event("Tile delivery", 20270205);
  c.event("Skip hire", 20270128, 20270130);  // going on today: upcoming
  c.event("Survey", 20270110);
  c.event("Quote visit", 20270115);
  Item older = store_test::withRoles("Tile sizes", kRoleNote);
  const RecordId olderId = c.add(older);
  c.device.clock.now += store_test::kDay;
  c.add(store_test::withRoles("Budget", kRoleNote));
  Item bob = store_test::withRoles("Bob Smith", kRoleContact);
  bob.firstName = "Bob";
  bob.lastName = "Smith";
  Item ann = store_test::withRoles("Ann Jones", kRoleContact);
  ann.firstName = "Ann";
  ann.lastName = "Jones";
  c.add(bob);
  c.add(ann);
  // Not members: a note attached to a member task, and a note in no project.
  const RecordId pipes = c.add(store_test::withRoles("Pipe sizes", kRoleNote), false);
  ASSERT_TRUE(c.s.store.attach(c.task("Fit shower", 20270301), pipes));
  c.add(store_test::withRoles("Shopping", kRoleNote), false);

  EXPECT_EQ(c.titles(ProjectGroup::OpenTasks, kToday),
            (Titles{"Measure 20270130", "Book plumber 20270201", "Order tiles 20270201", "Fit shower 20270301",
                    "Pick grout 0"}));
  EXPECT_EQ(c.titles(ProjectGroup::Events, kToday),
            (Titles{"Skip hire 20270128", "Tile delivery 20270205", "Quote visit (earlier) 20270115",
                    "Survey (earlier) 20270110"}));
  EXPECT_EQ(c.titles(ProjectGroup::Notes, kToday), (Titles{"Budget 0", "Tile sizes 0"}));
  EXPECT_EQ(c.titles(ProjectGroup::Contacts, kToday), (Titles{"Ann Jones 0", "Bob Smith 0"}));
  ProjectGroups groups;
  projectGroups(c.s.store, kTimes, c.project, kToday, groups);
  EXPECT_EQ(groups.count(ProjectGroup::OpenTasks), 5u);
  EXPECT_EQ(groups.count(ProjectGroup::Events), 4u);
  EXPECT_EQ(groups.count(ProjectGroup::Notes), 2u);
  EXPECT_EQ(groups.count(ProjectGroup::Contacts), 2u);

  // A trashed member leaves its group.
  ASSERT_TRUE(c.s.store.trashItem(olderId));
  EXPECT_EQ(c.titles(ProjectGroup::Notes, kToday), (Titles{"Budget 0"}));
}

TEST(PimProjects, ATaskAndEventIsInTwoGroups) {
  ProjectCase c;
  Item visit = store_test::withRoles("Plumber visit", kRoleTask | kRoleEvent);
  visit.dueDate = 20270203;
  visit.startDate = 20270203;
  visit.startTime = 9 * 60;
  visit.endTime = 10 * 60;
  c.add(visit);
  EXPECT_EQ(c.titles(ProjectGroup::OpenTasks, 20270129), (Titles{"Plumber visit 20270203"}));
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270129), (Titles{"Plumber visit 20270203"}));
}

// One row, as the Tasks list ticks it: the missed date if any, else the next.
TEST(PimProjects, ARepeatingTaskIsListedOnceAsATickHandlesIt) {
  ProjectCase c;
  Item weekly = store_test::withRoles("Water plants", kRoleTask);
  weekly.dueDate = 20270101;  // Fridays
  weekly.repeatRule = "FREQ=WEEKLY";
  const RecordId plants = c.add(weekly);
  // Missed on Friday 29 January, next on 5 February: the missed date.
  ProjectGroups groups;
  projectGroups(c.s.store, kTimes, c.project, 20270130, groups);
  ASSERT_EQ(groups.count(ProjectGroup::OpenTasks), 1u);
  EXPECT_EQ(groups.of(ProjectGroup::OpenTasks)[0].date, 20270129u);
  EXPECT_TRUE(groups.of(ProjectGroup::OpenTasks)[0].missed);
  EXPECT_TRUE(groups.of(ProjectGroup::OpenTasks)[0].repeating);
  // Ticked: the next date.
  ASSERT_TRUE(c.s.store.handleTaskOccurrence(plants, 20270130, true));
  projectGroups(c.s.store, kTimes, c.project, 20270130, groups);
  ASSERT_EQ(groups.count(ProjectGroup::OpenTasks), 1u);
  EXPECT_EQ(groups.of(ProjectGroup::OpenTasks)[0].date, 20270205u);
  EXPECT_FALSE(groups.of(ProjectGroup::OpenTasks)[0].missed);
  // Today unknown: open, with no date.
  EXPECT_EQ(c.titles(ProjectGroup::OpenTasks, 0), (Titles{"Water plants 0"}));
}

TEST(PimProjects, AnEndedRepeatingTaskShowsOnlyAMissedDate) {
  ProjectCase c;
  Item ended = store_test::withRoles("Pay builder", kRoleTask);
  ended.dueDate = 20270101;
  ended.repeatRule = "FREQ=WEEKLY;UNTIL=20270122";
  const RecordId pay = c.add(ended);
  EXPECT_EQ(c.titles(ProjectGroup::OpenTasks, 20270130), (Titles{"Pay builder 20270122"}));
  // Handled, with no date left: not an open task.
  ASSERT_TRUE(c.s.store.handleTaskOccurrence(pay, 20270130, true));
  EXPECT_TRUE(c.titles(ProjectGroup::OpenTasks, 20270130).empty());
}

TEST(PimProjects, RepeatingEventsShowTheirNextOrLastDate) {
  ProjectCase c;
  Item weekly = store_test::withRoles("Site meeting", kRoleEvent);
  weekly.allDay = true;
  weekly.startDate = 20270104;  // Mondays
  weekly.repeatRule = "FREQ=WEEKLY";
  weekly.excludedDates.push_back(20270201);
  c.add(weekly);
  c.event("Old classes", 20261102, 0, "FREQ=WEEKLY;UNTIL=20261120");  // 2, 9 and 16 November 2026
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270129),
            (Titles{"Site meeting 20270208", "Old classes (earlier) 20261116"}));
}

TEST(PimProjects, PrivateMembersWaitForThePin) {
  ProjectCase c;
  Item secret = store_test::withRoles("Budget", kRoleNote);
  secret.isPrivate = true;
  c.add(secret);
  c.add(store_test::withRoles("Tile sizes", kRoleNote));
  EXPECT_EQ(c.titles(ProjectGroup::Notes, 20270129), (Titles{"Tile sizes 0"}));
  c.s.store.setPrivateShown(true);
  EXPECT_EQ(c.titles(ProjectGroup::Notes, 20270129).size(), 2u);
}

TEST(PimProjects, AnEmptyProjectHasNoRows) {
  ProjectCase c;
  ProjectGroups groups;
  groups.rows[0].push_back(ProjectRow{});  // cleared first
  projectGroups(c.s.store, kTimes, c.project, 20270129, groups);
  for (size_t g = 0; g < kProjectGroupCount; ++g) EXPECT_EQ(groups.count(static_cast<ProjectGroup>(g)), 0u);
}

// A changed occurrence counts for its series' dates (design D9).
TEST(PimProjects, AMovedOccurrenceGivesTheSeriesItsNextDate) {
  ProjectCase c;
  const RecordId meeting = c.event("Site meeting", 20270104, 0, "FREQ=WEEKLY");  // Mondays
  Item moved;
  ASSERT_TRUE(c.s.store.occurrenceTemplate(meeting, 20270201, moved));
  moved.startDate = 20270203;
  moved.endDate = 20270203;
  ASSERT_TRUE(c.s.store.changeOccurrence(meeting, 20270201, moved));
  // 1 February is replaced, so it is skipped; the moved date comes first.
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270130), (Titles{"Site meeting 20270203"}));
  // The changed occurrence is not a member by itself.
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270130).size(), 1u);
}

TEST(PimProjects, EveryFutureDateMoved) {
  ProjectCase c;
  const RecordId meeting = c.event("Site meeting", 20270104, 0, "FREQ=WEEKLY;UNTIL=20270215");
  for (const uint32_t date : {20270201u, 20270208u, 20270215u}) {
    Item moved;
    ASSERT_TRUE(c.s.store.occurrenceTemplate(meeting, date, moved));
    moved.startDate = addDays(date, 2);
    moved.endDate = addDays(date, 2);
    ASSERT_TRUE(c.s.store.changeOccurrence(meeting, date, moved));
  }
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270130), (Titles{"Site meeting 20270203"}));
  // After the last moved date: Earlier, with that date.
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270301), (Titles{"Site meeting (earlier) 20270217"}));
}

namespace {

std::vector<std::string>& zoneRules() {
  static std::vector<std::string> loaded = [] {
    std::vector<std::string> out;
    for (const timezone_table::Entry& entry : timezone_table::entries()) out.push_back(entry.tz);
    return out;
  }();
  return loaded;
}

const char* zoneRuleAt(const uint8_t index) {
  return index < zoneRules().size() ? zoneRules()[index].c_str() : nullptr;
}

}  // namespace

// Dates agree with the Agenda and Calendar (design D19).
TEST(PimProjects, EventDatesAreTheDevices) {
  ProjectCase c;
  const EventTimes zoned(kUtc, zoneRuleAt);
  c.times = &zoned;
  Item call = store_test::withRoles("Call the tiler", kRoleEvent);
  call.startDate = 20270129;
  call.startTime = 23 * 60 + 30;  // 04:30 on the 30th in UTC
  call.endTime = 23 * 60 + 45;
  call.timeZone = "America/New_York";
  c.add(call);
  // Its own date has passed by the 30th, but on the device it is today.
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270130), (Titles{"Call the tiler 20270130"}));
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270131), (Titles{"Call the tiler (earlier) 20270130"}));
  ProjectGroups groups;
  projectGroups(c.s.store, zoned, c.project, 20270130, groups);
  EXPECT_EQ(groups.of(ProjectGroup::Events)[0].time, 4 * 60 + 30);
}

TEST(PimProjects, EventEdgeCases) {
  ProjectCase c;
  c.event("Skip hire", 20270125, 20270127, "FREQ=WEEKLY");  // Monday to Wednesday
  c.event("Far off", 20400101, 0, "FREQ=WEEKLY");           // more than ten years ahead
  c.event("B survey", 20270110);
  c.event("A survey", 20270110);
  // An ongoing occurrence of a series is upcoming; a series with no date
  // found is upcoming with no date, after the dated ones; Earlier ties by title.
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270126),
            (Titles{"Skip hire 20270125", "Far off 0", "A survey (earlier) 20270110", "B survey (earlier) 20270110"}));
  // Today unknown: every event upcoming with no date.
  for (const std::string& title : c.titles(ProjectGroup::Events, 0)) {
    EXPECT_EQ(title.substr(title.size() - 2), " 0") << title;
    EXPECT_EQ(title.find("earlier"), std::string::npos) << title;
  }
}

TEST(PimProjects, ContactsByLastName) {
  ProjectCase c;
  Item ann = store_test::withRoles("Ann Smith", kRoleContact);
  ann.firstName = "Ann";
  ann.lastName = "Smith";
  Item zoe = store_test::withRoles("Zoe Adams", kRoleContact);
  zoe.firstName = "Zoe";
  zoe.lastName = "Adams";
  c.add(ann);
  c.add(zoe);
  EXPECT_EQ(c.titles(ProjectGroup::Contacts, 20270129), (Titles{"Zoe Adams 0", "Ann Smith 0"}));
}

TEST(PimProjects, ASeriesWhoseLastDateIsExcluded) {
  ProjectCase c;
  Item classes = store_test::withRoles("Old classes", kRoleEvent);
  classes.allDay = true;
  classes.startDate = 20261102;
  classes.repeatRule = "FREQ=WEEKLY;UNTIL=20261120";
  classes.excludedDates.push_back(20261116);
  c.add(classes);
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270129), (Titles{"Old classes (earlier) 20261109"}));
}

// A trashed changed occurrence still replaces its date, but isn't shown.
TEST(PimProjects, ATrashedMovedOccurrenceIsNotShown) {
  ProjectCase c;
  const RecordId meeting = c.event("Site meeting", 20270104, 0, "FREQ=WEEKLY");
  Item moved;
  ASSERT_TRUE(c.s.store.occurrenceTemplate(meeting, 20270201, moved));
  moved.startDate = 20270203;
  moved.endDate = 20270203;
  ASSERT_TRUE(c.s.store.changeOccurrence(meeting, 20270201, moved));
  ASSERT_TRUE(c.s.store.trashItem(moved.id));
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270130), (Titles{"Site meeting 20270208"}));
}

// Same-date ties: upcoming by time, earliest first; Earlier latest first.
TEST(PimProjects, TimeTiesOnOneDate) {
  ProjectCase c;
  const auto timed = [&c](const char* title, uint32_t date, int minute) {
    Item e = store_test::withRoles(title, kRoleEvent);
    e.startDate = date;
    e.startTime = static_cast<uint16_t>(minute);
    e.endTime = static_cast<uint16_t>(minute + 30);
    c.add(e);
  };
  timed("A late", 20270205, 14 * 60);
  timed("B early", 20270205, 9 * 60);
  timed("C early", 20270110, 9 * 60);
  timed("D late", 20270110, 14 * 60);
  EXPECT_EQ(c.titles(ProjectGroup::Events, 20270129),
            (Titles{"B early 20270205", "A late 20270205", "D late (earlier) 20270110", "C early (earlier) 20270110"}));
}

// The Projects list (design D11, D18): every project, by target date, none
// last, then by name; no status filter.
TEST(PimProjects, ProjectListSort) {
  store_test::Device device;
  store_test::Device::Session s(device);
  auto make = [&s](const char* title, uint32_t target) {
    Item p = store_test::withRoles(title, kRoleProject);
    if (target != 0) p.projectTarget = target;
    EXPECT_TRUE(s.store.createItem(p));
    return p.id;
  };
  const RecordId kitchen = make("Kitchen", 0);
  const RecordId bathroom = make("Bathroom", 20270301);
  const RecordId oldFlat = make("Old flat", 20260101);
  const RecordId garden = make("Garden", 20270301);
  const RecordId attic = make("Attic", 0);
  const RecordId shed = make("Shed", 20270215);
  Item task = store_test::withRoles("Order tiles", kRoleTask);
  ASSERT_TRUE(s.store.createItem(task));
  Item gone = store_test::withRoles("Gone", kRoleProject);
  ASSERT_TRUE(s.store.createItem(gone));
  ASSERT_TRUE(s.store.trashItem(gone.id));

  EXPECT_EQ(projectList(s.store), (PVector<RecordId>{oldFlat, shed, bathroom, garden, attic, kitchen}));
}

TEST(PimProjects, ProjectListHidesPrivateUntilThePin) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item secret = store_test::withRoles("Surprise party", kRoleProject);
  secret.isPrivate = true;
  ASSERT_TRUE(s.store.createItem(secret));
  s.store.setPrivateShown(false);
  EXPECT_TRUE(projectList(s.store).empty());
  s.store.setPrivateShown(true);
  EXPECT_EQ(projectList(s.store), (PVector<RecordId>{secret.id}));
}

// Global search lists projects in their own group after Contacts; the
// Projects list's own Search finds projects only (D11).
TEST(PimProjects, SearchListsProjectsAfterContacts) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item project = store_test::withRoles("Garden shed", kRoleProject);
  Item contact = store_test::withRoles("Garden Centre", kRoleContact);
  Item note = store_test::withRoles("Garden plan", kRoleNote);
  for (Item* i : {&project, &contact, &note}) ASSERT_TRUE(s.store.createItem(*i));

  const PVector<SearchRow> rows = searchRows(s.store, PString("garden"), 0, 20);
  ASSERT_EQ(rows.size(), 6u);
  EXPECT_TRUE(rows[0].heading);
  EXPECT_EQ(rows[0].role, kRoleNote);
  EXPECT_TRUE(rows[2].heading);
  EXPECT_EQ(rows[2].role, kRoleContact);
  EXPECT_TRUE(rows[4].heading);
  EXPECT_EQ(rows[4].role, kRoleProject);
  EXPECT_EQ(rows[5].id, project.id);
  EXPECT_EQ(rows[5].role, kRoleProject);

  const PVector<SearchRow> only = searchRows(s.store, PString("garden"), kRoleProject, 20, true);
  ASSERT_EQ(only.size(), 2u);
  EXPECT_EQ(only[0].role, kRoleProject);
  EXPECT_EQ(only[1].id, project.id);
  // From another app, Projects stays after Contacts and nothing is left out.
  const PVector<SearchRow> fromContacts = searchRows(s.store, PString("garden"), kRoleContact, 20);
  ASSERT_EQ(fromContacts.size(), 6u);
  EXPECT_EQ(fromContacts[0].role, kRoleContact);
  EXPECT_EQ(fromContacts[4].role, kRoleProject);
}

// Names sort ignoring case: "apple" before "Zebra", as Contacts sorts.
TEST(PimProjects, ProjectNamesSortIgnoringCase) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item zebra = store_test::withRoles("Zebra", kRoleProject);
  Item apple = store_test::withRoles("apple", kRoleProject);
  Item mango = store_test::withRoles("Mango", kRoleProject);
  for (Item* i : {&zebra, &apple, &mango}) ASSERT_TRUE(s.store.createItem(*i));
  EXPECT_EQ(projectList(s.store), (PVector<RecordId>{apple.id, mango.id, zebra.id}));
}

// Search leaves out trashed projects, and private ones until the PIN.
TEST(PimProjects, SearchLeavesOutTrashedAndHiddenProjects) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item open = store_test::withRoles("Garden shed", kRoleProject);
  Item trashed = store_test::withRoles("Garden wall", kRoleProject);
  Item secret = store_test::withRoles("Garden party", kRoleProject);
  secret.isPrivate = true;
  for (Item* i : {&open, &trashed, &secret}) ASSERT_TRUE(s.store.createItem(*i));
  ASSERT_TRUE(s.store.trashItem(trashed.id));
  s.store.setPrivateShown(false);
  const auto ids = [&s]() {
    std::vector<RecordId> out;
    for (const SearchRow& row : searchRows(s.store, PString("garden"), kRoleProject, 20, true)) {
      if (!row.heading) out.push_back(row.id);
    }
    return out;
  };
  EXPECT_EQ(ids(), (std::vector<RecordId>{open.id}));
  s.store.setPrivateShown(true);
  EXPECT_EQ(ids().size(), 2u);
}

namespace {

// Page starts as "group:row", "-" for a page with no rows.
std::vector<std::string> pagesOf(const size_t (&counts)[kProjectGroupCount], const OverviewSizes& sizes) {
  PVector<OverviewPage> pages;
  pages.push_back(OverviewPage{1, 1});  // cleared first
  overviewPages(counts, sizes, pages);
  std::vector<std::string> out;
  for (const OverviewPage& p : pages) {
    out.push_back(p.group == kProjectGroupCount ? "-" : std::to_string(p.group) + ":" + std::to_string(p.row));
  }
  return out;
}

// Headings and rows 44 px; page 1 has 4 lines under the summary, later pages 6.
constexpr OverviewSizes kSizes{176, 264, 44, 44};

}  // namespace

// Design D11: an empty project is one page, the summary alone.
TEST(PimProjects, OverviewOfAnEmptyProject) {
  const size_t counts[kProjectGroupCount] = {0, 0, 0, 0};
  EXPECT_EQ(pagesOf(counts, kSizes), (Titles{"-"}));
}

TEST(PimProjects, OverviewOnOnePage) {
  const size_t counts[kProjectGroupCount] = {1, 0, 1, 0};  // empty groups get no heading
  EXPECT_EQ(pagesOf(counts, kSizes), (Titles{"0:0"}));
}

// A section that runs on starts the next page with its "(continued)" heading.
TEST(PimProjects, OverviewContinuesASection) {
  const size_t counts[kProjectGroupCount] = {9, 0, 0, 0};
  // Page 1: heading + rows 0-2; page 2: heading + rows 3-7; page 3: heading + row 8.
  EXPECT_EQ(pagesOf(counts, kSizes), (Titles{"0:0", "0:3", "0:8"}));
}

// A heading that would be last on a page moves on with its first row.
TEST(PimProjects, OverviewNeverEndsAPageWithAHeading) {
  const size_t counts[kProjectGroupCount] = {2, 3, 0, 0};
  // Page 1: tasks heading, 2 rows, then room for one line: the events heading
  // would be alone, so events start page 2.
  EXPECT_EQ(pagesOf(counts, kSizes), (Titles{"0:0", "1:0"}));
  const size_t fits[kProjectGroupCount] = {1, 3, 0, 0};
  // Page 1: tasks heading, 1 row, events heading, 1 row; page 2 continues events.
  EXPECT_EQ(pagesOf(fits, kSizes), (Titles{"0:0", "1:1"}));
}

// A summary with no room for a heading and a row under it is page 1 alone.
TEST(PimProjects, OverviewSummaryAloneOnPageOne) {
  const size_t counts[kProjectGroupCount] = {0, 0, 2, 1};
  const OverviewSizes sizes{60, 264, 44, 44};
  EXPECT_EQ(pagesOf(counts, sizes), (Titles{"-", "2:0"}));
}

// Pages too small for a heading and a row still take one row each.
TEST(PimProjects, OverviewTinyPagesStillMoveOn) {
  const size_t counts[kProjectGroupCount] = {3, 0, 0, 1};
  const OverviewSizes sizes{0, 50, 44, 44};
  EXPECT_EQ(pagesOf(counts, sizes), (Titles{"-", "0:0", "0:1", "0:2", "3:0"}));
}

// Design D11: Delete names every member kept, done tasks too.
TEST(PimProjects, MemberCountsForDelete) {
  ProjectCase c;
  c.task("Order tiles", 0);
  c.task("Pick grout", 0, 2, true);
  c.event("Site meeting", 20270104);
  Item both = store_test::withRoles("Plumber visit", kRoleTask | kRoleEvent);
  both.startDate = 20270105;
  both.allDay = true;
  c.add(both);
  const RecordId gone = c.add(store_test::withRoles("Old note", kRoleNote));
  ASSERT_TRUE(c.s.store.trashItem(gone));
  c.add(store_test::withRoles("Dan Hughes", kRoleContact));
  c.add(store_test::withRoles("Not a member", kRoleNote), false);
  Item secret = store_test::withRoles("Budget", kRoleNote);
  secret.isPrivate = true;
  c.add(secret);
  c.s.store.setPrivateShown(false);
  size_t counts[kProjectGroupCount] = {9, 9, 9, 9};
  projectMemberCounts(c.s.store, c.project, counts);
  EXPECT_EQ(counts[0], 3u);
  EXPECT_EQ(counts[1], 2u);
  EXPECT_EQ(counts[2], 0u);  // the private note is hidden, the trashed one gone
  EXPECT_EQ(counts[3], 1u);
  c.s.store.setPrivateShown(true);
  projectMemberCounts(c.s.store, c.project, counts);
  EXPECT_EQ(counts[2], 1u);
}

// The Tasks tab (task 4.3): memberTaskRows() over projectMembers() lists
// the Overview's open tasks, with the members' subtasks under them (D17).
TEST(PimProjects, TasksTabAgreesWithTheOverview) {
  ProjectCase c;
  const RecordId tiles = c.task("Order tiles", 20270201);
  c.task("Pick grout", 0, 1);
  c.task("Strip wallpaper", 20270120, 1, true);  // done
  Item weekly = store_test::withRoles("Water plants", kRoleTask);
  weekly.dueDate = 20270101;  // Fridays: missed 29 January, next 5 February
  weekly.repeatRule = "FREQ=WEEKLY";
  c.add(weekly);
  // A subtask that is not a member, and one that is.
  const RecordId sample = c.add(store_test::withRoles("Get a sample", kRoleTask), false);
  ASSERT_TRUE(c.s.store.addSubtask(tiles, sample, RecordId{}));
  const RecordId colour = c.task("Choose colour", 0);
  ASSERT_TRUE(c.s.store.addSubtask(tiles, colour, RecordId{}));
  c.add(store_test::withRoles("Not in the project", kRoleTask), false);
  const RecordId gone = c.task("Gone", 0);
  ASSERT_TRUE(c.s.store.trashItem(gone));
  Item secret = store_test::withRoles("Pay deposit", kRoleTask);
  secret.isPrivate = true;
  c.add(secret);
  c.s.store.setPrivateShown(false);

  const PVector<RecordId> members = projectMembers(c.s.store, c.project);
  EXPECT_TRUE(std::is_sorted(members.begin(), members.end()));
  const PVector<TaskRow> rows = memberTaskRows(c.s.store, members, TaskShow::Open, TaskSort::DueDate, 20270130);
  ProjectGroups groups;
  projectGroups(c.s.store, kTimes, c.project, 20270130, groups);
  for (const ProjectRow& open : groups.of(ProjectGroup::OpenTasks)) {
    bool listed = false;
    for (const TaskRow& row : rows) listed = listed || (row.id == open.id && row.due == open.date);
    EXPECT_TRUE(listed) << c.s.store.summary(open.id)->title.c_str();
  }
  // By due date, a repeating task's missed and next rows, subtasks under their parent.
  std::vector<std::string> shown;
  for (const TaskRow& row : rows) {
    shown.push_back(std::string(row.depth, '-') + c.s.store.summary(row.id)->title.c_str() + " " +
                    std::to_string(row.due) + (row.repeating ? " r" : ""));
  }
  EXPECT_EQ(shown, (Titles{"Water plants 20270129 r", "Water plants 20270205 r", "Order tiles 20270201",
                           "-Get a sample 0", "-Choose colour 0", "Pick grout 0"}));
  EXPECT_EQ(groups.count(ProjectGroup::OpenTasks), 4u);  // the members only
}

// Members that only the depth limit would hide (A > B > C > D) are still
// listed, at the top level, so the tab lists every Overview open task.
TEST(PimProjects, TasksTabListsMembersBelowTheDepthLimit) {
  ProjectCase c;
  const RecordId a = c.task("A", 0);
  const RecordId b = c.task("B", 0);
  const RecordId d3 = c.task("C", 0);
  const RecordId d4 = c.task("D", 0);
  ASSERT_TRUE(c.s.store.addSubtask(a, b, RecordId{}));
  ASSERT_TRUE(c.s.store.addSubtask(b, d3, RecordId{}));
  ASSERT_TRUE(c.s.store.addSubtask(d3, d4, RecordId{}));
  const PVector<RecordId> members = projectMembers(c.s.store, c.project);
  ProjectGroups groups;
  projectGroups(c.s.store, kTimes, members, kToday, groups);
  const PVector<TaskRow> rows = memberTaskRows(c.s.store, members, TaskShow::Open, TaskSort::DueDate, kToday);
  size_t listedMembers = 0;
  std::vector<std::string> shown;
  for (const TaskRow& row : rows) {
    if (std::binary_search(members.begin(), members.end(), row.id)) ++listedMembers;
    shown.push_back(std::string(row.depth, '-') + c.s.store.summary(row.id)->title.c_str());
  }
  EXPECT_EQ(listedMembers, groups.count(ProjectGroup::OpenTasks));
  EXPECT_EQ(shown, (Titles{"A", "-B", "--C", "D"}));
}

// Five levels deep, the nesting doesn't depend on the order the tasks were
// made in: D, below the depth limit, starts a top-level group with E under it.
TEST(PimProjects, TasksTabNestsDeepMembersWhateverTheOrder) {
  for (const bool reversed : {false, true}) {
    ProjectCase c;
    const char* names[] = {"A", "B", "C", "D", "E"};
    RecordId ids[5];
    for (int i = 0; i < 5; ++i) {
      const int at = reversed ? 4 - i : i;
      ids[at] = c.task(names[at], 0);
    }
    for (int i = 0; i + 1 < 5; ++i) ASSERT_TRUE(c.s.store.addSubtask(ids[i], ids[i + 1], RecordId{}));
    const PVector<TaskRow> rows =
        memberTaskRows(c.s.store, projectMembers(c.s.store, c.project), TaskShow::Open, TaskSort::DueDate, kToday);
    std::vector<std::string> shown;
    for (const TaskRow& row : rows) {
      shown.push_back(std::string(row.depth, '-') + c.s.store.summary(row.id)->title.c_str());
    }
    EXPECT_EQ(shown, (Titles{"A", "-B", "--C", "D", "-E"})) << (reversed ? "made E first" : "made A first");
  }
}

// D17: when a member is done, its open subtasks (members or not) move to
// the top level; their own subtasks stay under them.
TEST(PimProjects, TasksTabListsADoneMembersSubtasks) {
  ProjectCase c;
  const RecordId fence = c.task("Fence", 0, 2, true);
  const RecordId posts = c.task("Posts", 0);
  ASSERT_TRUE(c.s.store.addSubtask(fence, posts, RecordId{}));
  const RecordId paint = c.add(store_test::withRoles("Paint", kRoleTask), false);
  ASSERT_TRUE(c.s.store.addSubtask(fence, paint, RecordId{}));
  const RecordId brush = c.add(store_test::withRoles("Brush", kRoleTask), false);
  ASSERT_TRUE(c.s.store.addSubtask(posts, brush, RecordId{}));
  const PVector<TaskRow> rows =
      memberTaskRows(c.s.store, projectMembers(c.s.store, c.project), TaskShow::Open, TaskSort::DueDate, kToday);
  std::vector<std::string> shown;
  for (const TaskRow& row : rows) {
    shown.push_back(std::string(row.depth, '-') + c.s.store.summary(row.id)->title.c_str());
  }
  // Paint's parent is a member: it moves to the top level as Posts does.
  EXPECT_EQ(shown, (Titles{"Paint", "Posts", "-Brush"}));
}

// The repeat flag is the rule's (kRepeats), as the Tasks list's rows have it.
TEST(PimProjects, RowsRepeatAsTheTasksList) {
  ProjectCase c;
  Item weekly = store_test::withRoles("Water plants", kRoleTask);
  weekly.dueDate = 20270101;
  weekly.repeatRule = "FREQ=WEEKLY";
  c.add(weekly);
  c.event("Site meeting", 20270104, 0, "FREQ=WEEKLY");
  c.event("Delivery", 20270104);
  ProjectGroups groups;
  projectGroups(c.s.store, kTimes, c.project, kToday, groups);
  const PVector<TaskRow> rows =
      memberTaskRows(c.s.store, projectMembers(c.s.store, c.project), TaskShow::Open, TaskSort::DueDate, kToday);
  ASSERT_FALSE(rows.empty());
  EXPECT_EQ(groups.of(ProjectGroup::OpenTasks)[0].repeating, rows[0].repeating);
  for (const ProjectRow& row : groups.of(ProjectGroup::Events)) {
    EXPECT_EQ(row.repeating, c.s.store.summary(row.id)->is(ItemSummary::kRepeats));
  }
}

// The list rows' link mark: attached links only, not tags or subtasks.
TEST(PimProjects, HasAttachedLinks) {
  ProjectCase c;
  const RecordId note = c.add(store_test::withRoles("Tile ideas", kRoleNote));
  const RecordId task = c.task("Order tiles", 0);
  const RecordId sub = c.task("Get a sample", 0);
  ASSERT_TRUE(c.s.store.addSubtask(task, sub, RecordId{}));
  EXPECT_FALSE(hasAttachedLinks(c.s.store, task));  // a subtask and a project
  ASSERT_TRUE(c.s.store.attach(note, task));
  EXPECT_TRUE(hasAttachedLinks(c.s.store, task));
  EXPECT_TRUE(hasAttachedLinks(c.s.store, note));
  EXPECT_FALSE(hasAttachedLinks(c.s.store, sub));
}

// Design D7: a note's view names its attachments by their titles (the hub
// can rename them), the file name field when the title is empty, with the
// size field when it is 8 bytes and not negative; in the store's link order.
TEST(PimProjects, NoteAttachments) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note = store_test::withRoles("Tile sizes", kRoleNote);
  Item other = store_test::withRoles("Other", kRoleNote);
  Item quote = store_test::withRoles("Quote - tiler", kRoleFile);
  quote.unknown.push_back(RawField{kFileNameTag, {'Q', '.', 'p', 'd', 'f'}});
  quote.unknown.push_back(RawField{kFileSizeTag, {0x00, 0x50, 0x12, 0x00, 0, 0, 0, 0}});  // 1,200,128
  Item untitled = store_test::withRoles("", kRoleFile);
  untitled.unknown.push_back(RawField{kFileNameTag, {'P', '.', 'p', 'n', 'g'}});
  untitled.unknown.push_back(RawField{kFileSizeTag, {0x00, 0x04, 0, 0}});  // 4 bytes: not a size
  Item negative = store_test::withRoles("Negative", kRoleFile);
  negative.unknown.push_back(RawField{kFileSizeTag, {1, 0, 0, 0, 0, 0, 0, 0x80}});
  Item plan = store_test::withRoles("Plan", kRoleFile);  // no file fields
  Item elsewhere = store_test::withRoles("Elsewhere", kRoleFile);
  for (Item* i : {&note, &other, &quote, &untitled, &negative, &plan, &elsewhere}) {
    ASSERT_TRUE(s.store.createItem(*i));
  }
  for (Item* i : {&plan, &quote, &untitled, &negative}) ASSERT_TRUE(s.store.attachFile(i->id, note.id));
  ASSERT_TRUE(s.store.attachFile(elsewhere.id, other.id));

  struct Seen {
    RecordId id;
    std::string name;
    uint64_t size;
  };
  std::vector<Seen> files;
  const auto visit = [](void* context, const RecordId& id, const PString& name, const uint64_t size) {
    static_cast<std::vector<Seen>*>(context)->push_back(Seen{id, std::string(name.c_str()), size});
  };
  forEachAttachment(s.store, note.id, visit, &files);
  ASSERT_EQ(files.size(), 4u);
  EXPECT_EQ(files[0].id, plan.id);  // the store's link order
  EXPECT_EQ(files[0].name, "Plan");
  EXPECT_EQ(files[0].size, 0u);
  EXPECT_EQ(files[1].id, quote.id);
  EXPECT_EQ(files[1].name, "Quote - tiler");  // the title, not the file name
  EXPECT_EQ(files[1].size, 1200128u);
  EXPECT_EQ(files[2].name, "P.png");  // no title: the file name
  EXPECT_EQ(files[2].size, 0u);
  EXPECT_EQ(files[3].name, "Negative");
  EXPECT_EQ(files[3].size, 0u);

  // A hub rename reaches the view.
  Item renamed;
  ASSERT_TRUE(s.store.getItem(quote.id, renamed));
  renamed.title = "Tiler's quote";
  ASSERT_TRUE(s.store.saveItem(renamed));
  files.clear();
  forEachAttachment(s.store, note.id, visit, &files);
  ASSERT_EQ(files.size(), 4u);
  EXPECT_EQ(files[1].name, "Tiler's quote");
  files.clear();
  forEachAttachment(s.store, quote.id, visit, &files);
  EXPECT_TRUE(files.empty());
}

TEST(PimProjects, FormatFileSize) {
  char text[24];
  const auto shown = [&text](const uint64_t bytes) {
    formatFileSize(bytes, text, sizeof(text));
    return std::string(text);
  };
  EXPECT_EQ(shown(0), "0 B");
  EXPECT_EQ(shown(1023), "1023 B");
  EXPECT_EQ(shown(1024), "1 KB");
  EXPECT_EQ(shown(300 * 1024), "300 KB");
  EXPECT_EQ(shown(1024 * 1024 - 1), "1.0 MB");  // never "1024 KB"
  EXPECT_EQ(shown(1200128), "1.1 MB");
  EXPECT_EQ(shown(1258291), "1.2 MB");
  EXPECT_EQ(shown(1024ULL * 1024 * 1024 - 1), "1.0 GB");
  EXPECT_EQ(shown(5ULL * 1024 * 1024 * 1024 / 2), "2.5 GB");
}

TEST(PimProjects, ContactRowsShowACompanyUnlikeTheName) {
  EXPECT_TRUE(showsCompany(PString("Hughes, Dan"), PString("Hughes Tiling")));
  EXPECT_FALSE(showsCompany(PString("Hughes Tiling"), PString("Hughes Tiling")));
  EXPECT_FALSE(showsCompany(PString("Hughes, Dan"), PString()));
}

// Details > Projects and the Projects row (design D11, D18): the item's
// projects first, then every other project, each in the Projects list's order.
TEST(PimProjects, ProjectChoicesForAnItem) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note = store_test::withRoles("Tile sizes", kRoleNote);
  ASSERT_TRUE(s.store.createItem(note));
  const auto project = [&](const char* title, uint32_t target, bool member) {
    Item p = store_test::withRoles(title, kRoleProject);
    p.projectTarget = target;
    EXPECT_TRUE(s.store.createItem(p));
    if (member) {
      EXPECT_TRUE(s.store.addToProject(note.id, p.id));
    }
    return p.id;
  };
  const auto shown = [&] {
    std::vector<std::string> out;
    for (const ProjectChoice& c : projectChoices(s.store, note.id)) {
      out.push_back(std::string(c.member ? "[x] " : "[ ] ") + s.store.summary(c.id)->title.c_str());
    }
    return out;
  };
  const RecordId kitchen = project("Kitchen", 20270301, false);
  const RecordId bathroom = project("Bathroom", 20270201, true);
  project("Attic", 20270105, false);  // sooner, but after the item's own
  project("Garden", 20270101, false);
  project("Shed", 20270115, true);
  const RecordId old = project("Old", 20270110, true);
  ASSERT_TRUE(s.store.trashItem(old));
  EXPECT_EQ(shown(), (Titles{"[x] Shed", "[x] Bathroom", "[ ] Garden", "[ ] Attic", "[ ] Kitchen"}));
  EXPECT_TRUE(inProject(s.store, note.id, bathroom));
  EXPECT_FALSE(inProject(s.store, note.id, kitchen));
  // Unticking removes only the membership; ticking adds it.
  ASSERT_TRUE(s.store.removeFromProject(note.id, bathroom));
  ASSERT_TRUE(s.store.addToProject(note.id, kitchen));
  EXPECT_NE(s.store.summary(note.id), nullptr);
  EXPECT_EQ(shown(), (Titles{"[x] Shed", "[x] Kitchen", "[ ] Garden", "[ ] Attic", "[ ] Bathroom"}));
}

// Headings and rows each take a tap area: a page holds no more than the budget.
TEST(PimProjects, OverviewKeepsToTheTapBudget) {
  const size_t counts[kProjectGroupCount] = {6, 0, 0, 0};
  OverviewSizes sizes{1000, 1000, 44, 44};
  sizes.maxTaps = 4;
  sizes.firstTaps = 1;
  // Page 1: 3 taps, heading + 2 rows; then heading + 3 rows a page.
  EXPECT_EQ(pagesOf(counts, sizes), (Titles{"0:0", "0:2", "0:5"}));
  sizes.firstTaps = 3;  // one tap left: page 1 can't take a heading and a row
  EXPECT_EQ(pagesOf(counts, sizes), (Titles{"-", "0:0", "0:3"}));
}

// The Project view's taps (D18): headings take none, a task row two (the row
// and its tick box), other rows one.
TEST(PimProjects, OverviewTapsByRowKind) {
  const size_t counts[kProjectGroupCount] = {3, 0, 4, 0};
  OverviewSizes sizes{1000, 1000, 44, 44};
  sizes.maxTaps = 5;
  sizes.firstTaps = 1;
  sizes.headingTaps = 0;
  sizes.rowTaps[0] = 2;
  // Page 1: 4 taps, two task rows; page 2: the last task row (2) and three
  // notes; page 3: the last note.
  EXPECT_EQ(pagesOf(counts, sizes), (Titles{"0:0", "0:2", "2:3"}));
  sizes.firstTaps = 4;  // one tap: no task row fits on page 1
  EXPECT_EQ(pagesOf(counts, sizes), (Titles{"-", "0:0", "0:2", "2:3"}));
  // Notes alone: one tap a row and none for the heading.
  const size_t notes[kProjectGroupCount] = {0, 0, 6, 0};
  sizes.firstTaps = 0;
  EXPECT_EQ(pagesOf(notes, sizes), (Titles{"2:0", "2:5"}));
}

// Link, Existing (design D11, D18): members already in the project are left out.
TEST(PimProjects, LinkSearchLeavesOutMembers) {
  ProjectCase c;
  const RecordId member = c.task("Order tiles", 0);
  const RecordId other = c.add(store_test::withRoles("Buy grout", kRoleTask), false);
  const PVector<RecordId> items = linkableItems(c.s.store, c.project, kRoleTask, 20);
  EXPECT_FALSE(store_test::contains(items, member));
  EXPECT_TRUE(store_test::contains(items, other));
  const PVector<RecordId> matches = linkableMatches(c.s.store, c.project, PString("grout"), kRoleTask, 20);
  EXPECT_TRUE(store_test::contains(matches, other));
  EXPECT_FALSE(store_test::contains(linkableMatches(c.s.store, c.project, PString("tiles"), kRoleTask, 20), member));
  // No projects or files join a project; another item still links to a member.
  Item other_project = store_test::withRoles("Kitchen", kRoleProject | kRoleNote);
  ASSERT_TRUE(c.s.store.createItem(other_project));
  EXPECT_FALSE(store_test::contains(linkableItems(c.s.store, c.project, kRoleNote, 20), other_project.id));
  EXPECT_TRUE(store_test::contains(linkableItems(c.s.store, other, kRoleTask, 20), member));
}

namespace {

std::vector<std::string> taskTitles(const PimStore& store, const PVector<TaskRow>& rows) {
  std::vector<std::string> out;
  for (const TaskRow& row : rows) out.push_back(std::string(row.depth, '-') + store.summary(row.id)->title.c_str());
  return out;
}

RecordId categoryTag(PimStore& store, const char* name) {
  for (const RecordId& tag : categories(store)) {
    if (store.tag(tag)->name == name) return tag;
  }
  return RecordId{};
}

}  // namespace

// Spec "Tasks filtered by project" (D17): the project's tasks and their
// subtasks, combined with the title bar's category.
TEST(PimProjects, TasksListByProjectAndCategory) {
  ProjectCase c;  // "Bathroom renovation" stands for Kitchen
  PimStore& store = c.s.store;
  const RecordId order = c.task("Order tiles", 0);
  const RecordId paint = c.task("Paint door", 0);
  const RecordId invoice = c.add(store_test::withRoles("Send invoice", kRoleTask), false);
  const RecordId measure = c.add(store_test::withRoles("Measure floor", kRoleTask), false);
  ASSERT_TRUE(store.addSubtask(order, measure, RecordId{}));
  ASSERT_TRUE(setCategory(store, order, PString("Work")));
  ASSERT_TRUE(setCategory(store, paint, PString("Home")));
  ASSERT_TRUE(setCategory(store, invoice, PString("Work")));
  const CategoryFilter work{CategoryFilter::Kind::Category, categoryTag(store, "Work")};
  const PVector<RecordId> members = projectMembers(store, c.project);
  EXPECT_EQ(taskTitles(store, memberTaskRows(store, members, TaskShow::Open, TaskSort::DueDate, kToday, work)),
            (Titles{"Order tiles", "-Measure floor"}));
  EXPECT_EQ(taskTitles(store, memberTaskRows(store, members, TaskShow::Open, TaskSort::DueDate, kToday)),
            (Titles{"Order tiles", "-Measure floor", "Paint door"}));
}

// Review note (4.3): in member mode the category is matched on the topmost
// parent, so a member under a parent that is not one takes the parent's.
TEST(PimProjects, MemberModeMatchesTheCategoryOnTheTopParent) {
  ProjectCase c;
  PimStore& store = c.s.store;
  const RecordId fence = c.add(store_test::withRoles("Fence", kRoleTask), false);
  const RecordId posts = c.task("Posts", 0);  // a member, under a parent that is not
  ASSERT_TRUE(store.addSubtask(fence, posts, RecordId{}));
  ASSERT_TRUE(setCategory(store, fence, PString("House")));
  ASSERT_TRUE(setCategory(store, posts, PString("Garden")));
  const PVector<RecordId> members = projectMembers(store, c.project);
  const auto shown = [&](const char* category) {
    const CategoryFilter filter{CategoryFilter::Kind::Category, categoryTag(store, category)};
    return taskTitles(store, memberTaskRows(store, members, TaskShow::Open, TaskSort::DueDate, kToday, filter));
  };
  EXPECT_EQ(shown("House"), Titles{"Posts"});
  EXPECT_TRUE(shown("Garden").empty());
}

// No project (D17, inProjectTasks()): a task is in a project when it or a
// task above it is a member, so M > S > G leaves out all three; a member is
// left out under any parent; a trashed project's members, and a hidden
// private project's, count as in no project; the category still applies.
TEST(PimProjects, TasksListNoProject) {
  ProjectCase c;
  PimStore& store = c.s.store;
  const RecordId order = c.task("Order tiles", 0);
  const RecordId measure = c.add(store_test::withRoles("Measure floor", kRoleTask), false);
  ASSERT_TRUE(store.addSubtask(order, measure, RecordId{}));
  const RecordId tape = c.add(store_test::withRoles("Buy tape", kRoleTask), false);
  ASSERT_TRUE(store.addSubtask(measure, tape, RecordId{}));
  const RecordId invoice = c.add(store_test::withRoles("Send invoice", kRoleTask), false);
  const RecordId fix = c.add(store_test::withRoles("Fix tap", kRoleTask), false);
  const RecordId washer = c.task("Buy washer", 0);
  ASSERT_TRUE(store.addSubtask(fix, washer, RecordId{}));
  Item old = store_test::withRoles("Old flat", kRoleProject);
  ASSERT_TRUE(store.createItem(old));
  Item hall = store_test::withRoles("Paint hall", kRoleTask);
  ASSERT_TRUE(store.createItem(hall));
  ASSERT_TRUE(store.addToProject(hall.id, old.id));
  ASSERT_TRUE(store.trashItem(old.id));
  Item secret = store_test::withRoles("Surprise party", kRoleProject);
  secret.isPrivate = true;
  ASSERT_TRUE(store.createItem(secret));
  const RecordId cake = c.add(store_test::withRoles("Order cake", kRoleTask), false);
  ASSERT_TRUE(store.addToProject(cake, secret.id));

  store.setPrivateShown(false);
  const PVector<RecordId> any = anyProjectMembers(store);
  EXPECT_TRUE(std::is_sorted(any.begin(), any.end()));
  EXPECT_TRUE(inProjectTasks(store, any, tape));
  EXPECT_FALSE(inProjectTasks(store, any, fix));
  EXPECT_EQ(taskTitles(store, nonMemberTaskRows(store, any, TaskShow::Open, TaskSort::DueDate, kToday)),
            (Titles{"Fix tap", "Order cake", "Paint hall", "Send invoice"}));
  // Fix tap's progress counts only the subtasks No project keeps.
  for (const TaskRow& row : nonMemberTaskRows(store, any, TaskShow::Open, TaskSort::DueDate, kToday)) {
    if (row.id == fix) EXPECT_EQ(row.progress.subtasks, 0);
  }
  ASSERT_TRUE(setCategory(store, invoice, PString("Work")));
  ASSERT_TRUE(setCategory(store, fix, PString("Home")));
  const CategoryFilter work{CategoryFilter::Kind::Category, categoryTag(store, "Work")};
  EXPECT_EQ(taskTitles(store, nonMemberTaskRows(store, any, TaskShow::Open, TaskSort::DueDate, kToday, work)),
            Titles{"Send invoice"});
  store.setPrivateShown(true);
  EXPECT_EQ(
      taskTitles(store, nonMemberTaskRows(store, anyProjectMembers(store), TaskShow::Open, TaskSort::DueDate, kToday)),
      (Titles{"Fix tap", "Paint hall", "Send invoice"}));
}

// No project counts listed members only, as projectMembers() and the hub
// do (PimStore::membersOf() skips trashed and hidden members, and parentOf()
// hidden parents): the subtasks of a hidden private member, and of a
// trashed member, are in no project.
TEST(PimProjects, NoProjectListsSubtasksOfUnlistedMembers) {
  ProjectCase c;
  PimStore& store = c.s.store;
  Item diary = store_test::withRoles("Plan surprise", kRoleTask);
  diary.isPrivate = true;
  const RecordId secret = c.add(diary);
  const RecordId card = c.add(store_test::withRoles("Buy card", kRoleTask), false);
  ASSERT_TRUE(store.addSubtask(secret, card, RecordId{}));
  const RecordId old = c.task("Old plan", 0);
  const RecordId skip = c.add(store_test::withRoles("Hire skip", kRoleTask), false);
  ASSERT_TRUE(store.addSubtask(old, skip, RecordId{}));
  ASSERT_TRUE(store.trashItem(old));
  const RecordId order = c.task("Order tiles", 0);

  store.setPrivateShown(false);
  const PVector<RecordId> any = anyProjectMembers(store);
  EXPECT_EQ(any, PVector<RecordId>{order});
  EXPECT_EQ(taskTitles(store, nonMemberTaskRows(store, any, TaskShow::Open, TaskSort::DueDate, kToday)),
            (Titles{"Buy card", "Hire skip"}));
  store.setPrivateShown(true);  // shown again: Buy card is under its member
  EXPECT_EQ(
      taskTitles(store, nonMemberTaskRows(store, anyProjectMembers(store), TaskShow::Open, TaskSort::DueDate, kToday)),
      Titles{"Hire skip"});
}
