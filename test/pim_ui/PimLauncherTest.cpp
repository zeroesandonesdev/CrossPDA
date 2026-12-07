#include <PimLauncher.h>
#include <gtest/gtest.h>

using namespace pim::ui;

// The tiles cover the content area of an 800 x 480 portrait screen exactly,
// without overlaps, and are all large enough to tap.
TEST(PimLauncher, TilesCoverContent) {
  const PimFrame frame = pimFrame(480, 800);
  const FrameRect& content = frame.content;
  long area = 0;
  for (uint8_t i = 0; i < kLauncherAppCount; ++i) {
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
