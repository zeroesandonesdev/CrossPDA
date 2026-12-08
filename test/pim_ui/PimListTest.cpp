#include <PimList.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

RecordId idOf(uint8_t b) {
  RecordId id{};
  id[0] = b;
  return id;
}

}  // namespace

// Spec pim-appearance "Density is a user setting": 48, 64 and 80 px rows.
TEST(PimList, RowsByDensity) {
  EXPECT_EQ(listRowsPerPage(Density::Small, 584), 12);
  EXPECT_EQ(listRowsPerPage(Density::Medium, 584), 9);
  EXPECT_EQ(listRowsPerPage(Density::Large, 584), 7);
  EXPECT_EQ(listRowsPerPage(Density::Large, 10), 1);
}

TEST(PimList, Paging) {
  EXPECT_EQ(turnListPage(0, 1, 20, 9), 9u);
  EXPECT_EQ(turnListPage(9, 1, 20, 9), 18u);
  EXPECT_EQ(turnListPage(18, 1, 20, 9), 18u);  // no page after the last
  EXPECT_EQ(turnListPage(18, -1, 20, 9), 9u);
  EXPECT_EQ(turnListPage(0, -1, 20, 9), 0u);
  EXPECT_EQ(turnListPage(4, -1, 20, 9), 0u);  // after a density change
  EXPECT_EQ(listPageTop(13, 9), 9u);
}

TEST(PimList, MoveTargetsStayInTheNotebook) {
  // a1 b1 a2 a3 (a and b are notebooks)
  const RecordId a = idOf(100), b = idOf(101);
  const PVector<OrderedNote> notes = {{idOf(1), a}, {idOf(2), b}, {idOf(3), a}, {idOf(4), a}};
  RecordId before{};
  ASSERT_TRUE(noteMoveTarget(notes, 2, NoteMove::Up, before));
  EXPECT_EQ(before, idOf(1));
  ASSERT_TRUE(noteMoveTarget(notes, 0, NoteMove::Down, before));
  EXPECT_EQ(before, idOf(4));  // after a2: before a3
  ASSERT_TRUE(noteMoveTarget(notes, 2, NoteMove::Down, before));
  EXPECT_EQ(before, RecordId{});  // to the end
  ASSERT_TRUE(noteMoveTarget(notes, 3, NoteMove::ToTop, before));
  EXPECT_EQ(before, idOf(1));
  EXPECT_FALSE(noteMoveTarget(notes, 0, NoteMove::Up, before));
  EXPECT_FALSE(noteMoveTarget(notes, 0, NoteMove::ToTop, before));
  EXPECT_FALSE(noteMoveTarget(notes, 3, NoteMove::Down, before));
  EXPECT_FALSE(noteMoveTarget(notes, 1, NoteMove::Down, before));  // alone in b
  EXPECT_FALSE(noteMoveTarget(notes, 9, NoteMove::Up, before));
}

// Spec pim-item-screens "Reordering": a note moved to the top stays first.
TEST(PimList, ReorderingPersists) {
  store_test::Device device;
  RecordId notebook;
  RecordId last;
  {
    store_test::Device::Session s(device);
    notebook = s.store.defaultNotebook();
    for (const char* title : {"One", "Two", "Three"}) {
      Item note = store_test::withRoles(title, kRoleNote);
      note.notebook = notebook;
      ASSERT_TRUE(s.store.createItem(note));
      last = note.id;
    }
    PVector<OrderedNote> notes;
    for (const RecordId& id : s.store.notesInNotebook(notebook)) notes.push_back({id, notebook});
    RecordId before{};
    ASSERT_TRUE(noteMoveTarget(notes, 2, NoteMove::ToTop, before));
    ASSERT_TRUE(s.store.moveNoteBefore(notes[2].id, before));
  }
  store_test::Device::Session s(device);
  const PVector<RecordId> order = s.store.notesInNotebook(notebook);
  ASSERT_EQ(order.size(), 3u);
  EXPECT_EQ(order[0], last);
}

TEST(PimList, NotesUnderFollowTheTree) {
  store_test::Device device;
  store_test::Device::Session s(device);
  RecordId life, football;
  ASSERT_TRUE(s.store.createNotebook("02 LIFE", RecordId{}, life));
  ASSERT_TRUE(s.store.createNotebook("Football", life, football));
  auto add = [&](const char* title, const RecordId& notebook) {
    Item note = store_test::withRoles(title, kRoleNote);
    note.notebook = notebook;
    EXPECT_TRUE(s.store.createItem(note));
    return note.id;
  };
  const RecordId drills = add("Drills", football);
  const RecordId plan = add("Plan", life);
  const RecordId inbox = add("Inbox note", s.store.defaultNotebook());
  Item task = store_test::withRoles("A task", kRoleTask);
  ASSERT_TRUE(s.store.createItem(task));
  const RecordId trashed = add("Gone", life);
  ASSERT_TRUE(s.store.trashItem(trashed));

  const PVector<OrderedNote> all = notesUnder(s.store, RecordId{});
  ASSERT_EQ(all.size(), 3u);    // no task, nothing trashed
  EXPECT_EQ(all[0].id, inbox);  // Inbox was created first, so it comes first
  EXPECT_EQ(all[1].id, plan);
  EXPECT_EQ(all[2].id, drills);
  EXPECT_EQ(all[2].notebook, football);

  const PVector<OrderedNote> underLife = notesUnder(s.store, life);
  ASSERT_EQ(underLife.size(), 2u);
  EXPECT_EQ(underLife[0].id, plan);
  EXPECT_EQ(notesUnder(s.store, football).size(), 1u);
}
