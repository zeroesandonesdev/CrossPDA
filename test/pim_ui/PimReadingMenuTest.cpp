#include <gtest/gtest.h>

#include "PimReadingMenu.h"

using namespace pim::ui;

// Spec pim-books "Chapter list": Index is the first entry.
TEST(PimReadingMenu, FullMenuInOrder) {
  ReadingMenuItem items[kReadingMenuMax];
  ASSERT_EQ(readingMenuItems(true, true, true, true, items), 7);
  EXPECT_EQ(items[0], ReadingMenuItem::Index);
  EXPECT_EQ(items[1], ReadingMenuItem::Bookmarks);
  EXPECT_EQ(items[2], ReadingMenuItem::Highlights);
  EXPECT_EQ(items[3], ReadingMenuItem::NightMode);
  EXPECT_EQ(items[4], ReadingMenuItem::FrontLight);
  EXPECT_EQ(items[5], ReadingMenuItem::Display);
  EXPECT_EQ(items[6], ReadingMenuItem::Pages);
}

TEST(PimReadingMenu, LeavesOutWhatTheBookOrDeviceLacks) {
  ReadingMenuItem items[kReadingMenuMax];
  ASSERT_EQ(readingMenuItems(false, false, false, true, items), 4);
  EXPECT_EQ(items[0], ReadingMenuItem::Index);
  EXPECT_EQ(items[1], ReadingMenuItem::NightMode);
  EXPECT_EQ(items[2], ReadingMenuItem::Display);
  EXPECT_EQ(items[3], ReadingMenuItem::Pages);
}

TEST(PimReadingMenu, DisplayItems) {
  ReadingDisplayItem items[kReadingDisplayMax];
  ASSERT_EQ(readingDisplayItems(true, true, items), 3);
  EXPECT_EQ(items[0], ReadingDisplayItem::Orientation);
  EXPECT_EQ(items[1], ReadingDisplayItem::FrontLight);
  EXPECT_EQ(items[2], ReadingDisplayItem::NightMode);
  ASSERT_EQ(readingDisplayItems(false, true, items), 2);
  EXPECT_EQ(items[1], ReadingDisplayItem::NightMode);
  ASSERT_EQ(readingDisplayItems(false, false, items), 1);
}

// The slide switch can own night mode; then the menu leaves it out.
TEST(PimReadingMenu, NightModeOwnedBySlideSwitch) {
  ReadingMenuItem items[kReadingMenuMax];
  ASSERT_EQ(readingMenuItems(false, false, false, false, items), 3);
  EXPECT_EQ(items[1], ReadingMenuItem::Display);
}
