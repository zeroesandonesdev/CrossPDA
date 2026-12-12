#if CROSSPDA_PIM

#include "PinPadScreen.h"

#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "PimService.h"
#include "activities/RenderLock.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kKeyGap = 8;
constexpr int16_t kSlot = 16;  // one digit's square

// A PIN typed once, kept for the confirm pad; zeroed when the last flow step drops it.
struct TypedPin {
  std::string digits;
  ~TypedPin() { std::fill(digits.begin(), digits.end(), '\0'); }
};

}  // namespace

PinPadScreen::PinPadScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::AppSlot app,
                           const char* title, Check check, std::shared_ptr<bool> accepted, const char* notice)
    : PimScreen("PimPinPad", renderer, mappedInput, app),
      heading(title),
      check(std::move(check)),
      accepted(std::move(accepted)),
      message(notice) {}

PinPadScreen::~PinPadScreen() { std::memset(digits, 0, sizeof(digits)); }

uint32_t PinPadScreen::waitMinutes() {
  constexpr uint32_t kMinuteMs = 60 * 1000;
  return (PIM_SERVICE.pinWaitMs() + kMinuteMs - 1) / kMinuteMs;
}

void PinPadScreen::onEnterScreen() {
  app.on(kKeyAction, &PinPadScreen::onKeyEvent, this);
  minutesShown = waitMinutes();
  if (minutesShown > 0) message = tr(STR_PIM_WRONG_PIN);
}

void PinPadScreen::loop() {
  PimScreen::loop();
  // A redraw only when the whole minutes shown change, or the wait ends.
  const uint32_t minutes = waitMinutes();
  if (minutes != minutesShown) {
    {
      RenderLock lock;
      minutesShown = minutes;
    }
    requestUpdate();
  }
}

void PinPadScreen::clearDigits() {
  std::memset(digits, 0, sizeof(digits));
  typed = 0;
}

bool PinPadScreen::onBack() {
  if (unlock) return true;  // the lock screen stays
  {
    RenderLock lock;
    clearDigits();
  }
  app.clearTapFlash();
  finish();
  return true;
}

void PinPadScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  fui::DrawTarget& target = screen.target();
  const fui::ThemeTokens& theme = screen.theme();
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  // A slot for each digit a PIN can have, centred: filled when typed.
  const int16_t line = target.lineHeight(theme.fontBody);
  auto y = static_cast<int16_t>(content.y + kKeyGap * 2);
  const auto slotsWidth = static_cast<int16_t>(pim::ui::kPinMaxDigits * (kSlot + kKeyGap) - kKeyGap);
  const auto x = static_cast<int16_t>(content.x + (content.width - slotsWidth) / 2);
  for (uint8_t i = 0; i < pim::ui::kPinMaxDigits; ++i) {
    const fui::Rect slot{static_cast<int16_t>(x + i * (kSlot + kKeyGap)), y, kSlot, kSlot};
    if (i < typed) {
      target.fill(slot, ink);
    } else {
      target.stroke(slot, ink, 1);
    }
  }
  y = static_cast<int16_t>(y + kSlot + kKeyGap);
  if (message != nullptr) {
    char text[64];
    if (minutesShown > 0) {
      char wait[16];
      std::snprintf(wait, sizeof(wait), tr(STR_SLEEP_TIMER_VALUE_FORMAT), static_cast<unsigned>(minutesShown));
      std::snprintf(text, sizeof(text), "%s  %s", message, wait);
    } else {
      std::snprintf(text, sizeof(text), "%s", message);
    }
    fui::TextStyle centred = theme.bodyText;
    centred.align = fui::TextAlign::Center;
    target.text(fui::Rect{content.x, y, content.width, line}, text, centred);
  }
  y = static_cast<int16_t>(y + line + kKeyGap);

  // The lock screen shows the owner information under the keys, so a finder sees it.
  const char* owner = unlock ? PIM_SERVICE.settings().typing.owner.c_str() : "";
  const int16_t ownerLine = *owner != '\0' ? static_cast<int16_t>(target.lineHeight(theme.fontSmall) + kKeyGap) : 0;
  const auto keysBottom = static_cast<int16_t>(content.bottom() - ownerLine);

  // The keys: 1-9, then Delete, 0, OK.
  const auto keyWidth = static_cast<int16_t>((content.width - 4 * kKeyGap) / 3);
  const auto keyHeight = static_cast<int16_t>(
      std::max<int>(pim::ui::kMinTouchSize, std::min<int>(keyWidth * 2 / 3, (keysBottom - y - 4 * kKeyGap) / 4)));
  const bool locked = checking || minutesShown > 0;
  for (int16_t row = 0; row < 4; ++row) {
    for (int16_t column = 0; column < 3; ++column) {
      int16_t key = static_cast<int16_t>(row * 3 + column + 1);
      char label[4];
      const char* text = label;
      if (row == 3) key = column == 0 ? kDelete : column == 1 ? 0 : kOk;
      if (key == kDelete) {
        text = "<";
      } else if (key == kOk) {
        text = tr(STR_OK_BUTTON);
      } else {
        std::snprintf(label, sizeof(label), "%d", key);
      }
      fui::ButtonProps button;
      button.label = text;
      button.action = kKeyAction;
      button.value = key;
      button.minTouchSize = pim::ui::kMinTouchSize;
      button.radius = 8;
      button.text.font = theme.fontTitle;
      button.text.align = fui::TextAlign::Center;
      button.enabled = !locked && (key == kOk       ? typed >= pim::ui::kPinMinDigits
                                   : key == kDelete ? typed > 0
                                                    : typed < pim::ui::kPinMaxDigits);
      const fui::Rect rect{static_cast<int16_t>(content.x + kKeyGap + column * (keyWidth + kKeyGap)),
                           static_cast<int16_t>(y + row * (keyHeight + kKeyGap)), keyWidth, keyHeight};
      screen.button(button, rect);
      if (!button.enabled) greyOut(rect);
    }
  }
  if (ownerLine > 0) {
    fui::TextStyle small = theme.smallText;
    small.align = fui::TextAlign::Center;
    target.text(fui::Rect{content.x, keysBottom, content.width, ownerLine}, owner, small);
  }
}

void PinPadScreen::press(const int16_t key) {
  // The slots show the tap; a flash would stay on the key until the next draw.
  app.clearTapFlash();
  if (PIM_SERVICE.pinWaitMs() > 0) return;
  if (key == kOk) {
    if (typed < pim::ui::kPinMinDigits) return;
    {
      RenderLock lock;
      checking = true;  // greys the keys while the hash runs
    }
    requestUpdateAndWait();
    const bool right = check(digits, typed);
    {
      RenderLock lock;
      clearDigits();
      checking = false;
      message = right ? nullptr : tr(STR_PIM_WRONG_PIN);
      minutesShown = waitMinutes();
    }
    if (right && unlock) {
      PimService::setLocked(false);
      app.clearTapFlash();
      unlock();  // replaces this screen
      return;
    }
    if (right) {
      *accepted = true;
      finish();
      return;
    }
  } else {
    RenderLock lock;
    if (key == kDelete) {
      if (typed > 0) digits[--typed] = '\0';
    } else if (key >= 0 && key <= 9 && typed < pim::ui::kPinMaxDigits) {
      digits[typed++] = static_cast<char>('0' + key);
      if (minutesShown == 0) message = nullptr;  // a notice or Wrong PIN goes with the next digit
    }
  }
  requestUpdate();
}

void PinPadScreen::onKeyEvent(const fui::ActionEvent& event, void* user) {
  static_cast<PinPadScreen*>(user)->press(event.value);
}

void PimScreen::askPin(const char* title, std::function<void()> onRight) {
  if (!PIM_SERVICE.pinSet()) {
    onRight();
    return;
  }
  auto accepted = std::make_shared<bool>(false);
  app.clearTapFlash();
  startActivityForResult(
      std::make_unique<PinPadScreen>(
          renderer, mappedInput, appSlot(), title,
          [](const char* digits, const size_t length) { return PIM_SERVICE.checkPin(digits, length); }, accepted),
      [accepted, onRight = std::move(onRight)](const ActivityResult&) {
        if (*accepted) onRight();
      });
}

// New PIN, then Confirm; a different PIN on Confirm starts again at New PIN
// saying so. The first entry lives in a TypedPin, zeroed on every path.
void PimScreen::chooseNewPin(std::function<void()> onSaved, const char* notice) {
  auto first = std::make_shared<TypedPin>();
  auto accepted = std::make_shared<bool>(false);
  app.clearTapFlash();
  startActivityForResult(std::make_unique<PinPadScreen>(
                             renderer, mappedInput, appSlot(), tr(STR_PIM_NEW_PIN),
                             [first](const char* digits, const size_t length) {
                               first->digits.assign(digits, length);
                               return pim::ui::validPin(digits, length);
                             },
                             accepted, notice),
                         [this, first, accepted, onSaved = std::move(onSaved)](const ActivityResult&) {
                           if (!*accepted) return;
                           auto confirmed = std::make_shared<bool>(false);
                           auto matched = std::make_shared<bool>(false);
                           startActivityForResult(
                               std::make_unique<PinPadScreen>(
                                   renderer, mappedInput, appSlot(), tr(STR_CONFIRM),
                                   [first, matched](const char* digits, const size_t length) {
                                     *matched = first->digits.size() == length &&
                                                std::memcmp(first->digits.data(), digits, length) == 0;
                                     return true;  // closes either way; a mismatch starts again
                                   },
                                   confirmed),
                               [this, first, confirmed, matched, onSaved](const ActivityResult&) {
                                 if (!*confirmed) return;
                                 if (!*matched) {
                                   chooseNewPin(onSaved, tr(STR_PIM_PINS_DIFFER));
                                   return;
                                 }
                                 if (!PIM_SERVICE.setPin(first->digits.data(), first->digits.size())) {
                                   showMessage(tr(STR_PIM_PIN), tr(STR_PIM_NOT_SAVED));
                                   return;
                                 }
                                 onSaved();
                               });
                         });
}

void PimScreen::togglePrivate(std::function<void()> onChanged) {
  if (PIM_SERVICE.privateShown()) {
    PIM_SERVICE.setPrivateShown(false);
    onChanged();
    return;
  }
  askPin(tr(STR_PIM_PIN), [onChanged = std::move(onChanged)]() {
    PIM_SERVICE.setPrivateShown(true);
    onChanged();
  });
}

#endif  // CROSSPDA_PIM
