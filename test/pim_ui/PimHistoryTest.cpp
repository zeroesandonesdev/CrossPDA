#include <PimHistory.h>
#include <gtest/gtest.h>

using namespace pim::ui;

namespace {

constexpr uint8_t kHome = 1;
constexpr uint8_t kList = 2;
constexpr uint8_t kItem = 3;

HistoryEntry entry(uint8_t screen, AppSlot app, uint8_t itemByte = 0) {
  HistoryEntry e;
  e.screen = screen;
  e.app = app;
  e.item[0] = itemByte;
  return e;
}

const HistoryEntry kHomeEntry = entry(kHome, AppSlot::Today);

}  // namespace

// Spec "Jumping between apps": the strip replaces the history.
TEST(PimHistory, AppStripResets) {
  ScreenHistory history;
  const HistoryEntry contacts = entry(kList, AppSlot::Contacts);
  history.resetTo(kHomeEntry, &contacts);
  history.push(entry(kItem, AppSlot::Contacts, 7));
  const HistoryEntry tasks = entry(kList, AppSlot::Tasks);
  history.resetTo(kHomeEntry, &tasks);
  ASSERT_EQ(history.size(), 2u);
  EXPECT_EQ(history.at(0).screen, kHome);
  EXPECT_EQ(history.top().app, AppSlot::Tasks);
  EXPECT_TRUE(history.pop());
  EXPECT_EQ(history.top().screen, kHome);
}

TEST(PimHistory, HomeSlotLeavesOnlyHome) {
  ScreenHistory history;
  history.resetTo(kHomeEntry, nullptr);
  EXPECT_EQ(history.size(), 1u);
  EXPECT_FALSE(history.pop());
  EXPECT_EQ(history.size(), 1u);
}

TEST(PimHistory, PopOnEmptyIsSafe) {
  ScreenHistory history;
  EXPECT_TRUE(history.empty());
  EXPECT_FALSE(history.pop());
  history.setAnchor(ScrollAnchor{});  // no effect, no crash
}

// Spec "Note from a task and back": Back returns to the task at the same place.
TEST(PimHistory, LinkPushAndBackKeepsAnchor) {
  ScreenHistory history;
  const HistoryEntry tasks = entry(kList, AppSlot::Tasks);
  history.resetTo(kHomeEntry, &tasks);
  history.push(entry(kItem, AppSlot::Tasks, 1));  // "Fix fence"
  ScrollAnchor anchor;
  anchor.item[0] = 42;
  anchor.time = 1234;
  history.setAnchor(anchor);
  history.push(entry(kItem, AppSlot::Notes, 2));  // "Fencing ideas"
  ASSERT_TRUE(history.pop());
  EXPECT_EQ(history.top().item[0], 1);
  EXPECT_EQ(history.top().anchor.item[0], 42);
  EXPECT_EQ(history.top().anchor.time, 1234);
}

TEST(PimHistory, CapDropsOldestAboveHome) {
  ScreenHistory history;
  history.resetTo(kHomeEntry, nullptr);
  for (uint8_t i = 1; i <= 20; ++i) history.push(entry(kItem, AppSlot::Notes, i));
  ASSERT_EQ(history.size(), ScreenHistory::kMaxDepth);
  EXPECT_EQ(history.at(0).screen, kHome);
  EXPECT_EQ(history.at(1).item[0], 6);  // 1-5 dropped
  EXPECT_EQ(history.top().item[0], 20);
  size_t pops = 0;
  while (history.pop()) ++pops;
  EXPECT_EQ(pops, ScreenHistory::kMaxDepth - 1);
  EXPECT_EQ(history.top().screen, kHome);
}

// Starting from Home then an app, the app entry is the first one dropped.
TEST(PimHistory, CapBoundaryFromAppStrip) {
  ScreenHistory history;
  const HistoryEntry tasks = entry(kList, AppSlot::Tasks);
  history.resetTo(kHomeEntry, &tasks);
  for (uint8_t i = 1; i <= 14; ++i) history.push(entry(kItem, AppSlot::Tasks, i));
  ASSERT_EQ(history.size(), 16u);  // full, nothing dropped yet
  EXPECT_EQ(history.at(1).screen, kList);
  history.push(entry(kItem, AppSlot::Tasks, 15));
  ASSERT_EQ(history.size(), 16u);
  EXPECT_EQ(history.at(0).screen, kHome);
  EXPECT_EQ(history.at(1).item[0], 1);  // only the app list went
  EXPECT_EQ(history.top().item[0], 15);
}

TEST(PimHistory, SetAnchorOnlyChangesTop) {
  ScreenHistory history;
  history.resetTo(kHomeEntry, nullptr);
  history.push(entry(kItem, AppSlot::Notes, 1));
  ScrollAnchor anchor;
  anchor.time = 99;
  history.setAnchor(anchor);
  EXPECT_EQ(history.at(0).anchor.time, 0);
  EXPECT_EQ(history.top().anchor.time, 99);
}

TEST(PimHistory, ResetFromFull) {
  ScreenHistory history;
  history.resetTo(kHomeEntry, nullptr);
  for (uint8_t i = 1; i <= 20; ++i) history.push(entry(kItem, AppSlot::Notes, i));
  const HistoryEntry contacts = entry(kList, AppSlot::Contacts);
  history.resetTo(kHomeEntry, &contacts);
  ASSERT_EQ(history.size(), 2u);
  EXPECT_EQ(history.top().app, AppSlot::Contacts);
}

// Leaving a book returns to the screen it was opened from, unless the
// history moved on meanwhile (Settings from the reader resets it).
TEST(PimHistory, ReturnAfterABook) {
  ScreenHistory history;
  const HistoryEntry list = entry(kList, AppSlot::Today);
  history.resetTo(kHomeEntry, &list);
  EXPECT_TRUE(returnsToMarked(kList, history));
  EXPECT_FALSE(returnsToMarked(0, history));  // nothing marked: Home
  history.push(entry(kItem, AppSlot::Today));
  EXPECT_FALSE(returnsToMarked(kList, history));
  EXPECT_FALSE(returnsToMarked(kList, ScreenHistory{}));
}
