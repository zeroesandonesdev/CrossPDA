#include <gtest/gtest.h>

#include "PimFrameLayout.h"

using namespace pim::ui;

// Spec pim-appearance "Fixed screen frame", on the X4 Pro's 480x800 portrait screen.
TEST(PimFrameLayout, PortraitBands) {
  const PimFrame f = pimFrame(480, 800);
  EXPECT_EQ(f.status.y, 0);
  EXPECT_EQ(f.status.height, 32);
  EXPECT_EQ(f.title.y, 32);
  EXPECT_EQ(f.title.height, 56);
  EXPECT_EQ(f.content.y, 88);
  EXPECT_EQ(f.content.height, 584);
  EXPECT_EQ(f.actionBar.y, 672);
  EXPECT_EQ(f.actionBar.height, 64);
  EXPECT_EQ(f.appStrip.y, 736);
  EXPECT_EQ(f.appStrip.height, 64);
  EXPECT_EQ(f.appStrip.y + f.appStrip.height, 800);
  EXPECT_EQ(f.content.width, 480);
}

TEST(PimFrameLayout, ContentNeverNegative) { EXPECT_EQ(pimFrame(480, 100).content.height, 0); }

TEST(PimFrameLayout, ActionSlotsShareTheBar) {
  const PimFrame f = pimFrame(480, 800);
  for (uint8_t count = 1; count <= kMaxActions; ++count) {
    int16_t x = 0;
    for (uint8_t i = 0; i < count; ++i) {
      const FrameRect slot = actionSlot(f, count, i);
      EXPECT_EQ(slot.x, x);
      EXPECT_EQ(slot.y, f.actionBar.y);
      EXPECT_GE(slot.width, kMinTouchSize);
      EXPECT_GE(slot.height, kMinTouchSize);
      x = static_cast<int16_t>(slot.x + slot.width);
    }
    EXPECT_EQ(x, 480);  // no gap at the right edge
  }
}

TEST(PimFrameLayout, AtMostFourActions) {
  const PimFrame f = pimFrame(480, 800);
  EXPECT_EQ(actionSlot(f, 6, 0).width, 120);
  EXPECT_EQ(actionSlot(f, 6, 4).width, 0);
  EXPECT_EQ(actionSlot(f, 0, 0).width, 0);
}

TEST(PimFrameLayout, LastSlotTakesLeftoverPixels) {
  const PimFrame f = pimFrame(481, 800);
  EXPECT_EQ(actionSlot(f, 3, 0).width, 160);
  EXPECT_EQ(actionSlot(f, 3, 2).width, 161);
}

TEST(PimFrameLayout, FiveAppSlots) {
  const PimFrame f = pimFrame(480, 800);
  EXPECT_EQ(appSlot(f, AppSlot::Today).x, 0);
  EXPECT_EQ(appSlot(f, AppSlot::Notes).x, 384);
  EXPECT_EQ(appSlot(f, AppSlot::Notes).width, 96);
  EXPECT_EQ(appSlot(f, AppSlot::Calendar).y, 736);
  EXPECT_GE(appSlot(f, AppSlot::Tasks).height, kMinTouchSize);
}
