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
  EXPECT_EQ(rows[2], SettingRow::HighlightNotes);
  EXPECT_EQ(rows[3], SettingRow::HighlightNotebook);
  EXPECT_EQ(rows[4], SettingRow::Today);
  EXPECT_EQ(rows[5], SettingRow::Calendar);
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
  ASSERT_EQ(settingRows(SettingsPage::Today, settings, rows), 1u);  // no Widgets: the Agenda has none
  EXPECT_EQ(rows[0], SettingRow::TodayTimeline);
  ASSERT_EQ(settingRows(SettingsPage::TodayTimeline, settings, rows), 11u);
  EXPECT_EQ(rows[0], SettingRow::ShowPastEvents);
  EXPECT_EQ(rows[6], SettingRow::TimelineNotebooks);
  EXPECT_EQ(rows[7], SettingRow::AgendaCategories);
  EXPECT_EQ(rows[9], SettingRow::DaysAhead);
  EXPECT_EQ(rows[10], SettingRow::ShowWeather);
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
  const SettingRow choosable[] = {SettingRow::Density,        SettingRow::FullRefresh,    SettingRow::RefreshEvery,
                                  SettingRow::FirstWeekday,   SettingRow::DateOrder,      SettingRow::HomeTap,
                                  SettingRow::RightHold,      SettingRow::AutoCapitalise, SettingRow::DoubleSpaceStop,
                                  SettingRow::ShowPastEvents, SettingRow::ShowBirthdays,  SettingRow::DaysBack,
                                  SettingRow::DaysAhead,      SettingRow::CalendarMonth};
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
  EXPECT_EQ(applySettingChoice(SettingRow::LeftHold, 7, settings), kAreaNavigation);
  EXPECT_EQ(buttonAction(settings.navigation, PimButton::Left, Press::Hold), ButtonAction::QuickNote);
  EXPECT_EQ(settings.appearance.density, Density::Large);
  EXPECT_EQ(applySettingChoice(SettingRow::AutoCapitalise, 1, settings), kAreaSecurity);
  EXPECT_FALSE(settings.typing.autoCapitalise);
}

// Spec pim-navigation "Default button actions": Home tap is the Launcher,
// Home hold is Today.
TEST(PimSettingsRows, HomeButtonDefaults) {
  const PimSettings settings;
  EXPECT_EQ(settingChoice(SettingRow::HomeTap, settings), static_cast<uint8_t>(ButtonAction::Launcher));
  EXPECT_EQ(settingChoice(SettingRow::HomeHold, settings), static_cast<uint8_t>(ButtonAction::Today));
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
    applySettingChoice(SettingRow::LeftHold, static_cast<uint8_t>(ButtonAction::QuickNote), settings);
    applySettingChoice(SettingRow::DateOrder, 2, settings);
    ASSERT_TRUE(saveNavigation(s.store, settings.navigation));
    ASSERT_TRUE(saveAppearance(s.store, settings.appearance));
  }
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_EQ(loaded.appearance.dateOrder, DateOrder::YearMonthDay);
  EXPECT_EQ(buttonAction(loaded.navigation, PimButton::Left, Press::Hold), ButtonAction::QuickNote);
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
