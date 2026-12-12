#pragma once

// The rows of the organiser's settings and how a choice changes PimSettings.
// The Organiser, Organiser buttons and Typing pages list their rows here
// (the Organiser page's Weather row opens the weather places);
// the Home screen, Date order, First weekday, Typing and Organiser buttons
// rows are shown in Settings' General and Controls (design D37). The screens in src/activities/pim draw
// the rows and labels and save the area applySettingChoice() names.
#include <cstddef>
#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

// Today opens TodayWidgets and TodayTimeline.
enum class SettingsPage : uint8_t { Main, Buttons, Typing, Today, TodayWidgets, TodayTimeline };

enum class SettingRow : uint8_t {
  HomeScreen,
  Density,
  FullRefresh,
  RefreshEvery,  // only shown with FullRefresh::EveryNChanges
  FirstWeekday,
  DateOrder,
  Templates,  // opens the notebook picker (templates notebook)
  Buttons,    // opens the Buttons page ("Organiser buttons")
  Typing,     // opens the Typing page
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
  // Today > Timeline.
  ShowPastEvents,  // On, Off; the timeline filters
  ShowCompletedTasks,
  ShowNotes,
  ShowFutureEvents,
  ShowDueTasks,
  ShowBirthdays,
  TimelineNotebooks,  // opens the notebook picker
  DaysBack,           // kTimelineDayChoices
  DaysAhead,
  Weather,  // opens the saved weather places
};

constexpr size_t kMaxSettingRows = 10;
static_assert(static_cast<uint8_t>(SettingRow::WidgetQuickNote) - static_cast<uint8_t>(SettingRow::WidgetDate) + 1 ==
                  kWidgetKinds,
              "a widget row per widget");
// A widget row's widget, and back.
inline bool isWidgetRow(const SettingRow row) {
  return row >= SettingRow::WidgetDate && row <= SettingRow::WidgetQuickNote;
}
inline WidgetKind widgetOfRow(const SettingRow row) {
  return static_cast<WidgetKind>(static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::WidgetDate));
}
inline SettingRow rowOfWidget(const WidgetKind widget) {
  return static_cast<SettingRow>(static_cast<uint8_t>(SettingRow::WidgetDate) + static_cast<uint8_t>(widget));
}
// Choices for "refresh every N changes".
constexpr uint8_t kRefreshEveryChoices[] = {5, 10, 15, 20, 30, 50};
constexpr uint8_t kRefreshEveryChoiceCount = sizeof(kRefreshEveryChoices);
// Choices for the timeline's days back and ahead.
constexpr uint16_t kTimelineDayChoices[] = {0, 7, 14, 30, 60, 90, 180, 365};
constexpr uint8_t kTimelineDayChoiceCount = sizeof(kTimelineDayChoices) / sizeof(kTimelineDayChoices[0]);

// The page's rows, in order; returns how many were written (at most kMaxSettingRows).
size_t settingRows(SettingsPage page, const PimSettings& settings, SettingRow (&out)[kMaxSettingRows]);
// How many choices a row offers; 0 for rows that open another screen.
uint8_t settingChoiceCount(SettingRow row);
// The choice shown as current. For RefreshEvery, DaysBack and DaysAhead a
// value not in the list gives the nearest choice.
uint8_t settingChoice(SettingRow row, const PimSettings& settings);
// Applies choice `index` to `settings` and returns the area to save.
SettingsArea applySettingChoice(SettingRow row, uint8_t index, PimSettings& settings);

}  // namespace pim::ui
