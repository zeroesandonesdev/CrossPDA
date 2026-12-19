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
  for (const bool back : {false, true}) {
    for (uint8_t actions = back ? 0 : 1; actions <= kMaxActions - (back ? 1 : 0); ++actions) {
      const ActionBarLayout layout = actionBarLayout(back, actions);
      int16_t x = 0;
      for (uint8_t i = 0; i < layout.slots; ++i) {
        const FrameRect slot = actionBarSlot(f, layout, i);
        EXPECT_EQ(slot.x, x);
        EXPECT_EQ(slot.y, f.actionBar.y);
        EXPECT_GE(slot.width, kMinTouchSize);
        EXPECT_GE(slot.height, kMinTouchSize);
        x = static_cast<int16_t>(slot.x + slot.width);
      }
      EXPECT_EQ(x, layout.slots == 1 && back ? 120 : 480);  // a lone Back keeps its quarter
    }
  }
}

TEST(PimFrameLayout, AtMostFourActions) {
  const PimFrame f = pimFrame(480, 800);
  const ActionBarLayout layout = actionBarLayout(false, 6);
  EXPECT_EQ(layout.slots, 4);
  EXPECT_EQ(actionBarSlot(f, layout, 0).width, 120);
  EXPECT_EQ(actionBarSlot(f, layout, 4).width, 0);
  EXPECT_EQ(actionBarSlot(f, actionBarLayout(false, 0), 0).width, 0);
}

TEST(PimFrameLayout, LastSlotTakesLeftoverPixels) {
  const PimFrame f = pimFrame(481, 800);
  const ActionBarLayout layout = actionBarLayout(false, 3);
  EXPECT_EQ(actionBarSlot(f, layout, 0).width, 160);
  EXPECT_EQ(actionBarSlot(f, layout, 2).width, 161);
}

// Owner 2026-12-19: the strip's labels are equally spaced, each centred in its slot.
TEST(PimFrameLayout, AppStripLabelsEquallySpaced) {
  const PimFrame f = pimFrame(480, 800);
  const int16_t widths[kAppSlotCount] = {70, 85, 87, 52, 56};  // 350, so 26 px spare per slot
  FrameRect slots[kAppSlotCount];
  appStripSlots(f.appStrip, widths, slots);
  EXPECT_EQ(slots[0].x, 0);
  EXPECT_EQ(slots[4].x + slots[4].width, 480);
  for (uint8_t i = 0; i < kAppSlotCount; ++i) {
    EXPECT_EQ(slots[i].y, 736);
    EXPECT_EQ(slots[i].height, kAppStripHeight);
    EXPECT_EQ(slots[i].width, widths[i] + 26);
    if (i > 0) {
      EXPECT_EQ(slots[i].x, slots[i - 1].x + slots[i - 1].width);
    }
  }
}

TEST(PimFrameLayout, AppStripLeftoverPixelsGoFirst) {
  const PimFrame f = pimFrame(480, 800);
  const int16_t widths[kAppSlotCount] = {70, 85, 87, 52, 54};  // 348: 26 each, 2 left over
  FrameRect slots[kAppSlotCount];
  appStripSlots(f.appStrip, widths, slots);
  EXPECT_EQ(slots[0].width, 97);
  EXPECT_EQ(slots[1].width, 112);
  EXPECT_EQ(slots[2].width, 113);
  EXPECT_EQ(slots[4].x + slots[4].width, 480);
}

TEST(PimFrameLayout, AppStripEqualWhenLabelsDontFit) {
  const PimFrame f = pimFrame(480, 800);
  FrameRect slots[kAppSlotCount];
  const int16_t tooLong[kAppSlotCount] = {200, 100, 100, 50, 50};
  appStripSlots(f.appStrip, tooLong, slots);
  EXPECT_EQ(slots[4].x, 384);
  EXPECT_EQ(slots[4].width, 96);
  const int16_t tiny[kAppSlotCount] = {300, 100, 20, 20, 20};  // 20 + 4 < kMinTouchSize
  appStripSlots(f.appStrip, tiny, slots);
  EXPECT_EQ(slots[2].width, 96);
}

TEST(PimFrameLayout, OrganiserLookOnlyOnPortraitTouch) {
  EXPECT_TRUE(organiserLookApplies(true, true, true));
  EXPECT_FALSE(organiserLookApplies(false, true, true));
  EXPECT_FALSE(organiserLookApplies(true, false, true));
  EXPECT_FALSE(organiserLookApplies(true, true, false));
}

TEST(PimFrameLayout, BackRowIsATouchRowAtTheBottom) {
  // X4 Pro portrait content area; the theme's hint band is 0 px on touch.
  const FrameRect row = backRow(FrameRect{0, 0, 480, 800});
  EXPECT_EQ(row.y, 752);
  EXPECT_EQ(row.height, kMinTouchSize);
  EXPECT_EQ(row.width, 480);
  const FrameRect inset = backRow(FrameRect{10, 20, 460, 760});
  EXPECT_EQ(inset.y + inset.height, 780);
  EXPECT_EQ(inset.x, 10);
  EXPECT_EQ(backRow(FrameRect{0, 0, 480, 30}).height, 30);
}

// The Launcher has no Back: its four actions take all four slots, and
// action 0 is slot 0 (design D40).
TEST(PimFrameLayout, ActionBarWithoutBack) {
  const ActionBarLayout launcher = actionBarLayout(false, 4);
  EXPECT_EQ(launcher.slots, 4);
  EXPECT_EQ(launcher.firstAction, 0);
  EXPECT_EQ(launcher.actions, 4);
  EXPECT_FALSE(launcher.overflow);
  const ActionBarLayout list = actionBarLayout(true, 3);
  EXPECT_EQ(list.slots, 4);
  EXPECT_EQ(list.firstAction, 1);
  EXPECT_EQ(list.actions, 3);
  EXPECT_FALSE(list.overflow);
  const ActionBarLayout tooMany = actionBarLayout(true, 4);
  EXPECT_EQ(tooMany.slots, 4);
  EXPECT_EQ(tooMany.actions, 3);
  EXPECT_TRUE(tooMany.overflow);
  const ActionBarLayout backOnly = actionBarLayout(true, 0);
  EXPECT_EQ(backOnly.slots, 1);
  EXPECT_FALSE(backOnly.overflow);
}

// Back is always the left quarter; the actions share the rest (owner, 2026-12-18).
TEST(PimFrameLayout, BackOnTheLeft) {
  const PimFrame f = pimFrame(480, 800);
  const ActionBarLayout backOnly = actionBarLayout(true, 0);
  EXPECT_EQ(actionBarSlot(f, backOnly, 0).x, 0);
  EXPECT_EQ(actionBarSlot(f, backOnly, 0).width, 120);
  EXPECT_EQ(actionBarSlot(f, backOnly, 1).width, 0);
  const ActionBarLayout two = actionBarLayout(true, 2);
  EXPECT_EQ(actionBarSlot(f, two, 0).width, 120);
  EXPECT_EQ(actionBarSlot(f, two, 1).x, 120);
  EXPECT_EQ(actionBarSlot(f, two, 1).width, 180);
  EXPECT_EQ(actionBarSlot(f, two, 2).x, 300);
  EXPECT_EQ(actionBarSlot(f, two, 2).width, 180);
  const ActionBarLayout full = actionBarLayout(true, 3);
  for (uint8_t i = 0; i < 4; ++i) {
    EXPECT_EQ(actionBarSlot(f, full, i).x, 120 * i);
    EXPECT_EQ(actionBarSlot(f, full, i).width, 120);
  }
  const ActionBarLayout launcher = actionBarLayout(false, 2);
  EXPECT_EQ(actionBarSlot(f, launcher, 0).width, 240);
  EXPECT_EQ(actionBarSlot(f, launcher, 1).x, 240);
  EXPECT_EQ(backQuarter(f.actionBar).width, 120);
}

// The reading bar and the Font screen leave for the app tapped in the strip.
TEST(PimFrameLayout, AppSlotAt) {
  const PimFrame frame = pimFrame(480, 800);
  const int16_t widths[kAppSlotCount] = {70, 85, 87, 52, 56};
  FrameRect slots[kAppSlotCount];
  appStripSlots(frame.appStrip, widths, slots);
  EXPECT_EQ(appSlotAt(slots, 10, 770), 0);
  EXPECT_EQ(appSlotAt(slots, 95, 770), 0);
  EXPECT_EQ(appSlotAt(slots, 96, 770), 1);
  EXPECT_EQ(appSlotAt(slots, 240, 770), 2);
  EXPECT_EQ(appSlotAt(slots, 479, 799), 4);
  EXPECT_EQ(appSlotAt(slots, 240, 735), -1);  // the action bar
  EXPECT_EQ(appSlotAt(slots, 240, 800), -1);
}

// The reading bar: "Bookmark" needs more than a quarter of the bar.
TEST(PimFrameLayout, FitSlotsGivesALongLabelRoom) {
  const int16_t need[] = {60, 136, 60, 70};
  int16_t widths[4];
  fitSlots(480, need, 4, widths);
  EXPECT_EQ(widths[1], 136);
  EXPECT_EQ(widths[0] + widths[1] + widths[2] + widths[3], 480);
  for (int i = 0; i < 4; ++i) EXPECT_GE(widths[i], need[i]);
}

TEST(PimFrameLayout, FitSlotsEqualWhenAllFit) {
  const int16_t need[] = {60, 60, 60, 60};
  int16_t widths[4];
  fitSlots(482, need, 4, widths);
  EXPECT_EQ(widths[0], 120);
  EXPECT_EQ(widths[3], 122);
}

TEST(PimFrameLayout, FitSlotsTooLittleRoom) {
  const int16_t need[] = {200, 200};
  int16_t widths[2];
  fitSlots(300, need, 2, widths);
  EXPECT_EQ(widths[0] + widths[1], 300);
}
