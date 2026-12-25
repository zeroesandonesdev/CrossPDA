#pragma once

// Button actions for organiser screens (spec pim-navigation, design D40).
// Home has a tap, double tap and long press; Left and Right a tap and a
// hold; each takes one action from the button's fixed list. The values are
// stored in settings area 4, so never renumber them.
#include <cstddef>
#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

enum class ButtonAction : uint8_t {
  None = 0,
  Today = 1,  // shown as Agenda
  Launcher = 2,
  // 3-7, 9, 12 and 13 are no longer offered (D40); stored, they read as the
  // default. Sync (14) is offered again on Left and Right (hub-sync 7.2).
  Calendar = 3,
  Contacts = 4,
  Tasks = 5,
  Notes = 6,
  QuickNote = 7,
  ContinueReading = 8,  // shown as Open reader
  Library = 9,
  Previous = 10,
  Next = 11,
  JumpToToday = 12,
  Search = 13,
  Sync = 14,
  RefreshScreen = 15,
  Confirm = 16,
  ToggleFrontlight = 17,
  NewTask = 18,
  NewNote = 19,
  NewContact = 20,
  NewEvent = 21,
  Calculator = 22,
  Weather = 23,
};
constexpr uint8_t kButtonActionCount = 24;
static_assert(kLastButtonAction + 1 == kButtonActionCount, "update kLastButtonAction in PimSettings.h");

enum class PimButton : uint8_t { Home = 0, Left = 1, Right = 2 };
// Double is Home's only (a double tap).
enum class Press : uint8_t { Tap = 0, Hold = 1, Double = 2 };
// Side-button hold time, the same as the SDK's Home-key hold (InputManager).
constexpr unsigned long kButtonHoldMs = 700;

// The actions a button and press offer, in menu order (D40): Home's three
// lists and Left/Right's tap and hold lists. A press a button lacks (Left
// double) offers none.
constexpr size_t kMaxButtonChoices = 15;
// Toggle frontlight is offered only on boards with a frontlight; set once at
// boot from Frontlight.present() (main.cpp). Default: present.
void setFrontlightPresent(bool present);
bool frontlightPresent();
size_t buttonChoices(PimButton button, Press press, ButtonAction (&out)[kMaxButtonChoices]);
bool buttonOffers(PimButton button, Press press, ButtonAction action);

// The action for a button and press: the user's choice if the button still
// offers it, otherwise the default (Home: tap Launcher, double tap None,
// hold Agenda; Left/Right: tap Previous/Next, hold None).
ButtonAction buttonAction(const NavigationSettings& settings, PimButton button, Press press);
ButtonAction defaultButtonAction(PimButton button, Press press);
// Stores a choice; choosing the default stores nothing.
void setButtonAction(NavigationSettings& settings, PimButton button, Press press, ButtonAction action);
// True when every stored button action, Home double tap included, matches.
bool sameButtonSettings(const NavigationSettings& a, const NavigationSettings& b);

}  // namespace pim::ui
