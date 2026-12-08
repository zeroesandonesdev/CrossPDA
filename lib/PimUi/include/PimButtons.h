#pragma once

// Button actions for organiser screens (spec pim-navigation, design D5).
// Each of Home, Left and Right has a tap and a hold action from a fixed
// list. The values are stored in settings area 4, so never renumber them.
#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

enum class ButtonAction : uint8_t {
  None = 0,
  Today = 1,
  Launcher = 2,
  Calendar = 3,
  Contacts = 4,
  Tasks = 5,
  Notes = 6,
  QuickNote = 7,
  ContinueReading = 8,
  Library = 9,
  Previous = 10,
  Next = 11,
  JumpToToday = 12,
  Search = 13,
  Sync = 14,
};
constexpr uint8_t kButtonActionCount = 15;
static_assert(kLastButtonAction + 1 == kButtonActionCount, "update kLastButtonAction in PimSettings.h");

enum class PimButton : uint8_t { Home = 0, Left = 1, Right = 2 };
enum class Press : uint8_t { Tap = 0, Hold = 1 };
// Side-button hold time, the same as the SDK's Home-key hold (InputManager).
constexpr unsigned long kButtonHoldMs = 700;

// The action for a button and press: the user's choice, or the default.
// Home's defaults follow the home screen: tap goes to it, hold to the other.
ButtonAction buttonAction(const NavigationSettings& settings, HomeScreen home, PimButton button, Press press);
ButtonAction defaultButtonAction(HomeScreen home, PimButton button, Press press);
// Stores a choice; choosing the default stores nothing, so it keeps
// following the home screen.
void setButtonAction(NavigationSettings& settings, HomeScreen home, PimButton button, Press press, ButtonAction action);

}  // namespace pim::ui
