// Search and the time index: spec pim-store (tasks 7.1-7.2).
#include <gtest/gtest.h>

#include "StoreFixture.h"

namespace {

RecordId note(PimStore& store, const char* title, const char* body) {
  Item item = withRoles(title, pim::kRoleNote);
  item.body = body;
  EXPECT_TRUE(store.createItem(item));
  return item.id;
}

}  // namespace

// Spec "Words in any order".
TEST(Search, WordsInAnyOrder) {
  Device d;
  Device::Session s(d);
  RecordId id = note(s.store, "Garden", "Need posts for the fence");
  pim::PVector<PimStore::SearchHit> hits = s.store.search("FENCE posts");
  ASSERT_EQ(hits.size(), 1u);
  EXPECT_EQ(hits[0].item, id);
  EXPECT_FALSE(hits[0].titleMatch);
}

// Spec "Title matches first".
TEST(Search, TitleMatchesFirst) {
  Device d;
  Device::Session s(d);
  RecordId body = note(s.store, "Path", "a gravel board along the edge");
  Item task = withRoles("Gravel delivery", pim::kRoleTask);
  ASSERT_TRUE(s.store.createItem(task));
  d.clock.now += 1000;
  Item edit = fetch(s.store, body);  // the newer change, but only a body match
  edit.body += ".";
  ASSERT_TRUE(s.store.saveItem(edit));
  pim::PVector<PimStore::SearchHit> hits = s.store.search("gravel");
  ASSERT_EQ(hits.size(), 2u);
  EXPECT_EQ(hits[0].item, task.id);
  EXPECT_TRUE(hits[0].titleMatch);
  EXPECT_EQ(hits[1].item, body);
  EXPECT_FALSE(hits[1].titleMatch);
}

// Spec "Every word required".
TEST(Search, EveryWordRequired) {
  Device d;
  Device::Session s(d);
  note(s.store, "Garden", "mend the fence");
  EXPECT_TRUE(s.store.search("fence posts").empty());
  EXPECT_TRUE(s.store.search("   ").empty());
}

TEST(Search, WordsSplitAcrossTitleAndBodyAndBodiesOnTheCard) {
  Device d;
  RecordId id, trashed;
  {
    Device::Session s(d);
    id = note(s.store, "Fence", std::string(5000, 'x').append(" posts").c_str());
    trashed = note(s.store, "Fence posts", "");
    ASSERT_TRUE(s.store.trashItem(trashed));
  }
  Device::Session s(d, 100);  // the long body is left on the card
  EXPECT_FALSE(s.store.bodyIsCached(id));
  pim::PVector<PimStore::SearchHit> hits = s.store.search("posts fence");
  ASSERT_EQ(hits.size(), 1u);  // the trashed one is hidden
  EXPECT_EQ(hits[0].item, id);
}

TEST(Search, NonAsciiTextMatchesExactly) {
  Device d;
  Device::Session s(d);
  RecordId id = note(s.store, "Zäune", "Pfähle kaufen");
  EXPECT_EQ(s.store.search("pfähle").size(), 1u);
  EXPECT_EQ(s.store.search("zäune")[0].item, id);
  EXPECT_TRUE(s.store.search("ZÄUNE").empty());  // only ASCII letters ignore case
}

// Spec "Yesterday's activity", and that a query visits only entries in range.
TEST(TimeIndex, YesterdaysActivity) {
  Device d;
  Device::Session s(d);
  const int64_t dayMs = 24LL * 60 * 60 * 1000;
  const int64_t start = d.clock.now;
  std::vector<RecordId> ids;
  for (int i = 0; i < 1000; ++i) {
    d.clock.now = start + i * 60 * 1000;  // one a minute, over most of a day
    Item item = withRoles("Item", i % 2 ? pim::kRoleTask : pim::kRoleNote);
    ASSERT_TRUE(s.store.createItem(item));
    ids.push_back(item.id);
  }
  const int64_t yesterday = start + 10 * dayMs;
  d.clock.now = yesterday + 1000;
  for (int i : {3, 500, 900}) {
    Item edit = fetch(s.store, ids[i]);
    edit.title = "Changed";
    ASSERT_TRUE(s.store.saveItem(edit));
    d.clock.now += 1000;
  }
  Item done = fetch(s.store, ids[7]);
  pim::setDone(done, true, d.clock.now);
  ASSERT_TRUE(s.store.saveItem(done));  // completed (and so changed) yesterday
  d.clock.now = yesterday + 2 * dayMs;
  Item today = fetch(s.store, ids[8]);
  ASSERT_TRUE(s.store.saveItem(today));  // changed today: not in range

  const uint8_t kinds = PimStore::kChangedTime | PimStore::kCompletedTime;
  size_t visited = 0;
  pim::PVector<PimStore::TimedItem> found =
      s.store.itemsByTime(kinds, yesterday, yesterday + dayMs - 1, false, &visited);
  ASSERT_EQ(found.size(), 4u);
  EXPECT_EQ(found[0].item, ids[3]);
  EXPECT_EQ(found[1].item, ids[500]);
  EXPECT_EQ(found[2].item, ids[900]);
  EXPECT_EQ(found[3].item, ids[7]);
  EXPECT_LE(visited, 5u);  // 3 changes, plus the completed task's change and completion

  // The same after a restart, when the index is built in one go.
  Device::Session again(d);
  EXPECT_EQ(again.store.itemsByTime(kinds, yesterday, yesterday + dayMs - 1, true).size(), 4u);
  EXPECT_EQ(again.store.itemsByTime(kinds, yesterday, yesterday + dayMs - 1, true)[0].item, ids[7]);
  EXPECT_EQ(again.store.itemsByTime(PimStore::kCreatedTime, start, start + 59 * 1000, false).size(), 1u);
}

TEST(TimeIndex, DeletedAndTrashedItemsDropOut) {
  Device d;
  Device::Session s(d);
  Item a = withRoles("A", pim::kRoleNote), b = withRoles("B", pim::kRoleNote);
  ASSERT_TRUE(s.store.createItem(a));
  ASSERT_TRUE(s.store.createItem(b));
  ASSERT_TRUE(s.store.deleteItem(a.id));
  ASSERT_TRUE(s.store.trashItem(b.id));
  EXPECT_TRUE(s.store.itemsByTime(0xFF, 0, INT64_MAX, false).empty());
  ASSERT_TRUE(s.store.restoreItem(b.id));
  EXPECT_EQ(s.store.itemsByTime(0xFF, 0, INT64_MAX, false).size(), 1u);
}
