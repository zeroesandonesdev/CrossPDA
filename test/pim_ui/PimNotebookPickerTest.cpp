#include <PimNotebookPicker.h>
#include <PimSettings.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

RecordId make(PimStore& store, const char* name, const RecordId& parent = RecordId{}) {
  RecordId id{};
  EXPECT_TRUE(store.createNotebook(name, parent, id));
  return id;
}

RecordId idOf(uint8_t b) {
  RecordId id{};
  id[0] = b;
  return id;
}

}  // namespace

TEST(PimNotebookPicker, RecentKeepsThreeNewestFirst) {
  PVector<RecordId> recent;
  for (uint8_t b = 1; b <= 4; ++b) notePickedNotebook(recent, idOf(b));
  notePickedNotebook(recent, idOf(3));     // again: moves to the front
  notePickedNotebook(recent, RecordId{});  // All isn't recorded
  ASSERT_EQ(recent.size(), 3u);
  EXPECT_EQ(recent[0], idOf(3));
  EXPECT_EQ(recent[1], idOf(4));
  EXPECT_EQ(recent[2], idOf(2));
}

TEST(PimNotebookPicker, PinToggleAndLimit) {
  PVector<RecordId> pinned;
  for (uint8_t b = 1; b <= kMaxPinnedNotebooks; ++b) EXPECT_TRUE(togglePinnedNotebook(pinned, idOf(b)));
  EXPECT_FALSE(togglePinnedNotebook(pinned, idOf(99)));  // full
  EXPECT_TRUE(togglePinnedNotebook(pinned, idOf(2)));    // unpin
  ASSERT_EQ(pinned.size(), kMaxPinnedNotebooks - 1);
  EXPECT_EQ(pinned[1], idOf(3));
  EXPECT_FALSE(togglePinnedNotebook(pinned, RecordId{}));
}

// Spec "Recent shortcut": a recently picked notebook is listed under Recent.
TEST(PimNotebookPicker, RootRows) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId life = make(s.store, "02 LIFE");
  const RecordId football = make(s.store, "Football Coaching", life);
  const RecordId gone = make(s.store, "Gone");
  ASSERT_TRUE(s.store.deleteNotebook(gone));
  const PVector<RecordId> recent = {football, gone};
  const PVector<RecordId> pinned = {life};
  const PVector<PickerRow> rows = notebookPickerRows(s.store, RecordId{}, recent, pinned);
  ASSERT_GE(rows.size(), 7u);
  EXPECT_EQ(rows[0].kind, PickerRowKind::All);
  EXPECT_EQ(rows[1].kind, PickerRowKind::Heading);
  EXPECT_EQ(rows[1].heading, PickerHeading::Recent);
  EXPECT_EQ(rows[2].kind, PickerRowKind::Shortcut);
  EXPECT_EQ(rows[2].name, "Football Coaching");  // the deleted one is skipped
  EXPECT_EQ(rows[3].heading, PickerHeading::Pinned);
  EXPECT_EQ(rows[4].id, life);
  EXPECT_EQ(rows[5].heading, PickerHeading::Notebooks);
  // Inbox (the default) and 02 LIFE, in tree order; 02 LIFE opens a level.
  bool sawLife = false;
  for (size_t i = 6; i < rows.size(); ++i) {
    EXPECT_EQ(rows[i].kind, PickerRowKind::Notebook);
    if (rows[i].id == life) {
      sawLife = true;
      EXPECT_TRUE(rows[i].hasChildren);
    }
  }
  EXPECT_TRUE(sawLife);
}

// Spec "Deep notebook": one level at a time, with Up and "All in" the level.
TEST(PimNotebookPicker, DeepLevels) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId life = make(s.store, "02 LIFE");
  const RecordId tech = make(s.store, "Technology", life);
  const RecordId servers = make(s.store, "Servers & VPS", tech);
  const RecordId vps = make(s.store, "VPS", servers);
  const PVector<PickerRow> rows = notebookPickerRows(s.store, servers, {}, {});
  ASSERT_EQ(rows.size(), 3u);
  EXPECT_EQ(rows[0].kind, PickerRowKind::Up);
  EXPECT_EQ(rows[0].id, tech);
  EXPECT_EQ(rows[0].name, "Technology");
  EXPECT_EQ(rows[1].kind, PickerRowKind::AllIn);
  EXPECT_EQ(rows[1].id, servers);
  EXPECT_EQ(rows[2].id, vps);
  EXPECT_FALSE(rows[2].hasChildren);
  // Up from a top-level notebook goes to the root.
  EXPECT_EQ(notebookPickerRows(s.store, life, {}, {})[0].id, RecordId{});
}

// Spec requirement "New items go to the current notebook", scenario "Creating inside a filter".
TEST(PimNotebookPicker, NewItemNotebook) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId football = make(s.store, "Football Coaching");
  EXPECT_EQ(newItemNotebook(football, s.store), football);
  EXPECT_EQ(newItemNotebook(RecordId{}, s.store), s.store.defaultNotebook());
  EXPECT_EQ(newItemNotebook(idOf(7), s.store), s.store.defaultNotebook());  // deleted or unknown
}

TEST(PimNotebookPicker, ListsSurviveRestart) {
  store_test::Device device;
  RecordId a;
  {
    store_test::Device::Session s(device);
    a = make(s.store, "A");
    PimSettings settings = loadSettings(s.store);
    notePickedNotebook(settings.navigation.recentNotebooks, a);
    togglePinnedNotebook(settings.home.pinnedNotebooks, a);
    ASSERT_TRUE(saveNavigation(s.store, settings.navigation));
    ASSERT_TRUE(saveHome(s.store, settings.home));
  }
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  ASSERT_EQ(loaded.navigation.recentNotebooks.size(), 1u);
  EXPECT_EQ(loaded.navigation.recentNotebooks[0], a);
  ASSERT_EQ(loaded.home.pinnedNotebooks.size(), 1u);
  EXPECT_EQ(loaded.home.pinnedNotebooks[0], a);
}

// A damaged or older record can't grow the lists past their caps.
TEST(PimNotebookPicker, DecodeDropsDuplicatesAndExtras) {
  store_test::Device device;
  store_test::Device::Session s(device);
  PimSettings settings = loadSettings(s.store);
  for (uint8_t b = 1; b <= kMaxPinnedNotebooks + 2; ++b) settings.home.pinnedNotebooks.push_back(idOf(b));
  settings.home.pinnedNotebooks.push_back(idOf(1));
  settings.navigation.recentNotebooks = {idOf(1), idOf(1), idOf(2), idOf(3), idOf(4)};
  ASSERT_TRUE(saveHome(s.store, settings.home));
  ASSERT_TRUE(saveNavigation(s.store, settings.navigation));
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_EQ(loaded.home.pinnedNotebooks.size(), kMaxPinnedNotebooks);
  ASSERT_EQ(loaded.navigation.recentNotebooks.size(), kMaxRecentNotebooks);
  EXPECT_EQ(loaded.navigation.recentNotebooks[1], idOf(2));
}

// Details, Move, New notebook reuses a notebook of the typed name.
TEST(PimNotebookPicker, NotebookNamedFindsAnExistingOne) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId life = make(s.store, "Life");
  const RecordId deepGarden = make(s.store, "Garden", life);
  EXPECT_EQ(notebookNamed(s.store, PString("garden")), deepGarden);
  const RecordId garden = make(s.store, "Garden");
  EXPECT_EQ(notebookNamed(s.store, PString("GARDEN")), garden);  // the top level first
  EXPECT_TRUE(isZeroId(notebookNamed(s.store, PString("Gardens"))));
}
