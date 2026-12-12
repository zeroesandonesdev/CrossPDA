#include <PimButtons.h>
#include <PimSettingsRows.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

TEST(PimSettingsRows, RefreshEveryOnlyWithEveryN) {
  PimSettings settings;
  SettingRow rows[kMaxSettingRows];
  ASSERT_EQ(settingRows(SettingsPage::Main, settings, rows), 8u);
  EXPECT_EQ(rows[0], SettingRow::Density);
  EXPECT_EQ(rows[2], SettingRow::Templates);
  EXPECT_EQ(rows[3], SettingRow::HighlightNotes);
  EXPECT_EQ(rows[4], SettingRow::HighlightNotebook);
  EXPECT_EQ(rows[5], SettingRow::Today);
  EXPECT_EQ(rows[6], SettingRow::Weather);
  EXPECT_EQ(rows[7], SettingRow::Security);
  settings.appearance.fullRefresh = FullRefresh::EveryNChanges;
  ASSERT_EQ(settingRows(SettingsPage::Main, settings, rows), 9u);
  EXPECT_EQ(rows[2], SettingRow::RefreshEvery);
  EXPECT_EQ(settingRows(SettingsPage::Buttons, settings, rows), 6u);
  EXPECT_EQ(rows[5], SettingRow::RightHold);
  ASSERT_EQ(settingRows(SettingsPage::Typing, settings, rows), 4u);
  EXPECT_EQ(rows[0], SettingRow::WordList);
  EXPECT_EQ(rows[3], SettingRow::LearnedWords);
  ASSERT_EQ(settingRows(SettingsPage::Today, settings, rows), 2u);
  EXPECT_EQ(rows[0], SettingRow::TodayWidgets);
  EXPECT_EQ(rows[1], SettingRow::TodayTimeline);
  ASSERT_EQ(settingRows(SettingsPage::TodayTimeline, settings, rows), 10u);
  EXPECT_EQ(rows[0], SettingRow::ShowPastEvents);
  EXPECT_EQ(rows[8], SettingRow::DaysAhead);
  EXPECT_EQ(rows[9], SettingRow::ShowWeather);
  // Private records: a row only with a PIN (with none they are always shown).
  // The wake lock too: it applies only with a PIN.
  ASSERT_EQ(settingRows(SettingsPage::Security, settings, rows), 3u);
  EXPECT_EQ(rows[0], SettingRow::Pin);
  EXPECT_EQ(rows[1], SettingRow::OwnerInfo);
  EXPECT_EQ(rows[2], SettingRow::SdNote);
  settings.typing.pin.iterations = 1;
  ASSERT_EQ(settingRows(SettingsPage::Security, settings, rows), 5u);
  EXPECT_EQ(rows[1], SettingRow::PrivateRecords);
  EXPECT_EQ(rows[2], SettingRow::WakeLock);
  EXPECT_EQ(rows[3], SettingRow::OwnerInfo);
  settings.typing.pin = PinHash{};
  ASSERT_EQ(settingRows(SettingsPage::Weather, settings, rows), 7u);
  EXPECT_EQ(rows[0], SettingRow::WeatherPlaces);
  EXPECT_EQ(rows[6], SettingRow::WeatherWind);
  // Widgets: shown ones first, in their order.
  showWidget(settings.home.widgets, WidgetKind::QuickNote, true);
  moveWidget(settings.home.widgets, WidgetKind::QuickNote, -1);
  ASSERT_EQ(settingRows(SettingsPage::TodayWidgets, settings, rows), 9u);
  EXPECT_EQ(rows[0], SettingRow::WidgetDate);
  EXPECT_EQ(rows[3], SettingRow::WidgetQuickNote);
  EXPECT_EQ(rows[4], SettingRow::WidgetDueTasks);
  EXPECT_EQ(rows[5], SettingRow::WidgetRecentNotes);
  EXPECT_TRUE(isWidgetRow(rows[7]));
  EXPECT_EQ(widgetOfRow(rows[7]), WidgetKind::Birthdays);
  EXPECT_EQ(widgetOfRow(rows[8]), WidgetKind::Weather);
  EXPECT_EQ(rowOfWidget(WidgetKind::Weather), SettingRow::WidgetWeather);
}

// The Weather page's rows change area 5; the timeline's weather row area 3.
TEST(PimSettingsRows, WeatherRows) {
  PimSettings settings;
  EXPECT_EQ(settingChoice(SettingRow::ShowWeather, settings), 0);
  EXPECT_EQ(applySettingChoice(SettingRow::ShowWeather, 1, settings), kAreaHome);
  EXPECT_FALSE(settings.home.timeline.weatherHeaders);
  EXPECT_EQ(settingChoiceCount(SettingRow::WeatherPlaces), 0);
  // Source: On (this device) or Off; On keeps a hub source.
  EXPECT_EQ(settingChoice(SettingRow::WeatherSource, settings), 0);
  EXPECT_EQ(applySettingChoice(SettingRow::WeatherSource, 1, settings), kAreaWeather);
  EXPECT_EQ(settings.weather.source, WeatherSource::Off);
  applySettingChoice(SettingRow::WeatherSource, 0, settings);
  EXPECT_EQ(settings.weather.source, WeatherSource::Device);
  settings.weather.source = WeatherSource::Hub;
  EXPECT_EQ(settingChoice(SettingRow::WeatherSource, settings), 0);
  applySettingChoice(SettingRow::WeatherSource, 0, settings);
  EXPECT_EQ(settings.weather.source, WeatherSource::Hub);
  // Ages and thresholds: the nearest choice is shown.
  EXPECT_EQ(kWeatherStaleChoices[settingChoice(SettingRow::WeatherStale, settings)], 3);
  EXPECT_EQ(applySettingChoice(SettingRow::WeatherStale, kWeatherStaleChoiceCount - 1, settings), kAreaWeather);
  EXPECT_EQ(settings.weather.staleHours, kMaxStaleHours);
  EXPECT_EQ(kWeatherPercentChoices[settingChoice(SettingRow::WeatherWarn, settings)], 50);
  applySettingChoice(SettingRow::WeatherWarn, 6, settings);
  EXPECT_EQ(settings.weather.warnThreshold, 80);
  EXPECT_EQ(settings.weather.wetThreshold, 50);
  applySettingChoice(SettingRow::WeatherWet, 0, settings);
  EXPECT_EQ(settings.weather.wetThreshold, 20);
  settings.weather.warnThreshold = 63;
  EXPECT_EQ(kWeatherPercentChoices[settingChoice(SettingRow::WeatherWarn, settings)], 60);
  // Units, °C and mph first.
  EXPECT_EQ(settingChoice(SettingRow::WeatherTemperature, settings), 0);
  EXPECT_EQ(settingChoice(SettingRow::WeatherWind, settings), 0);
  applySettingChoice(SettingRow::WeatherTemperature, 1, settings);
  applySettingChoice(SettingRow::WeatherWind, 2, settings);
  EXPECT_EQ(settings.weather.temperature, TemperatureUnit::Fahrenheit);
  EXPECT_EQ(settings.weather.wind, WindUnit::MetresPerSecond);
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

// Lock on wake: Off, every wake, then the minutes; a saved value not in
// the list shows the nearest.
TEST(PimSettingsRows, WakeLockRow) {
  PimSettings settings;
  EXPECT_EQ(settingChoiceCount(SettingRow::WakeLock), kWakeLockChoiceCount);
  EXPECT_EQ(settingChoiceCount(SettingRow::OwnerInfo), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::SdNote), 0);
  EXPECT_EQ(settingChoice(SettingRow::WakeLock, settings), 0);
  EXPECT_EQ(applySettingChoice(SettingRow::WakeLock, 1, settings), kAreaSecurity);
  EXPECT_EQ(settings.typing.wakeLock, WakeLock::EveryWake);
  EXPECT_EQ(settingChoice(SettingRow::WakeLock, settings), 1);
  applySettingChoice(SettingRow::WakeLock, 4, settings);
  EXPECT_EQ(settings.typing.wakeLock, WakeLock::AfterMinutes);
  EXPECT_EQ(settings.typing.lockMinutes, 15);
  EXPECT_EQ(settingChoice(SettingRow::WakeLock, settings), 4);
  settings.typing.lockMinutes = 50;
  EXPECT_EQ(kLockMinuteChoices[settingChoice(SettingRow::WakeLock, settings) - 2], 60);
  applySettingChoice(SettingRow::WakeLock, 0, settings);
  EXPECT_EQ(settings.typing.wakeLock, WakeLock::Off);
  EXPECT_EQ(settings.typing.lockMinutes, 50);  // kept for the next time
}

// Spec reader-to-notes "One note per book, or one per highlight": one per book by default.
TEST(PimSettingsRows, HighlightNotes) {
  PimSettings settings;
  EXPECT_EQ(settingChoiceCount(SettingRow::HighlightNotes), 2);
  EXPECT_EQ(settingChoiceCount(SettingRow::HighlightNotebook), 0);
  EXPECT_EQ(settingChoice(SettingRow::HighlightNotes, settings), 0);
  EXPECT_EQ(applySettingChoice(SettingRow::HighlightNotes, 1, settings), kAreaItems);
  EXPECT_FALSE(settings.items.highlightPerBook);
  EXPECT_EQ(settingChoice(SettingRow::HighlightNotes, settings), 1);
}

// The reading strip page (spec pim-appearance "Status strip while reading").
TEST(PimSettingsRows, ReadingStripPage) {
  PimSettings settings;
  SettingRow rows[kMaxSettingRows];
  const size_t count = settingRows(SettingsPage::ReadingStrip, settings, rows);
  ASSERT_EQ(count, 5u);
  EXPECT_EQ(rows[0], SettingRow::ReadingStripShown);
  EXPECT_EQ(rows[1], SettingRow::StripDate);
  EXPECT_EQ(rows[4], SettingRow::StripMarks);
  EXPECT_EQ(settingChoiceCount(SettingRow::ReadingStrip), 0);       // opens the page
  EXPECT_EQ(settingChoice(SettingRow::ReadingStrip, settings), 0);  // On
  EXPECT_EQ(settingChoice(SettingRow::StripMarks, settings), 1);    // marks off by default
}

TEST(PimSettingsRows, ReadingStripOffKeepsItems) {
  PimSettings settings;
  EXPECT_EQ(applySettingChoice(SettingRow::StripDate, 1, settings), kAreaAppearance);
  EXPECT_EQ(applySettingChoice(SettingRow::ReadingStripShown, 1, settings), kAreaAppearance);
  EXPECT_FALSE(readingStripShown(settings.appearance.readingStrip));
  EXPECT_EQ(settingChoice(SettingRow::ReadingStrip, settings), 1);
  applySettingChoice(SettingRow::ReadingStripShown, 0, settings);
  EXPECT_TRUE(readingStripShown(settings.appearance.readingStrip));
  EXPECT_EQ(settings.appearance.readingStrip, kStripTime | kStripBattery);  // the choice kept
}

TEST(PimSettingsRows, ReadingStripTimeOnly) {
  PimSettings settings;
  applySettingChoice(SettingRow::StripDate, 1, settings);
  applySettingChoice(SettingRow::StripBattery, 1, settings);
  EXPECT_EQ(settings.appearance.readingStrip, kStripTime);
  EXPECT_EQ(settingChoice(SettingRow::StripTime, settings), 0);
  EXPECT_EQ(settingChoice(SettingRow::StripDate, settings), 1);
}

TEST(PimSettingsRows, ReadingStripOnWithNothingChosenShowsDefault) {
  PimSettings settings;
  for (const SettingRow row :
       {SettingRow::StripDate, SettingRow::StripTime, SettingRow::StripBattery, SettingRow::StripMarks}) {
    applySettingChoice(row, 1, settings);
  }
  EXPECT_FALSE(readingStripShown(settings.appearance.readingStrip));
  applySettingChoice(SettingRow::ReadingStripShown, 0, settings);
  EXPECT_EQ(settings.appearance.readingStrip, kReadingStripDefault);
}

TEST(PimSettingsRows, ReadingStripShownWithNoItemsIsOff) {
  PimSettings settings;
  settings.appearance.readingStrip = 0;
  EXPECT_EQ(settingChoice(SettingRow::ReadingStripShown, settings), 1);
}

TEST(PimSettingsRows, ReadingStripItemWhileHiddenStaysHidden) {
  PimSettings settings;
  applySettingChoice(SettingRow::ReadingStripShown, 1, settings);
  applySettingChoice(SettingRow::StripMarks, 0, settings);
  EXPECT_EQ(settings.appearance.readingStrip, kReadingStripDefault | kStripMarks | kStripHidden);
  applySettingChoice(SettingRow::StripTime, 1, settings);
  EXPECT_NE(settings.appearance.readingStrip & kStripHidden, 0);
}

TEST(PimSettingsRows, ReadingStripItemsSaveAppearance) {
  for (const SettingRow row : {SettingRow::ReadingStripShown, SettingRow::StripDate, SettingRow::StripTime,
                               SettingRow::StripBattery, SettingRow::StripMarks}) {
    PimSettings settings;
    EXPECT_EQ(applySettingChoice(row, 0, settings), kAreaAppearance);
    EXPECT_EQ(applySettingChoice(row, 1, settings), kAreaAppearance);
  }
}
