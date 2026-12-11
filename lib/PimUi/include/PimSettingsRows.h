#pragma once

// The rows of the organiser settings screens (Settings > CrossPDA) and how a
// choice changes PimSettings. The screen in src/activities/pim draws the
// rows and labels and saves the area applySettingChoice() names.
#include <cstddef>
#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

enum class SettingsPage : uint8_t { Main, Buttons, Typing };

enum class SettingRow : uint8_t {
  HomeScreen,
  Density,
  FullRefresh,
  RefreshEvery,  // only shown with FullRefresh::EveryNChanges
  FirstWeekday,
  DateOrder,
  Templates,       // opens the notebook picker (templates notebook)
  Buttons,         // opens the Buttons page
  Typing,          // opens the Typing page
  ReaderSettings,  // opens CrossPoint's settings (including 12/24-hour time)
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
};

constexpr size_t kMaxSettingRows = 10;
// Choices for "refresh every N changes".
constexpr uint8_t kRefreshEveryChoices[] = {5, 10, 15, 20, 30, 50};
constexpr uint8_t kRefreshEveryChoiceCount = sizeof(kRefreshEveryChoices);

// The page's rows, in order; returns how many were written (at most kMaxSettingRows).
size_t settingRows(SettingsPage page, const PimSettings& settings, SettingRow (&out)[kMaxSettingRows]);
// How many choices a row offers; 0 for rows that open another screen.
uint8_t settingChoiceCount(SettingRow row);
// The choice shown as current. For RefreshEvery a value not in the list
// gives the nearest choice.
uint8_t settingChoice(SettingRow row, const PimSettings& settings);
// Applies choice `index` to `settings` and returns the area to save.
SettingsArea applySettingChoice(SettingRow row, uint8_t index, PimSettings& settings);

}  // namespace pim::ui
