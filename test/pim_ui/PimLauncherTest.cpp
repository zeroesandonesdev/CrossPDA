#include <PimLauncher.h>
#include <gtest/gtest.h>

using namespace pim::ui;

// The tiles cover the content area of an 800 x 480 portrait screen exactly,
// without overlaps, and are all large enough to tap.
TEST(PimLauncher, TilesCoverContent) {
  const PimFrame frame = pimFrame(480, 800);
  const FrameRect& content = frame.content;
  long area = 0;
  for (uint8_t i = 0; i < kLauncherPageSize; ++i) {
    const FrameRect tile = launcherTile(content, i);
    EXPECT_GE(tile.width, kMinTouchSize);
    EXPECT_GE(tile.height, kMinTouchSize);
    EXPECT_GE(tile.x, content.x);
    EXPECT_GE(tile.y, content.y);
    EXPECT_LE(tile.x + tile.width, content.x + content.width);
    EXPECT_LE(tile.y + tile.height, content.y + content.height);
    area += static_cast<long>(tile.width) * tile.height;
    for (uint8_t j = 0; j < i; ++j) {
      const FrameRect other = launcherTile(content, j);
      const bool apart = tile.x >= other.x + other.width || other.x >= tile.x + tile.width ||
                         tile.y >= other.y + other.height || other.y >= tile.y + tile.height;
      EXPECT_TRUE(apart) << int(i) << " overlaps " << int(j);
    }
  }
  EXPECT_EQ(area, static_cast<long>(content.width) * content.height);
}

// Spec order, three to a row: Books (8th) is in the third row, middle.
TEST(PimLauncher, SpecOrder) {
  const FrameRect content{0, 0, 480, 584};
  const FrameRect books = launcherTile(content, static_cast<uint8_t>(LauncherApp::Books));
  EXPECT_EQ(books.x, 160);
  EXPECT_EQ(books.y, 2 * 146);
  const FrameRect files = launcherTile(content, static_cast<uint8_t>(LauncherApp::Files));
  EXPECT_EQ(files.x + files.width, 480);
  EXPECT_EQ(files.y + files.height, 584);
}

// Spec pim-home "Second page": 16 apps, 12 to a page; Next shows the last four.
TEST(PimLauncher, SecondPage) {
  EXPECT_EQ(launcherPageCount(16), 2);
  EXPECT_EQ(launcherPageStart(1), 12u);
  EXPECT_EQ(launcherPageLength(16, 0), 12u);
  EXPECT_EQ(launcherPageLength(16, 1), 4u);
  EXPECT_EQ(launcherPageLength(16, 2), 0u);
  EXPECT_EQ(launcherPageCount(12), 1);
  EXPECT_EQ(launcherPageCount(13), 2);
  EXPECT_EQ(launcherPageCount(0), 1);  // an empty Launcher still has its page
  EXPECT_EQ(launcherPageCount(7, 3), 3);
  EXPECT_EQ(launcherPageLength(7, 2, 3), 1u);
}

// Spec pim-home "Hiding an app": Trash off is on no page; on again, it goes last.
TEST(PimLauncher, HidingAnApp) {
  LauncherOrder order;
  ASSERT_TRUE(showApp(order, LauncherApp::Trash, false));
  EXPECT_FALSE(appShown(order, LauncherApp::Trash));
  EXPECT_EQ(order.shownCount, kLauncherAppCount - 1);
  for (uint8_t i = 0; i < order.shownCount; ++i) EXPECT_NE(order.apps[i], static_cast<uint8_t>(LauncherApp::Trash));
  EXPECT_FALSE(showApp(order, LauncherApp::Trash, false));  // already hidden
  ASSERT_TRUE(showApp(order, LauncherApp::Trash, true));
  EXPECT_EQ(order.apps[order.shownCount - 1], static_cast<uint8_t>(LauncherApp::Trash));
  // Settings stays: the Launcher is the way back to it.
  EXPECT_FALSE(showApp(order, LauncherApp::Settings, false));
  EXPECT_TRUE(appShown(order, LauncherApp::Settings));
}

TEST(PimLauncher, MoveApp) {
  LauncherOrder order;
  EXPECT_FALSE(moveApp(order, LauncherApp::Calendar, -1));  // first
  ASSERT_TRUE(moveApp(order, LauncherApp::Calendar, 1));
  EXPECT_EQ(order.apps[0], static_cast<uint8_t>(LauncherApp::Contacts));
  EXPECT_EQ(order.apps[1], static_cast<uint8_t>(LauncherApp::Calendar));
  ASSERT_TRUE(showApp(order, LauncherApp::Files, false));
  EXPECT_FALSE(moveApp(order, LauncherApp::Files, -1));  // hidden apps don't move
  EXPECT_FALSE(moveApp(order, LauncherApp::News, 1));    // now the last shown
  EXPECT_FALSE(sameLauncherOrder(order, LauncherOrder{}));
}

// Stored lists: unknown ids and repeats are dropped; an app in neither list
// (new in this firmware) goes after the shown ones, in id order; Settings
// is never hidden.
TEST(PimLauncher, OrderFromStoredLists) {
  const uint8_t shown[] = {3, 0, 3, 200, 9};
  const uint8_t hidden[] = {1, 2, 4, 5, 6, 7, 8, 11, 77};
  const LauncherOrder order = launcherOrderFrom(shown, sizeof(shown), hidden, sizeof(hidden));
  EXPECT_EQ(order.apps[0], 3);
  EXPECT_EQ(order.apps[1], 0);
  EXPECT_EQ(order.apps[2], 9);
  ASSERT_EQ(order.shownCount, 6);
  EXPECT_EQ(order.apps[3], 10);  // Sync, in neither list: appended in id order
  EXPECT_EQ(order.apps[4], 12);  // News
  EXPECT_EQ(order.apps[5], 13);  // and Projects
  EXPECT_EQ(order.apps[6], 1);   // then the hidden ones in id order
  EXPECT_EQ(order.apps[13], 11);
  const uint8_t settingsHidden[] = {static_cast<uint8_t>(LauncherApp::Settings)};
  const uint8_t onlyCalendar[] = {0};
  const LauncherOrder kept = launcherOrderFrom(onlyCalendar, 1, settingsHidden, 1);
  EXPECT_TRUE(appShown(kept, LauncherApp::Settings));
}

// pim-projects D11 (owner, 2026-12-28): Projects right after Notes, Sync
// still on page one (greyed when not set up), Files and News on page two.
TEST(PimLauncher, DefaultOrderPutsProjectsAfterNotes) {
  const LauncherOrder order;
  EXPECT_EQ(order.shownCount, kLauncherAppCount);
  EXPECT_EQ(launcherPageCount(order.shownCount), 2);
  EXPECT_EQ(order.apps[3], static_cast<uint8_t>(LauncherApp::Notes));
  EXPECT_EQ(order.apps[4], static_cast<uint8_t>(LauncherApp::Projects));
  EXPECT_EQ(order.apps[5], static_cast<uint8_t>(LauncherApp::Weather));
  EXPECT_EQ(order.apps[11], static_cast<uint8_t>(LauncherApp::Sync));
  EXPECT_EQ(order.apps[12], static_cast<uint8_t>(LauncherApp::Files));
  EXPECT_EQ(order.apps[13], static_cast<uint8_t>(LauncherApp::News));
  EXPECT_EQ(launcherPageLength(order.shownCount, 1), 2u);
  EXPECT_FALSE(launcherAppListed(LauncherApp::Sync));
  EXPECT_TRUE(launcherAppListed(LauncherApp::News));
  EXPECT_TRUE(launcherAppListed(LauncherApp::Projects));
}

// Stored lists from before Projects get it at the end of the shown apps.
TEST(PimLauncher, ProjectsGoesLastInAStoredOrder) {
  const uint8_t oldDefault[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  LauncherOrder order = launcherOrderFrom(oldDefault, sizeof(oldDefault), nullptr, 0);
  ASSERT_EQ(order.shownCount, kLauncherAppCount);
  EXPECT_EQ(order.apps[12], static_cast<uint8_t>(LauncherApp::News));
  EXPECT_EQ(order.apps[13], static_cast<uint8_t>(LauncherApp::Projects));

  const uint8_t shownBar7[] = {0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 11, 12};
  const uint8_t hidden7[] = {7};
  order = launcherOrderFrom(shownBar7, sizeof(shownBar7), hidden7, sizeof(hidden7));
  ASSERT_EQ(order.shownCount, kLauncherAppCount - 1);
  EXPECT_EQ(order.apps[12], static_cast<uint8_t>(LauncherApp::Projects));
  EXPECT_EQ(order.apps[13], static_cast<uint8_t>(LauncherApp::Books));
}

// A list from before News ({0..11}): News, then Projects, at the end.
TEST(PimLauncher, ProjectsLastAfterAListFromBeforeNews) {
  const uint8_t beforeNews[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  const LauncherOrder order = launcherOrderFrom(beforeNews, sizeof(beforeNews), nullptr, 0);
  ASSERT_EQ(order.shownCount, kLauncherAppCount);
  EXPECT_EQ(order.apps[12], static_cast<uint8_t>(LauncherApp::News));
  EXPECT_EQ(order.apps[13], static_cast<uint8_t>(LauncherApp::Projects));
  // Two empty lists are no stored order.
  EXPECT_TRUE(sameLauncherOrder(launcherOrderFrom(nullptr, 0, nullptr, 0), LauncherOrder{}));
}

// Moves skip Sync, which isn't on Settings > Launcher, so it keeps its place.
TEST(PimLauncher, MovesSkipSync) {
  LauncherOrder order;
  ASSERT_TRUE(moveApp(order, LauncherApp::Files, -1));
  EXPECT_EQ(order.apps[10], static_cast<uint8_t>(LauncherApp::Files));
  EXPECT_EQ(order.apps[11], static_cast<uint8_t>(LauncherApp::Sync));
  EXPECT_EQ(order.apps[12], static_cast<uint8_t>(LauncherApp::Settings));
  ASSERT_TRUE(moveApp(order, LauncherApp::Settings, 1));
  EXPECT_EQ(order.apps[11], static_cast<uint8_t>(LauncherApp::Sync));
  EXPECT_EQ(order.apps[13], static_cast<uint8_t>(LauncherApp::Settings));
}
