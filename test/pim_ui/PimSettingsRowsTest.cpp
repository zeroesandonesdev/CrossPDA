#include <PimButtons.h>
#include <PimSettingsRows.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

TEST(PimSettingsRows, RefreshEveryOnlyWithEveryN) {
  PimSettings settings;
  SettingRow rows[kMaxSettingRows];
  ASSERT_EQ(settingRows(SettingsPage::Main, settings, rows), 3u);
  EXPECT_EQ(rows[0], SettingRow::Density);
  EXPECT_EQ(rows[2], SettingRow::Templates);
  settings.appearance.fullRefresh = FullRefresh::EveryNChanges;
  ASSERT_EQ(settingRows(SettingsPage::Main, settings, rows), 4u);
  EXPECT_EQ(rows[2], SettingRow::RefreshEvery);
  EXPECT_EQ(settingRows(SettingsPage::Buttons, settings, rows), 6u);
  EXPECT_EQ(rows[5], SettingRow::RightHold);
  ASSERT_EQ(settingRows(SettingsPage::Typing, settings, rows), 4u);
  EXPECT_EQ(rows[0], SettingRow::WordList);
  EXPECT_EQ(rows[3], SettingRow::LearnedWords);
}

TEST(PimSettingsRows, ChoicesRoundTrip) {
  const SettingRow choosable[] = {SettingRow::HomeScreen,     SettingRow::Density,      SettingRow::FullRefresh,
                                  SettingRow::RefreshEvery,   SettingRow::FirstWeekday, SettingRow::DateOrder,
                                  SettingRow::HomeTap,        SettingRow::RightHold,    SettingRow::AutoCapitalise,
                                  SettingRow::DoubleSpaceStop};
  for (const SettingRow row : choosable) {
    for (uint8_t i = 0; i < settingChoiceCount(row); ++i) {
      PimSettings settings;
      applySettingChoice(row, i, settings);
      EXPECT_EQ(settingChoice(row, settings), i) << static_cast<int>(row);
    }
  }
  EXPECT_EQ(settingChoiceCount(SettingRow::Buttons), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::Templates), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::Typing), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::WordList), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::LearnedWords), 0);
}

TEST(PimSettingsRows, Areas) {
  PimSettings settings;
  EXPECT_EQ(applySettingChoice(SettingRow::HomeScreen, 1, settings), kAreaHome);
  EXPECT_EQ(applySettingChoice(SettingRow::Density, 2, settings), kAreaAppearance);
  EXPECT_EQ(applySettingChoice(SettingRow::LeftHold, 7, settings), kAreaNavigation);
  EXPECT_EQ(buttonAction(settings.navigation, settings.home.home, PimButton::Left, Press::Hold),
            ButtonAction::QuickNote);
  EXPECT_EQ(settings.appearance.density, Density::Large);
  EXPECT_EQ(applySettingChoice(SettingRow::AutoCapitalise, 1, settings), kAreaSecurity);
  EXPECT_FALSE(settings.typing.autoCapitalise);
}

// Picking Home tap's default stores nothing, so it keeps following the home screen.
TEST(PimSettingsRows, HomeTapDefaultFollowsHomeScreen) {
  PimSettings settings;
  applySettingChoice(SettingRow::HomeTap, static_cast<uint8_t>(ButtonAction::Today), settings);
  applySettingChoice(SettingRow::HomeScreen, static_cast<uint8_t>(HomeScreen::Launcher), settings);
  EXPECT_EQ(settingChoice(SettingRow::HomeTap, settings), static_cast<uint8_t>(ButtonAction::Launcher));
}

TEST(PimSettingsRows, RefreshEveryNearest) {
  PimSettings settings;
  settings.appearance.refreshEveryN = 27;  // set by older firmware or sync
  EXPECT_EQ(kRefreshEveryChoices[settingChoice(SettingRow::RefreshEvery, settings)], 30);
}

// Spec pim-home "Choosing the launcher" and pim-navigation "Remapping": choices persist.
TEST(PimSettingsRows, ChoicesSurviveRestart) {
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    PimSettings settings = loadSettings(s.store);
    applySettingChoice(SettingRow::HomeScreen, 1, settings);
    applySettingChoice(SettingRow::LeftHold, static_cast<uint8_t>(ButtonAction::QuickNote), settings);
    applySettingChoice(SettingRow::DateOrder, 2, settings);
    ASSERT_TRUE(saveHome(s.store, settings.home));
    ASSERT_TRUE(saveNavigation(s.store, settings.navigation));
    ASSERT_TRUE(saveAppearance(s.store, settings.appearance));
  }
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_EQ(loaded.home.home, HomeScreen::Launcher);
  EXPECT_EQ(loaded.appearance.dateOrder, DateOrder::YearMonthDay);
  EXPECT_EQ(buttonAction(loaded.navigation, loaded.home.home, PimButton::Left, Press::Hold), ButtonAction::QuickNote);
}
