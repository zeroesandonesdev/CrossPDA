#pragma once

// The rows of the organiser's settings and how a choice changes PimSettings.
// The Organiser, Organiser buttons, Typing, Agenda view, Weather, Security,
// Calendar and Launcher pages list their rows here; the Date order, First weekday,
// Typing and Organiser buttons rows are shown in Settings' System and
// Controls, Status bar position in Reader (designs D37, D40). The screens in
// src/activities/pim draw the rows and labels and save the area
// applySettingChoice() names.
#include <cstddef>
#include <cstdint>

#include "PimButtons.h"
#include "PimSettings.h"

namespace pim::ui {

enum class SettingsPage : uint8_t {
  Main,
  Buttons,
  Typing,
  AgendaView,
  Weather,
  Security,
  Calendar,
  AgendaCategories,  // Agenda view > Categories: a row per AgendaKind
  Launcher,          // Organiser > Launcher: a row per LauncherApp
  Sync,              // Settings > Sync (hub-desktop-redesign D14, area 14)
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
  HomeDouble,  // Home's double tap; on the page after Home tap
  // The Typing page (spec pim-text-entry).
  WordList,         // choices are the list files on the card, so the screen offers them
  AutoCapitalise,   // On, Off
  DoubleSpaceStop,  // On, Off
  LearnedWords,     // opens the learned words list
  // The Agenda view page (design D40): a fixed list that never reorders.
  AgendaView,         // opens the page
  DaysBack,           // "Past events": None, 1-7 days
  DaysAhead,          // "Future events"
  AgendaTasks,        // All, Completed only, Due only
  ShowNotes,          // On, Off
  ShowBirthdays,      // On, Off
  TimelineNotebooks,  // opens the notebook picker
  ShowWeather,        // On, Off: the weather line at the top of the now and later pages
  WeatherAhead,       // kWeatherAheadChoices: the line's forecast, hours from now
  // The Weather page (spec pim-weather, area 5).
  WeatherPlaces,       // opens the saved places; shows the default place
  WeatherSource,       // On (this device; the hub's sources are kept), Off
  WeatherStale,        // kWeatherStaleChoices
  WeatherWarn,         // kWeatherPercentChoices: rain warnings for outdoor events
  WeatherWet,          // kWeatherPercentChoices: a wet hour in the quick answers
  WeatherTemperature,  // °C, °F
  WeatherWind,         // mph, km/h, m/s
  // The Security page (spec pim-security): the screen runs Pin, PrivateRecords and OwnerInfo.
  Pin,             // set, change or remove the PIN
  PrivateRecords,  // show (with the PIN) or hide private records; only with a PIN
  WakeLock,        // Off, every wake, then kLockMinuteChoices; only with a PIN
  OwnerInfo,       // the keyboard; shown on the sleep screen
  SdNote,          // says the SD card isn't encrypted; a note row that takes no taps
  // Highlights to Notebook (spec reader-to-notes, area 9): highlights made
  // in a book also go to notes; Share, Note, New from a book uses them too.
  HighlightNotes,     // Off, One per book, One per highlight
  HighlightNotebook,  // opens the notebook picker; None = the default notebook; greyed while Off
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
  // Agenda view > Categories (owner, 2026-12-16): the screen shows "All" or
  // the ticked categories, and opens a ticked list of them.
  AgendaCategories,  // opens the Categories page
  CategoriesTasks,   // a row per AgendaKind, in its order
  CategoriesEvents,
  CategoriesNotes,
  CategoriesContacts,
  // Organiser > Launcher (design D40): a row per LauncherApp, in its id
  // order; the page lists them in the Launcher's order, the hidden ones
  // last. Each opens its choices (show or hide, move).
  Launcher,  // opens the Launcher page
  LauncherCalendar,
  LauncherContacts,
  LauncherTasks,
  LauncherNotes,
  LauncherWeather,
  LauncherClock,
  LauncherCalculator,
  LauncherBooks,
  LauncherTrash,
  LauncherSettings,
  LauncherSync,
  LauncherFiles,
  LauncherNews,
  LauncherProjects,
  // Organiser page: notes, contacts and calendars from files, and notes as
  // files (specs pim-import, pim-export). Each opens its screens.
  Import,
  Export,
  // Organiser page (spec pim-clock): flash the frontlight for due notices;
  // only on boards with a frontlight.
  AlarmFlash,  // On, Off
  // The Sync page (hub-desktop-redesign D14, area 14, kept on this device).
  AutoSync,      // Off, When plugged in, Plugged in and on battery, Always live
  SyncInterval,  // kSyncIntervalChoices minutes; only with Plugged in and on battery
};

// A page's rows. The screen shows as many as fit, at most
// kSettingRowsPerPage, and Previous and Next turn pages.
constexpr size_t kMaxSettingRows = 14;
constexpr size_t kSettingRowsPerPage = 12;
// How many pages `count` rows fill, `perPage` to a page; at least one.
constexpr size_t settingPageCount(const size_t count, const size_t perPage = kSettingRowsPerPage) {
  return perPage == 0 || count <= perPage ? 1 : (count + perPage - 1) / perPage;
}
// A Home, Left or Right row's button and press.
bool isButtonRow(SettingRow row);
PimButton buttonOfRow(SettingRow row);
Press pressOfRow(SettingRow row);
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
static_assert(static_cast<uint8_t>(SettingRow::LauncherProjects) - static_cast<uint8_t>(SettingRow::LauncherCalendar) +
                      1 ==
                  kLauncherAppCount,
              "a Launcher row per app");
static_assert(kLauncherAppCount - 1 <= kMaxSettingRows, "the Launcher page lists every app but Sync");
// A Launcher row's app, and back.
inline bool isLauncherAppRow(const SettingRow row) {
  return row >= SettingRow::LauncherCalendar && row <= SettingRow::LauncherProjects;
}
inline LauncherApp appOfRow(const SettingRow row) {
  return static_cast<LauncherApp>(static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::LauncherCalendar));
}
inline SettingRow rowOfApp(const LauncherApp app) {
  return static_cast<SettingRow>(static_cast<uint8_t>(SettingRow::LauncherCalendar) + static_cast<uint8_t>(app));
}
// The day's hours: a start of 0-23 and an end of 1-24.
constexpr uint8_t kHourChoiceCount = 24;
// Choices for "refresh every N changes".
constexpr uint8_t kRefreshEveryChoices[] = {5, 10, 15, 20, 30, 50};
constexpr uint8_t kRefreshEveryChoiceCount = sizeof(kRefreshEveryChoices);
// Choices for the Agenda's days back and ahead: None (0), then 1-7 days.
constexpr uint16_t kTimelineDayChoices[] = {0, 1, 2, 3, 4, 5, 6, 7};
constexpr uint8_t kTimelineDayChoiceCount = sizeof(kTimelineDayChoices) / sizeof(kTimelineDayChoices[0]);
// Choices for how old a forecast may get (hours) and for the rain thresholds (%).
// The Agenda's weather line: the forecast this many hours from now.
constexpr uint8_t kWeatherAheadChoices[] = {0, 1, 2, 3, 6, 12};
constexpr uint8_t kWeatherAheadChoiceCount = sizeof(kWeatherAheadChoices);
constexpr uint8_t kWeatherStaleChoices[] = {1, 2, 3, 6, 12, 24, 48};
constexpr uint8_t kWeatherStaleChoiceCount = sizeof(kWeatherStaleChoices);
constexpr uint8_t kWeatherPercentChoices[] = {20, 30, 40, 50, 60, 70, 80, 90};
constexpr uint8_t kWeatherPercentChoiceCount = sizeof(kWeatherPercentChoices);
// Lock on wake: Off, every wake, then after more than these minutes asleep.
constexpr uint16_t kLockMinuteChoices[] = {1, 5, 15, 30, 60, 240};
constexpr uint8_t kLockMinuteChoiceCount = sizeof(kLockMinuteChoices) / sizeof(kLockMinuteChoices[0]);
constexpr uint8_t kWakeLockChoiceCount = 2 + kLockMinuteChoiceCount;
// Automatic sync: the modes (SyncSettings::mode) and the battery interval.
constexpr uint8_t kAutoSyncChoiceCount = 4;
constexpr uint8_t kSyncIntervalChoices[] = {15, 30, 60};
constexpr uint8_t kSyncIntervalChoiceCount = sizeof(kSyncIntervalChoices);
// Choosing Automatic sync mode `chosen` over `current` first shows its
// warning (spec pim-sync "Warning before Always live"): every mode but Off,
// unless it is already the mode.
inline bool autoSyncChoiceWarns(const uint8_t current, const uint8_t chosen) {
  return chosen != 0 && chosen != current;
}

// The page's rows, in order; returns how many were written (at most kMaxSettingRows).
size_t settingRows(SettingsPage page, const PimSettings& settings, SettingRow (&out)[kMaxSettingRows]);
// False for a row shown greyed, taking no taps: the highlights notebook
// while Highlights to Notebook is Off.
bool settingRowEnabled(SettingRow row, const PimSettings& settings);
// How many choices a row offers; 0 for rows that open another screen. A
// button row's choices are its buttonChoices() list (PimButtons.h).
uint8_t settingChoiceCount(SettingRow row);
// The choice shown as current. For RefreshEvery, DaysBack, DaysAhead, the
// weather ages and thresholds and WakeLock's minutes, a value not in the
// list gives the nearest choice.
uint8_t settingChoice(SettingRow row, const PimSettings& settings);
// Applies choice `index` to `settings` and returns the area to save.
SettingsArea applySettingChoice(SettingRow row, uint8_t index, PimSettings& settings);

}  // namespace pim::ui
