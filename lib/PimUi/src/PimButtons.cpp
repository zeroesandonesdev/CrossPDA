#include "PimButtons.h"

#include <cstring>

namespace pim::ui {

namespace {

using A = ButtonAction;
constexpr A kHomeChoices[] = {A::Launcher,         A::Today,           A::RefreshScreen, A::Confirm,
                              A::ToggleFrontlight, A::ContinueReading, A::None};
constexpr A kSideChoices[] = {A::Launcher,        A::RefreshScreen, A::Confirm,  A::ToggleFrontlight,
                              A::ContinueReading, A::Previous,      A::Next,     A::NewTask,
                              A::NewNote,         A::NewContact,    A::NewEvent, A::Calculator,
                              A::Weather,         A::Sync,          A::None};
static_assert(sizeof(kSideChoices) / sizeof(kSideChoices[0]) <= kMaxButtonChoices, "raise kMaxButtonChoices");

// Settings is NavigationSettings or const NavigationSettings.
template <typename Settings>
auto slotOf(Settings& settings, const PimButton button, const Press press) -> decltype(&settings.homeDoubleTap) {
  if (press == Press::Double) return button == PimButton::Home ? &settings.homeDoubleTap : nullptr;
  return &settings.actions[static_cast<uint8_t>(button)][static_cast<uint8_t>(press)];
}

bool lightPresent = true;

}  // namespace

void setFrontlightPresent(const bool present) { lightPresent = present; }
bool frontlightPresent() { return lightPresent; }

size_t buttonChoices(const PimButton button, const Press press, ButtonAction (&out)[kMaxButtonChoices]) {
  const A* list = kSideChoices;
  size_t count = sizeof(kSideChoices) / sizeof(kSideChoices[0]);
  if (button == PimButton::Home) {
    list = kHomeChoices;
    count = sizeof(kHomeChoices) / sizeof(kHomeChoices[0]);
  } else if (press == Press::Double) {
    return 0;
  }
  size_t n = 0;
  for (size_t i = 0; i < count; ++i) {
    if (list[i] == A::ToggleFrontlight && !lightPresent) continue;
    out[n++] = list[i];
  }
  return n;
}

bool buttonOffers(const PimButton button, const Press press, const ButtonAction action) {
  ButtonAction choices[kMaxButtonChoices];
  const size_t count = buttonChoices(button, press, choices);
  for (size_t i = 0; i < count; ++i) {
    if (choices[i] == action) return true;
  }
  return false;
}

ButtonAction defaultButtonAction(const PimButton button, const Press press) {
  switch (button) {
    case PimButton::Home:
      if (press == Press::Hold) return ButtonAction::Today;
      return press == Press::Tap ? ButtonAction::Launcher : ButtonAction::None;
    case PimButton::Left:
      return press == Press::Tap ? ButtonAction::Previous : ButtonAction::None;
    case PimButton::Right:
      return press == Press::Tap ? ButtonAction::Next : ButtonAction::None;
  }
  return ButtonAction::None;
}

ButtonAction buttonAction(const NavigationSettings& settings, const PimButton button, const Press press) {
  const uint8_t* slot = slotOf(settings, button, press);
  if (slot != nullptr && *slot < kButtonActionCount && buttonOffers(button, press, static_cast<ButtonAction>(*slot))) {
    return static_cast<ButtonAction>(*slot);
  }
  return defaultButtonAction(button, press);
}

bool sameButtonSettings(const NavigationSettings& a, const NavigationSettings& b) {
  return std::memcmp(a.actions, b.actions, sizeof(a.actions)) == 0 && a.homeDoubleTap == b.homeDoubleTap;
}

void setButtonAction(NavigationSettings& settings, const PimButton button, const Press press,
                     const ButtonAction action) {
  uint8_t* slot = slotOf(settings, button, press);
  if (slot == nullptr) return;
  *slot = action == defaultButtonAction(button, press) ? kButtonDefault : static_cast<uint8_t>(action);
}

}  // namespace pim::ui
