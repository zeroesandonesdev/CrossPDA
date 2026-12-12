#include <PimRefreshPolicy.h>
#include <gtest/gtest.h>

using namespace pim::ui;

namespace {

AppearanceSettings withRefresh(FullRefresh mode, uint8_t every = 15) {
  AppearanceSettings settings;
  settings.fullRefresh = mode;
  settings.refreshEveryN = every;
  return settings;
}

}  // namespace

// Spec scenario "Default": Tasks to Calendar cleans once; changes within Calendar are fast.
TEST(PimRefreshPolicy, AppSwitchDefault) {
  RefreshPolicy policy;
  const AppearanceSettings settings;  // OnAppSwitch by default
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 5, true, false), PanelRefresh::Clean);  // from Home
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 5, false, false), PanelRefresh::Fast);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Calendar, 6, true, false), PanelRefresh::Clean);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Calendar, 6, false, false), PanelRefresh::Fast);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Calendar, 7, true, false), PanelRefresh::Fast);  // same app
}

TEST(PimRefreshPolicy, BackFromAnotherScreen) {
  RefreshPolicy policy;
  const AppearanceSettings settings;
  policy.onScreenRedraw(settings, AppSlot::Tasks, 5, true, false);
  // Control centre pushed (6) and closed (7): the same screen, no clean.
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 7, false, false), PanelRefresh::Fast);
  // A book opened (8), then Tasks opened again (9): a switch, though the same app.
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 9, true, false), PanelRefresh::Clean);
}

TEST(PimRefreshPolicy, EveryNScreenChanges) {
  RefreshPolicy policy;
  const AppearanceSettings settings = withRefresh(FullRefresh::EveryNChanges, 3);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 1, true, false), PanelRefresh::Fast);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 1, false, false), PanelRefresh::Fast);  // not a change
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 2, false, false), PanelRefresh::Fast);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 3, false, false), PanelRefresh::Clean);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 4, false, false), PanelRefresh::Fast);
}

TEST(PimRefreshPolicy, EveryZeroMeansEvery) {
  RefreshPolicy policy;
  const AppearanceSettings settings = withRefresh(FullRefresh::EveryNChanges, 0);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 1, true, false), PanelRefresh::Clean);
}

TEST(PimRefreshPolicy, OnlyWhenAsked) {
  RefreshPolicy policy;
  const AppearanceSettings settings = withRefresh(FullRefresh::OnlyWhenAsked);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 1, true, false), PanelRefresh::Fast);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Calendar, 2, true, false), PanelRefresh::Fast);
  for (int i = 0; i < 100; ++i) policy.onStripPush();
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Calendar, 2, false, false), PanelRefresh::Fast);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Calendar, 2, false, true), PanelRefresh::Clean);
}

TEST(PimRefreshPolicy, StripPushesCleanTheNextRedraw) {
  RefreshPolicy policy;
  const AppearanceSettings settings;
  policy.onScreenRedraw(settings, AppSlot::Tasks, 1, true, false);
  for (uint16_t i = 0; i + 1 < kStripPushesBeforeClean; ++i) policy.onStripPush();
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 1, false, false), PanelRefresh::Fast);
  policy.onStripPush();
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 1, false, false), PanelRefresh::Clean);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 1, false, false), PanelRefresh::Fast);
}

TEST(PimRefreshPolicy, AskedCleanResetsCounts) {
  RefreshPolicy policy;
  const AppearanceSettings settings = withRefresh(FullRefresh::EveryNChanges, 3);
  policy.onScreenRedraw(settings, AppSlot::Tasks, 1, true, false);
  policy.onScreenRedraw(settings, AppSlot::Tasks, 2, false, false);
  for (uint16_t i = 0; i < kStripPushesBeforeClean; ++i) policy.onStripPush();
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 2, false, true), PanelRefresh::Clean);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 3, false, false), PanelRefresh::Fast);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 4, false, false), PanelRefresh::Fast);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Tasks, 5, false, false), PanelRefresh::Clean);
}

TEST(PimRefreshPolicy, EveryNinetyNine) {
  RefreshPolicy policy;
  const AppearanceSettings settings = withRefresh(FullRefresh::EveryNChanges, 99);
  for (uint32_t visit = 1; visit < 99; ++visit) {
    EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Notes, visit, false, false), PanelRefresh::Fast);
  }
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Notes, 99, false, false), PanelRefresh::Clean);
}

// Live pushes clean the whole screen every kLivePushesBeforeClean, and do
// not count towards the next redraw's clean.
TEST(PimRefreshPolicy, LivePushesCleanThemselves) {
  RefreshPolicy policy;
  AppearanceSettings settings;
  settings.fullRefresh = FullRefresh::OnlyWhenAsked;
  EXPECT_EQ(policy.onLivePush(settings), PanelRefresh::Fast);
  settings.fullRefresh = FullRefresh::OnAppSwitch;
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Today, 1, true, false), PanelRefresh::Clean);
  for (uint16_t i = 1; i < kLivePushesBeforeClean; ++i) ASSERT_EQ(policy.onLivePush(settings), PanelRefresh::Fast);
  EXPECT_EQ(policy.onScreenRedraw(settings, AppSlot::Today, 1, false, false), PanelRefresh::Fast);
  EXPECT_EQ(policy.onLivePush(settings), PanelRefresh::Clean);
  EXPECT_EQ(policy.onLivePush(settings), PanelRefresh::Fast);
}
