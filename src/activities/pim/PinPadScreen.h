#pragma once

#if CROSSPDA_PIM

#include <PimPin.h>

#include <functional>
#include <memory>

#include "PimScreen.h"

// The PIN pad (spec pim-security, design D16): digits 1-9, Delete, 0 and OK
// in a 3 by 4 grid; each digit typed fills one of the slots. OK runs the
// check (the keys grey while it runs); a wrong PIN clears the entry and
// says so, with the wait PimService::pinWaitMs() asks for in minutes. Back
// cancels, except on the lock screen. The digits are cleared however the
// pad closes. The Home, Left and Right buttons do nothing here, so the pad
// can't be left by them.
class PinPadScreen final : public PimScreen {
 public:
  // `check` gets the digits on OK; true closes the pad with `*accepted` set.
  // `notice`, if given, shows under the slots until a digit is typed.
  using Check = std::function<bool(const char* digits, size_t length)>;
  PinPadScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app, const char* title,
               Check check, std::shared_ptr<bool> accepted, const char* notice = nullptr);
  ~PinPadScreen() override;
  // The lock screen (pim_lock::lockScreen()): nothing leaves the pad but
  // the right PIN, which clears the lock and runs `onUnlock` instead of
  // closing. Call before the screen is shown.
  void lockUntilPin(std::function<void()> onUnlock) { unlock = std::move(onUnlock); }
  int controlCentreTapBand() const override { return unlock ? 0 : PimScreen::controlCentreTapBand(); }
  bool handleHomeGesture() override { return static_cast<bool>(unlock) || PimScreen::handleHomeGesture(); }

 protected:
  const char* title() const override { return heading; }
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  void loop() override;
  bool backEnabled() const override { return !unlock; }
  bool appStripLive() const override { return !unlock; }
  bool showsStatusMarks() const override { return !unlock; }
  bool onBack() override;
  bool onButtonAction(pim::ui::ButtonAction /*action*/) override { return true; }
  bool onSideHold(bool /*right*/) override { return true; }

 private:
  static constexpr freeink::ui::ActionId kKeyAction = kFirstScreenAction;
  enum : int16_t { kDelete = 10, kOk = 11 };
  void press(int16_t key);
  void clearDigits();  // under RenderLock
  static uint32_t waitMinutes();
  static void onKeyEvent(const freeink::ui::ActionEvent& event, void* user);

  const char* heading;
  Check check;
  std::shared_ptr<bool> accepted;
  std::function<void()> unlock;  // set: the lock screen
  // Written on the loop task under RenderLock; read by the render task.
  char digits[pim::ui::kPinMaxDigits + 1] = {};
  uint8_t typed = 0;
  const char* message = nullptr;  // under the slots: a notice or Wrong PIN
  uint32_t minutesShown = 0;      // the wait shown, whole minutes; 0: none
  bool checking = false;          // the check is running: every key greyed
};

#endif  // CROSSPDA_PIM
