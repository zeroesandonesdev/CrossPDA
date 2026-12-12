#include "PimButtons.h"

namespace pim::ui {

ButtonAction defaultButtonAction(const PimButton button, const Press press) {
  switch (button) {
    case PimButton::Home:
      return press == Press::Tap ? ButtonAction::Launcher : ButtonAction::Today;
    case PimButton::Left:
      return press == Press::Tap ? ButtonAction::Previous : ButtonAction::None;
    case PimButton::Right:
      return press == Press::Tap ? ButtonAction::Next : ButtonAction::None;
  }
  return ButtonAction::None;
}

ButtonAction buttonAction(const NavigationSettings& settings, const PimButton button, const Press press) {
  const uint8_t chosen = settings.actions[static_cast<uint8_t>(button)][static_cast<uint8_t>(press)];
  if (chosen < kButtonActionCount) return static_cast<ButtonAction>(chosen);
  return defaultButtonAction(button, press);
}

void setButtonAction(NavigationSettings& settings, const PimButton button, const Press press,
                     const ButtonAction action) {
  uint8_t& slot = settings.actions[static_cast<uint8_t>(button)][static_cast<uint8_t>(press)];
  slot = action == defaultButtonAction(button, press) ? kButtonDefault : static_cast<uint8_t>(action);
}

}  // namespace pim::ui
