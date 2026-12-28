// Projects and file items in the app queries (pim-projects tasks 3.3 and
// 3.4): a project is never listed as a task, the target marker query takes
// no notebook, and file items are left out of search and the link search.
// The Agenda-level marker test is task 4.5's.
#include <PimAgenda.h>
#include <PimCalendar.h>
#include <PimEventTime.h>
#include <PimLinks.h>
#include <PimList.h>
#include <PimSearchResults.h>
#include <PimTimeZone.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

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

  // The Calendar's Tasks mode.
  CalendarDataSource source;
  source.build(s.store, DateRange{kToday, kToday}, kToday, CalendarMode::Tasks, kTimes);
  size_t count = 0;
  const CalendarEntry* entries = source.entries(kToday, count);
  ASSERT_EQ(count, 1u);
  EXPECT_EQ(entries[0].item, task.id);

  // The Agenda's day: due and undated tasks, done tasks, notes and contacts.
  AgendaDay day;
  day.date = kToday;
  day.today = kToday;
  day.nowMinute = 10 * 60;
  PVector<AgendaEntry> out;
  buildAgendaDay(s.store, kTimes, AgendaFilter{}, day, out);
  EXPECT_TRUE(listsItem(out, task.id));
  EXPECT_FALSE(listsItem(out, project.id));
  EXPECT_FALSE(listsItem(out, undated.id));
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
