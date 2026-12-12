#include <PimButtons.h>
#include <PimSettingsRows.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

TEST(PimSettingsRows, RefreshEveryOnlyWithEveryN) {
  PimSettings settings;
  SettingRow rows[kMaxSettingRows];
  ASSERT_EQ(settingRows(SettingsPage::Main, settings, rows), 5u);
  EXPECT_EQ(rows[0], SettingRow::Density);
  EXPECT_EQ(rows[2], SettingRow::Templates);
  EXPECT_EQ(rows[3], SettingRow::Today);
  EXPECT_EQ(rows[4], SettingRow::Weather);
  settings.appearance.fullRefresh = FullRefresh::EveryNChanges;
  ASSERT_EQ(settingRows(SettingsPage::Main, settings, rows), 6u);
  EXPECT_EQ(rows[2], SettingRow::RefreshEvery);
  EXPECT_EQ(settingRows(SettingsPage::Buttons, settings, rows), 6u);
  EXPECT_EQ(rows[5], SettingRow::RightHold);
  ASSERT_EQ(settingRows(SettingsPage::Typing, settings, rows), 4u);
  EXPECT_EQ(rows[0], SettingRow::WordList);
  EXPECT_EQ(rows[3], SettingRow::LearnedWords);
  ASSERT_EQ(settingRows(SettingsPage::Today, settings, rows), 2u);
  EXPECT_EQ(rows[0], SettingRow::TodayWidgets);
  EXPECT_EQ(rows[1], SettingRow::TodayTimeline);
  ASSERT_EQ(settingRows(SettingsPage::TodayTimeline, settings, rows), 9u);
  EXPECT_EQ(rows[0], SettingRow::ShowPastEvents);
  EXPECT_EQ(rows[8], SettingRow::DaysAhead);
  // Widgets: shown ones first, in their order.
  showWidget(settings.home.widgets, WidgetKind::QuickNote, true);
  moveWidget(settings.home.widgets, WidgetKind::QuickNote, -1);
  ASSERT_EQ(settingRows(SettingsPage::TodayWidgets, settings, rows), 8u);
  EXPECT_EQ(rows[0], SettingRow::WidgetDate);
  EXPECT_EQ(rows[3], SettingRow::WidgetQuickNote);
  EXPECT_EQ(rows[4], SettingRow::WidgetDueTasks);
  EXPECT_EQ(rows[5], SettingRow::WidgetRecentNotes);
  EXPECT_TRUE(isWidgetRow(rows[7]));
  EXPECT_EQ(widgetOfRow(rows[7]), WidgetKind::Birthdays);
}

// The Today page's timeline rows change area 3's filters and reach.
TEST(PimSettingsRows, TimelineRows) {
  PimSettings settings;
  EXPECT_EQ(settingChoice(SettingRow::ShowNotes, settings), 0);
  EXPECT_EQ(applySettingChoice(SettingRow::ShowNotes, 1, settings), kAreaHome);
  EXPECT_FALSE(settings.home.timeline.notes);
  EXPECT_TRUE(settings.home.timeline.pastEvents);
  EXPECT_EQ(settingChoice(SettingRow::ShowNotes, settings), 1);
  EXPECT_EQ(settingChoice(SettingRow::DaysBack, settings), 3);   // 30
  EXPECT_EQ(settingChoice(SettingRow::DaysAhead, settings), 5);  // 90
  EXPECT_EQ(applySettingChoice(SettingRow::DaysAhead, 7, settings), kAreaHome);
  EXPECT_EQ(settings.home.timeline.daysAhead, 365);
  settings.home.timeline.daysBack = 100;  // not a choice: the nearest
  EXPECT_EQ(settingChoice(SettingRow::DaysBack, settings), 5);
  EXPECT_EQ(settingChoiceCount(SettingRow::Today), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::Weather), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::TodayWidgets), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::WidgetSchedule), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::TimelineNotebooks), 0);
}

TEST(PimSettingsRows, ChoicesRoundTrip) {
  const SettingRow choosable[] = {SettingRow::HomeScreen,      SettingRow::Density,        SettingRow::FullRefresh,
                                  SettingRow::RefreshEvery,    SettingRow::FirstWeekday,   SettingRow::DateOrder,
                                  SettingRow::HomeTap,         SettingRow::RightHold,      SettingRow::AutoCapitalise,
                                  SettingRow::DoubleSpaceStop, SettingRow::ShowPastEvents, SettingRow::ShowBirthdays,
                                  SettingRow::DaysBack,        SettingRow::DaysAhead};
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
