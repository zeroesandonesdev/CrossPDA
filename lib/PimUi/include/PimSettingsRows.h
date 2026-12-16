#pragma once

// The rows of the organiser's settings and how a choice changes PimSettings.
// The Organiser, Organiser buttons and Typing pages list their rows here
// (the Organiser page's Weather row opens the Weather page);
// the Date order, First weekday, Typing and Organiser buttons
// rows are shown in Settings' General and Controls, Status bar position in Reader (design D37). The screens in
// src/activities/pim draw the rows and labels and save the area applySettingChoice() names.
#include <cstddef>
#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

// Today opens TodayWidgets and TodayTimeline.
enum class SettingsPage : uint8_t {
  Main,
  Buttons,
  Typing,
  Today,
  TodayWidgets,
  TodayTimeline,
  Weather,
  Security,
  Calendar,
  AgendaCategories,  // Timeline > Categories: a row per AgendaKind
};

enum class SettingRow : uint8_t {
  Density,
  FullRefresh,
  RefreshEvery,  // only shown with FullRefresh::EveryNChanges
  FirstWeekday,
  DateOrder,
  Buttons,  // opens the Buttons page ("Organiser buttons")
  Typing,   // opens the Typing page
  HomeTap,
  HomeHold,
  LeftTap,
  LeftHold,
  RightTap,
  RightHold,
  // The Typing page (spec pim-text-entry).
  WordList,         // choices are the list files on the card, so the screen offers them
  AutoCapitalise,   // On, Off
  DoubleSpaceStop,  // On, Off
  LearnedWords,     // opens the learned words list
  Today,            // opens the Today page
  // The Today page (spec pim-home, pim-timeline): its two sub-pages.
  TodayWidgets,
  TodayTimeline,
  // Today > Widgets: one row per widget, in WidgetKind order; each opens
  // its own choices (show or hide, move, its option).
  WidgetDate,
  WidgetReading,
  WidgetSchedule,
  WidgetDueTasks,
  WidgetRecentNotes,
  WidgetPinnedNotebooks,
  WidgetBirthdays,
  WidgetQuickNote,
  WidgetWeather,
  // Today > Timeline: the Agenda's settings until task 25.1.
  ShowPastEvents,  // On, Off; the Agenda filters (past/future events are ignored)
  ShowCompletedTasks,
  ShowNotes,
  ShowFutureEvents,
  ShowDueTasks,
  ShowBirthdays,
  TimelineNotebooks,  // opens the notebook picker
  DaysBack,           // kTimelineDayChoices
  DaysAhead,
  ShowWeather,  // On, Off: weather on the next 7 days' headers
  Weather,      // opens the Weather page
  // The Weather page (spec pim-weather, area 5).
  WeatherPlaces,       // opens the saved places; shows the default place
  WeatherSource,       // On (this device; the hub's sources are kept), Off
  WeatherStale,        // kWeatherStaleChoices
  WeatherWarn,         // kWeatherPercentChoices: rain warnings for outdoor events
  WeatherWet,          // kWeatherPercentChoices: a wet hour in the quick answers
  WeatherTemperature,  // °C, °F
  WeatherWind,         // mph, km/h, m/s
  Security,            // opens the Security page
  // The Security page (spec pim-security): the screen runs Pin, PrivateRecords and OwnerInfo.
  Pin,             // set, change or remove the PIN
  PrivateRecords,  // show (with the PIN) or hide private records; only with a PIN
  WakeLock,        // Off, every wake, then kLockMinuteChoices; only with a PIN
  OwnerInfo,       // the keyboard; shown on the sleep screen
  SdNote,          // says the SD card isn't encrypted; a note row that takes no taps
  // Highlights sent from the reader (spec reader-to-notes, area 9).
  HighlightNotes,     // One per book, One per highlight
  HighlightNotebook,  // opens the notebook picker; None = the default notebook
  // The reader's status bar position (spec pim-appearance, area 2 tag 7), in
  // Settings' Reader section.
  ReadingBarPosition,  // Bottom, Top
  // The Calendar page (owner 2026-12-14: the Calendar's Show... options).
  Calendar,           // opens the Calendar page
  CalendarDayStarts,  // kHourChoiceCount: 0-23; an end not after it moves to an hour after it
  CalendarDayEnds,    // kHourChoiceCount: 1-24 (24 = midnight); a start not before it moves to an hour before it
  CalendarMonth,      // Month view: Marks, Titles
  CalendarViews,      // the header above the view rows; takes no taps
  // A row per Calendar view, in CalendarViewId order; shown ones first, in
  // the view row's order. Each opens its choices (show or hide, move).
  CalendarViewDay,
  CalendarViewWeek,
  CalendarViewBoxes,
  CalendarViewMonth,
  // Timeline > Categories (owner, 2026-12-16): the screen shows "All" or
  // the ticked categories, and opens a ticked list of them.
  AgendaCategories,  // opens the Categories page
  CategoriesTasks,   // a row per AgendaKind, in its order
  CategoriesEvents,
  CategoriesNotes,
  CategoriesContacts,
};

constexpr size_t kMaxSettingRows = 11;
static_assert(static_cast<uint8_t>(SettingRow::WidgetWeather) - static_cast<uint8_t>(SettingRow::WidgetDate) + 1 ==
                  kWidgetKinds,
              "a widget row per widget");
// A widget row's widget, and back.
inline bool isWidgetRow(const SettingRow row) {
  return row >= SettingRow::WidgetDate && row <= SettingRow::WidgetWeather;
}
inline WidgetKind widgetOfRow(const SettingRow row) {
  return static_cast<WidgetKind>(static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::WidgetDate));
}
inline SettingRow rowOfWidget(const WidgetKind widget) {
  return static_cast<SettingRow>(static_cast<uint8_t>(SettingRow::WidgetDate) + static_cast<uint8_t>(widget));
}
static_assert(static_cast<uint8_t>(SettingRow::CalendarViewMonth) - static_cast<uint8_t>(SettingRow::CalendarViewDay) +
                      1 ==
                  CalendarSettings::kViews,
              "a view row per Calendar view");
// A Calendar view row's view id (CalendarViewId), and back.
inline bool isCalendarViewRow(const SettingRow row) {
  return row >= SettingRow::CalendarViewDay && row <= SettingRow::CalendarViewMonth;
}
inline uint8_t viewOfRow(const SettingRow row) {
  return static_cast<uint8_t>(static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::CalendarViewDay));
}
inline SettingRow rowOfView(const uint8_t view) {
  return static_cast<SettingRow>(static_cast<uint8_t>(SettingRow::CalendarViewDay) + view);
}
static_assert(static_cast<uint8_t>(SettingRow::CategoriesContacts) - static_cast<uint8_t>(SettingRow::CategoriesTasks) +
                      1 ==
                  kAgendaKinds,
              "a categories row per Agenda kind");
// A Categories row's kind, and back.
inline bool isCategoriesRow(const SettingRow row) {
  return row >= SettingRow::CategoriesTasks && row <= SettingRow::CategoriesContacts;
}
inline AgendaKind kindOfRow(const SettingRow row) {
  return static_cast<AgendaKind>(static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::CategoriesTasks));
}
inline SettingRow rowOfKind(const AgendaKind kind) {
  return static_cast<SettingRow>(static_cast<uint8_t>(SettingRow::CategoriesTasks) + static_cast<uint8_t>(kind));
}
// The day's hours: a start of 0-23 and an end of 1-24.
constexpr uint8_t kHourChoiceCount = 24;
// Choices for "refresh every N changes".
constexpr uint8_t kRefreshEveryChoices[] = {5, 10, 15, 20, 30, 50};
constexpr uint8_t kRefreshEveryChoiceCount = sizeof(kRefreshEveryChoices);
// Choices for the Agenda's days back and ahead; above 7 act as 7 until task 25.1.
constexpr uint16_t kTimelineDayChoices[] = {0, 7, 14, 30, 60, 90, 180, 365};
constexpr uint8_t kTimelineDayChoiceCount = sizeof(kTimelineDayChoices) / sizeof(kTimelineDayChoices[0]);
// Choices for how old a forecast may get (hours) and for the rain thresholds (%).
constexpr uint8_t kWeatherStaleChoices[] = {1, 2, 3, 6, 12, 24, 48};
constexpr uint8_t kWeatherStaleChoiceCount = sizeof(kWeatherStaleChoices);
constexpr uint8_t kWeatherPercentChoices[] = {20, 30, 40, 50, 60, 70, 80, 90};
constexpr uint8_t kWeatherPercentChoiceCount = sizeof(kWeatherPercentChoices);
// Lock on wake: Off, every wake, then after more than these minutes asleep.
constexpr uint16_t kLockMinuteChoices[] = {1, 5, 15, 30, 60, 240};
constexpr uint8_t kLockMinuteChoiceCount = sizeof(kLockMinuteChoices) / sizeof(kLockMinuteChoices[0]);
constexpr uint8_t kWakeLockChoiceCount = 2 + kLockMinuteChoiceCount;

// The page's rows, in order; returns how many were written (at most kMaxSettingRows).
size_t settingRows(SettingsPage page, const PimSettings& settings, SettingRow (&out)[kMaxSettingRows]);
// How many choices a row offers; 0 for rows that open another screen.
uint8_t settingChoiceCount(SettingRow row);
// The choice shown as current. For RefreshEvery, DaysBack, DaysAhead, the
// weather ages and thresholds and WakeLock's minutes, a value not in the
// list gives the nearest choice.
uint8_t settingChoice(SettingRow row, const PimSettings& settings);
// Applies choice `index` to `settings` and returns the area to save.
SettingsArea applySettingChoice(SettingRow row, uint8_t index, PimSettings& settings);

}  // namespace pim::ui
