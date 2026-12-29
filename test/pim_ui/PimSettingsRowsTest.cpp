#include <PimButtons.h>
#include <PimSettingsRows.h>
#include <gtest/gtest.h>

#include <algorithm>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

TEST(PimSettingsRows, RefreshEveryOnlyWithEveryN) {
  PimSettings settings;
  SettingRow rows[kMaxSettingRows];
  // Design D40: Weather and Security are Settings sections of their own.
  ASSERT_EQ(settingRows(SettingsPage::Main, settings, rows), 10u);
  EXPECT_EQ(rows[0], SettingRow::Density);
  EXPECT_EQ(rows[2], SettingRow::HighlightNotes);
  EXPECT_EQ(rows[3], SettingRow::HighlightNotebook);
  EXPECT_EQ(rows[4], SettingRow::AgendaView);
  EXPECT_EQ(rows[5], SettingRow::Calendar);
  EXPECT_EQ(rows[6], SettingRow::Launcher);
  EXPECT_EQ(rows[7], SettingRow::AlarmFlash);  // spec pim-clock
  EXPECT_EQ(rows[8], SettingRow::Import);      // specs pim-import, pim-export
  EXPECT_EQ(rows[9], SettingRow::Export);
  // No frontlight: no flash row.
  setFrontlightPresent(false);
  ASSERT_EQ(settingRows(SettingsPage::Main, settings, rows), 9u);
  EXPECT_EQ(rows[7], SettingRow::Import);
  setFrontlightPresent(true);
  settings.appearance.fullRefresh = FullRefresh::EveryNChanges;
  ASSERT_EQ(settingRows(SettingsPage::Main, settings, rows), 11u);
  EXPECT_EQ(rows[2], SettingRow::RefreshEvery);
  // Flash light for alarms: On, Off (default), saved in the clock area.
  EXPECT_EQ(settingChoiceCount(SettingRow::AlarmFlash), 2);
  EXPECT_EQ(settingChoice(SettingRow::AlarmFlash, settings), 1);
  EXPECT_EQ(applySettingChoice(SettingRow::AlarmFlash, 0, settings), kAreaClock);
  EXPECT_TRUE(settings.clock.flashLight);
  EXPECT_EQ(settingChoice(SettingRow::AlarmFlash, settings), 0);
  settings.clock.flashLight = false;
  // Home tap, double tap, hold, then Left and Right.
  ASSERT_EQ(settingRows(SettingsPage::Buttons, settings, rows), 7u);
  EXPECT_EQ(rows[0], SettingRow::HomeTap);
  EXPECT_EQ(rows[1], SettingRow::HomeDouble);
  EXPECT_EQ(rows[2], SettingRow::HomeHold);
  EXPECT_EQ(rows[6], SettingRow::RightHold);
  ASSERT_EQ(settingRows(SettingsPage::Typing, settings, rows), 4u);
  EXPECT_EQ(rows[0], SettingRow::WordList);
  EXPECT_EQ(rows[3], SettingRow::LearnedWords);
  // The Agenda view: D40's fixed list, then Categories after Notebooks (D41).
  ASSERT_EQ(settingRows(SettingsPage::AgendaView, settings, rows), 9u);
  EXPECT_EQ(rows[0], SettingRow::DaysBack);
  EXPECT_EQ(rows[1], SettingRow::DaysAhead);
  EXPECT_EQ(rows[2], SettingRow::AgendaTasks);
  EXPECT_EQ(rows[3], SettingRow::ShowNotes);
  EXPECT_EQ(rows[4], SettingRow::ShowBirthdays);
  EXPECT_EQ(rows[5], SettingRow::TimelineNotebooks);
  EXPECT_EQ(rows[6], SettingRow::AgendaCategories);
  EXPECT_EQ(rows[7], SettingRow::ShowWeather);
  EXPECT_EQ(rows[8], SettingRow::WeatherAhead);
  // Fixed: turning a row off moves nothing.
  settings.home.timeline.birthdays = false;
  SettingRow again[kMaxSettingRows];
  ASSERT_EQ(settingRows(SettingsPage::AgendaView, settings, again), 9u);
  EXPECT_TRUE(std::equal(rows, rows + 9, again));
  settings.home.timeline.birthdays = true;
  EXPECT_EQ(settingChoiceCount(SettingRow::AgendaCategories), 0u);  // opens the Categories page
  ASSERT_EQ(settingRows(SettingsPage::AgendaCategories, settings, rows), 4u);
  for (uint8_t kind = 0; kind < kAgendaKinds; ++kind) {
    EXPECT_TRUE(isCategoriesRow(rows[kind]));
    EXPECT_EQ(kindOfRow(rows[kind]), static_cast<AgendaKind>(kind));
    EXPECT_EQ(rowOfKind(static_cast<AgendaKind>(kind)), rows[kind]);
    EXPECT_EQ(settingChoiceCount(rows[kind]), 0u);
  }
  EXPECT_EQ(rows[3], SettingRow::CategoriesContacts);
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
}

// The Weather page's rows change area 5; the timeline's weather row area 3.
TEST(PimSettingsRows, WeatherRows) {
  PimSettings settings;
  EXPECT_EQ(settingChoice(SettingRow::ShowWeather, settings), 0);
  EXPECT_EQ(applySettingChoice(SettingRow::ShowWeather, 1, settings), kAreaHome);
  EXPECT_FALSE(settings.home.timeline.weatherHeaders);
  // The Agenda's weather line: 3 hours ahead unless chosen (owner 2026-12-18).
  EXPECT_EQ(settings.home.timeline.weatherAheadHours, 3);
  EXPECT_EQ(settingChoiceCount(SettingRow::WeatherAhead), kWeatherAheadChoiceCount);
  EXPECT_EQ(kWeatherAheadChoices[settingChoice(SettingRow::WeatherAhead, settings)], 3);
  EXPECT_EQ(applySettingChoice(SettingRow::WeatherAhead, 0, settings), kAreaHome);
  EXPECT_EQ(settings.home.timeline.weatherAheadHours, 0);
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

// The Agenda view's rows change area 3's filters and reach.
TEST(PimSettingsRows, AgendaViewRows) {
  PimSettings settings;
  EXPECT_EQ(settingChoice(SettingRow::ShowNotes, settings), 0);
  EXPECT_EQ(applySettingChoice(SettingRow::ShowNotes, 1, settings), kAreaHome);
  EXPECT_FALSE(settings.home.timeline.notes);
  EXPECT_EQ(settingChoice(SettingRow::ShowNotes, settings), 1);
  // Past and Future events: None, then 1-7 days; 7 by default.
  EXPECT_EQ(settingChoiceCount(SettingRow::DaysBack), 8);
  EXPECT_EQ(settingChoice(SettingRow::DaysBack, settings), 7);
  EXPECT_EQ(settingChoice(SettingRow::DaysAhead, settings), 7);
  EXPECT_EQ(applySettingChoice(SettingRow::DaysAhead, 0, settings), kAreaHome);
  EXPECT_EQ(settings.home.timeline.daysAhead, 0);
  EXPECT_EQ(applySettingChoice(SettingRow::DaysBack, 3, settings), kAreaHome);
  EXPECT_EQ(settings.home.timeline.daysBack, 3);
  settings.home.timeline.daysBack = 30;  // older firmware's choice: the nearest
  EXPECT_EQ(settingChoice(SettingRow::DaysBack, settings), 7);
  // Tasks: All, Completed only, Due only.
  EXPECT_EQ(settingChoiceCount(SettingRow::AgendaTasks), 3);
  EXPECT_EQ(settingChoice(SettingRow::AgendaTasks, settings), 0);
  EXPECT_EQ(applySettingChoice(SettingRow::AgendaTasks, 1, settings), kAreaHome);
  EXPECT_TRUE(settings.home.timeline.completedTasks);
  EXPECT_FALSE(settings.home.timeline.dueTasks);
  applySettingChoice(SettingRow::AgendaTasks, 2, settings);
  EXPECT_FALSE(settings.home.timeline.completedTasks);
  EXPECT_TRUE(settings.home.timeline.dueTasks);
  EXPECT_EQ(settingChoice(SettingRow::AgendaTasks, settings), 2);
  applySettingChoice(SettingRow::AgendaTasks, 0, settings);
  EXPECT_TRUE(settings.home.timeline.completedTasks && settings.home.timeline.dueTasks);
  EXPECT_EQ(settingChoiceCount(SettingRow::AgendaView), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::TimelineNotebooks), 0);
}

// Design D40's button lists: each row offers its button's list.
TEST(PimSettingsRows, ButtonRowsOfferTheirLists) {
  PimSettings settings;
  EXPECT_EQ(settingChoiceCount(SettingRow::HomeTap), 7);
  EXPECT_EQ(settingChoiceCount(SettingRow::HomeDouble), 7);
  EXPECT_EQ(settingChoiceCount(SettingRow::HomeHold), 7);
  EXPECT_EQ(settingChoiceCount(SettingRow::LeftTap), 15);  // Sync added (hub-sync 7.2)
  EXPECT_EQ(settingChoiceCount(SettingRow::RightHold), 15);
  EXPECT_EQ(buttonOfRow(SettingRow::HomeDouble), PimButton::Home);
  EXPECT_EQ(pressOfRow(SettingRow::HomeDouble), Press::Double);
  EXPECT_EQ(buttonOfRow(SettingRow::RightHold), PimButton::Right);
  EXPECT_EQ(pressOfRow(SettingRow::RightHold), Press::Hold);
  // Home double tap is None (the list's last) until chosen.
  EXPECT_EQ(settingChoice(SettingRow::HomeDouble, settings), 6);
  EXPECT_EQ(applySettingChoice(SettingRow::HomeDouble, 4, settings), kAreaNavigation);  // Toggle frontlight
  EXPECT_EQ(buttonAction(settings.navigation, PimButton::Home, Press::Double), ButtonAction::ToggleFrontlight);
  EXPECT_EQ(settingChoice(SettingRow::HomeDouble, settings), 4);
}

TEST(PimSettingsRows, ChoicesRoundTrip) {
  const SettingRow choosable[] = {SettingRow::Density,      SettingRow::FullRefresh,    SettingRow::RefreshEvery,
                                  SettingRow::FirstWeekday, SettingRow::DateOrder,      SettingRow::HomeTap,
                                  SettingRow::RightHold,    SettingRow::AutoCapitalise, SettingRow::DoubleSpaceStop,
                                  SettingRow::HomeDouble,   SettingRow::ShowBirthdays,  SettingRow::DaysBack,
                                  SettingRow::DaysAhead,    SettingRow::AgendaTasks,    SettingRow::CalendarMonth};
  for (const SettingRow row : choosable) {
    for (uint8_t i = 0; i < settingChoiceCount(row); ++i) {
      PimSettings settings;
      applySettingChoice(row, i, settings);
      EXPECT_EQ(settingChoice(row, settings), i) << static_cast<int>(row);
    }
  }
  EXPECT_EQ(settingChoiceCount(SettingRow::Buttons), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::Typing), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::WordList), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::LearnedWords), 0);
}

TEST(PimSettingsRows, Areas) {
  PimSettings settings;
  EXPECT_EQ(applySettingChoice(SettingRow::Density, 2, settings), kAreaAppearance);
  EXPECT_EQ(applySettingChoice(SettingRow::LeftHold, 8, settings), kAreaNavigation);  // the list's New note
  EXPECT_EQ(buttonAction(settings.navigation, PimButton::Left, Press::Hold), ButtonAction::NewNote);
  EXPECT_EQ(settings.appearance.density, Density::Large);
  EXPECT_EQ(applySettingChoice(SettingRow::AutoCapitalise, 1, settings), kAreaSecurity);
  EXPECT_FALSE(settings.typing.autoCapitalise);
}

// Spec pim-navigation "Default button actions": Home tap is the Launcher,
// Home hold is the Agenda (the first two of Home's list).
TEST(PimSettingsRows, HomeButtonDefaults) {
  const PimSettings settings;
  EXPECT_EQ(settingChoice(SettingRow::HomeTap, settings), 0);
  EXPECT_EQ(settingChoice(SettingRow::HomeHold, settings), 1);
}

TEST(PimSettingsRows, RefreshEveryNearest) {
  PimSettings settings;
  settings.appearance.refreshEveryN = 27;  // set by older firmware or sync
  EXPECT_EQ(kRefreshEveryChoices[settingChoice(SettingRow::RefreshEvery, settings)], 30);
}

// Spec pim-navigation "Remapping": choices persist.
TEST(PimSettingsRows, ChoicesSurviveRestart) {
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    PimSettings settings = loadSettings(s.store);
    applySettingChoice(SettingRow::LeftHold, 11, settings);  // the list's Calculator
    applySettingChoice(SettingRow::DateOrder, 2, settings);
    ASSERT_TRUE(saveNavigation(s.store, settings.navigation));
    ASSERT_TRUE(saveAppearance(s.store, settings.appearance));
  }
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_EQ(loaded.appearance.dateOrder, DateOrder::YearMonthDay);
  EXPECT_EQ(buttonAction(loaded.navigation, PimButton::Left, Press::Hold), ButtonAction::Calculator);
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

// Spec reader-to-notes "Highlights to Notebook": Off by default, then one
// note per book or one per highlight.
TEST(PimSettingsRows, HighlightNotes) {
  PimSettings settings;
  EXPECT_EQ(settingChoiceCount(SettingRow::HighlightNotes), 3);
  EXPECT_EQ(settingChoiceCount(SettingRow::HighlightNotebook), 0);
  EXPECT_EQ(settingChoice(SettingRow::HighlightNotes, settings), 0);
  EXPECT_FALSE(settings.items.highlightsToNotebook);
  EXPECT_FALSE(settingRowEnabled(SettingRow::HighlightNotebook, settings));  // greyed while Off
  EXPECT_TRUE(settingRowEnabled(SettingRow::HighlightNotes, settings));
  EXPECT_EQ(applySettingChoice(SettingRow::HighlightNotes, 1, settings), kAreaItems);
  EXPECT_TRUE(settingRowEnabled(SettingRow::HighlightNotebook, settings));
  EXPECT_TRUE(settings.items.highlightsToNotebook);
  EXPECT_TRUE(settings.items.highlightPerBook);
  EXPECT_EQ(settingChoice(SettingRow::HighlightNotes, settings), 1);
  EXPECT_EQ(applySettingChoice(SettingRow::HighlightNotes, 2, settings), kAreaItems);
  EXPECT_FALSE(settings.items.highlightPerBook);
  EXPECT_EQ(settingChoice(SettingRow::HighlightNotes, settings), 2);
  EXPECT_EQ(applySettingChoice(SettingRow::HighlightNotes, 0, settings), kAreaItems);
  EXPECT_FALSE(settings.items.highlightsToNotebook);
  EXPECT_FALSE(settings.items.highlightPerBook);  // kept for when it is turned on again
  EXPECT_EQ(settingChoice(SettingRow::HighlightNotes, settings), 0);
}

// The reader's status bar position (spec pim-appearance "One status bar while reading").
TEST(PimSettingsRows, ReadingBarPosition) {
  PimSettings settings;
  EXPECT_EQ(settingChoiceCount(SettingRow::ReadingBarPosition), 2);
  EXPECT_EQ(settingChoice(SettingRow::ReadingBarPosition, settings), 0);  // Bottom
  EXPECT_EQ(applySettingChoice(SettingRow::ReadingBarPosition, 1, settings), kAreaAppearance);
  EXPECT_TRUE(settings.appearance.readingBarTop);
  EXPECT_EQ(settingChoice(SettingRow::ReadingBarPosition, settings), 1);
  applySettingChoice(SettingRow::ReadingBarPosition, 0, settings);
  EXPECT_FALSE(settings.appearance.readingBarTop);
}

// The Calendar's options moved from its Show... menu (owner 2026-12-14):
// the day's hours, Month marks or titles, then a row per view, shown first
// in the view row's order.
TEST(PimSettingsRows, CalendarPage) {
  PimSettings settings;
  SettingRow rows[kMaxSettingRows];
  ASSERT_TRUE(showView(settings.calendar, 1, false));  // Week grid hidden
  ASSERT_TRUE(moveView(settings.calendar, 3, -1));     // Month before Boxes
  ASSERT_EQ(settingRows(SettingsPage::Calendar, settings, rows), 8u);
  EXPECT_EQ(rows[0], SettingRow::CalendarDayStarts);
  EXPECT_EQ(rows[1], SettingRow::CalendarDayEnds);
  EXPECT_EQ(rows[2], SettingRow::CalendarMonth);
  EXPECT_EQ(rows[3], SettingRow::CalendarViews);
  EXPECT_EQ(rows[4], SettingRow::CalendarViewDay);
  EXPECT_EQ(rows[5], SettingRow::CalendarViewMonth);
  EXPECT_EQ(rows[6], SettingRow::CalendarViewBoxes);
  EXPECT_EQ(rows[7], SettingRow::CalendarViewWeek);
  EXPECT_TRUE(isCalendarViewRow(rows[7]));
  EXPECT_FALSE(isCalendarViewRow(rows[3]));
  EXPECT_EQ(viewOfRow(rows[5]), 3);
  EXPECT_EQ(rowOfView(2), SettingRow::CalendarViewBoxes);
  EXPECT_EQ(settingChoiceCount(SettingRow::Calendar), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::CalendarViews), 0);
  EXPECT_EQ(settingChoiceCount(SettingRow::CalendarViewDay), 0);
}

TEST(PimSettingsRows, CalendarHours) {
  PimSettings settings;  // 08:00 to 18:00
  EXPECT_EQ(settingChoiceCount(SettingRow::CalendarDayStarts), 24);
  EXPECT_EQ(settingChoiceCount(SettingRow::CalendarDayEnds), 24);
  EXPECT_EQ(settingChoice(SettingRow::CalendarDayStarts, settings), 8);
  EXPECT_EQ(settingChoice(SettingRow::CalendarDayEnds, settings), 17);  // choice 0 is 01:00
  EXPECT_EQ(applySettingChoice(SettingRow::CalendarDayStarts, 6, settings), kAreaCalendar);
  EXPECT_EQ(settings.calendar.dayStartHour, 6);
  EXPECT_EQ(settings.calendar.dayEndHour, 18);
  // A start at or after the end takes the end an hour after it.
  applySettingChoice(SettingRow::CalendarDayStarts, 20, settings);
  EXPECT_EQ(settings.calendar.dayStartHour, 20);
  EXPECT_EQ(settings.calendar.dayEndHour, 21);
  // An end at or before the start takes the start an hour before it.
  EXPECT_EQ(applySettingChoice(SettingRow::CalendarDayEnds, 9, settings), kAreaCalendar);  // 10:00
  EXPECT_EQ(settings.calendar.dayEndHour, 10);
  EXPECT_EQ(settings.calendar.dayStartHour, 9);
  applySettingChoice(SettingRow::CalendarDayEnds, 23, settings);  // midnight
  EXPECT_EQ(settings.calendar.dayEndHour, 24);
  EXPECT_EQ(settings.calendar.dayStartHour, 9);
  applySettingChoice(SettingRow::CalendarDayStarts, 23, settings);
  EXPECT_EQ(settings.calendar.dayEndHour, 24);
  // A damaged end still gives a choice in range.
  settings.calendar.dayEndHour = 0;
  EXPECT_EQ(settingChoice(SettingRow::CalendarDayEnds, settings), 0);
  settings.calendar.dayEndHour = 200;
  EXPECT_EQ(settingChoice(SettingRow::CalendarDayEnds, settings), 23);
  EXPECT_EQ(applySettingChoice(SettingRow::CalendarMonth, 1, settings), kAreaCalendar);
  EXPECT_TRUE(settings.calendar.monthTitles);
}

// Organiser > Launcher lists every app in the Launcher's order, the hidden
// ones last (design D40); Sync, with no partner yet, not at all.
TEST(PimSettingsRows, LauncherRowsFollowTheOrder) {
  PimSettings settings;
  SettingRow rows[kMaxSettingRows];
  ASSERT_EQ(settingRows(SettingsPage::Launcher, settings, rows), kLauncherAppCount - 1u);
  EXPECT_EQ(rows[0], SettingRow::LauncherCalendar);
  EXPECT_EQ(rows[3], SettingRow::LauncherNotes);
  EXPECT_EQ(rows[4], SettingRow::LauncherProjects);
  EXPECT_EQ(rows[11], SettingRow::LauncherFiles);
  EXPECT_EQ(rows[12], SettingRow::LauncherNews);
  // pim-projects D11: thirteen rows: Settings > Launcher has two pages.
  EXPECT_EQ(settingPageCount(kLauncherAppCount - 1u), 2u);
  EXPECT_EQ(settingPageCount(kSettingRowsPerPage), 1u);
  EXPECT_EQ(settingPageCount(0), 1u);
  EXPECT_EQ(settingPageCount(13, 9), 2u);  // fewer rows fit in landscape
  EXPECT_EQ(settingPageCount(19, 9), 3u);
  ASSERT_TRUE(showApp(settings.navigation.launcher, LauncherApp::Calendar, false));
  ASSERT_TRUE(moveApp(settings.navigation.launcher, LauncherApp::Notes, -1));
  ASSERT_EQ(settingRows(SettingsPage::Launcher, settings, rows), kLauncherAppCount - 1u);
  EXPECT_EQ(rows[0], SettingRow::LauncherContacts);
  EXPECT_EQ(rows[1], SettingRow::LauncherNotes);
  EXPECT_EQ(rows[2], SettingRow::LauncherTasks);
  EXPECT_EQ(rows[3], SettingRow::LauncherProjects);
  EXPECT_EQ(rows[12], SettingRow::LauncherCalendar);
  for (uint8_t app = 0; app < kLauncherAppCount; ++app) {
    const auto launcherApp = static_cast<LauncherApp>(app);
    EXPECT_TRUE(isLauncherAppRow(rowOfApp(launcherApp)));
    EXPECT_EQ(appOfRow(rowOfApp(launcherApp)), launcherApp);
    EXPECT_EQ(settingChoiceCount(rowOfApp(launcherApp)), 0);
  }
  EXPECT_FALSE(isLauncherAppRow(SettingRow::Launcher));
}

TEST(PimSettingsRows, TheSyncPageShowsTheIntervalOnlyForBatterySyncs) {
  PimSettings settings;
  SettingRow rows[kMaxSettingRows];
  ASSERT_EQ(settingRows(SettingsPage::Sync, settings, rows), 1u);  // Off by default
  EXPECT_EQ(rows[0], SettingRow::AutoSync);
  EXPECT_EQ(settingChoice(SettingRow::AutoSync, settings), 0);
  EXPECT_EQ(applySettingChoice(SettingRow::AutoSync, 2, settings), kAreaSync);
  ASSERT_EQ(settingRows(SettingsPage::Sync, settings, rows), 2u);
  EXPECT_EQ(rows[1], SettingRow::SyncInterval);
  EXPECT_EQ(settingChoice(SettingRow::SyncInterval, settings), 1);  // 30 minutes
  EXPECT_EQ(applySettingChoice(SettingRow::SyncInterval, 2, settings), kAreaSync);
  EXPECT_EQ(settings.sync.intervalMinutes, 60);
  for (const uint8_t live : {1, 3}) {
    applySettingChoice(SettingRow::AutoSync, live, settings);
    EXPECT_EQ(settingRows(SettingsPage::Sync, settings, rows), 1u);  // live modes have no interval
  }
  EXPECT_EQ(settings.sync.intervalMinutes, 60);  // kept for later
}

TEST(PimSettingsRows, EveryAutomaticSyncModeButOffWarnsWhenChosen) {
  // Spec pim-sync "Warning before Always live": the mode stays until confirmed.
  EXPECT_TRUE(autoSyncChoiceWarns(0, 3));
  EXPECT_TRUE(autoSyncChoiceWarns(0, 1));
  EXPECT_TRUE(autoSyncChoiceWarns(1, 2));
  EXPECT_FALSE(autoSyncChoiceWarns(3, 0));  // turning it off costs nothing
  EXPECT_FALSE(autoSyncChoiceWarns(3, 3));  // already chosen
}
