#pragma once

#if CROSSPDA_PIM

#include <PimFrameLayout.h>

#include "activities/Activity.h"
#include "components/UiAppHost.h"

// Base of every organiser screen (design D1): draws the fixed frame from
// spec pim-appearance and routes its taps. Subclasses fill the content area
// and name up to four actions.
//
// title(), actionCount(), actionLabel() and buildContent() run on the render
// task; change what they read under RenderLock and return pointers that stay
// valid. The frame takes 1 of the 6 handlers and up to 10 of the 24 tap
// areas (UiAppHost), leaving 14 for the content.
class PimScreen : public Activity, protected UiAppHost {
 public:
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 protected:
  PimScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app);

  // Action ids below this are the frame's; subclasses use this and above.
  static constexpr freeink::ui::ActionId kFirstScreenAction = 16;

  virtual const char* title() const = 0;  // never null
  // Draws the content area. The screen's layout area is already narrowed to
  // `content`. Register content handlers in onEnterScreen().
  virtual void buildContent(UiScreen& screen, freeink::ui::Rect content) {}
  virtual void onEnterScreen() {}
  virtual uint8_t actionCount() const { return 0; }
  virtual const char* actionLabel(uint8_t index) const { return ""; }
  virtual void onAction(uint8_t index) {}  // clear the tap flash first if it leaves the screen
  // The picker arrives with task 1.14.
  virtual void onNotebookPicker() {}

 private:
  // The same for every screen (design D4). Home goes to the home screen; the
  // apps open when they exist.
  void onAppSlot(pim::ui::AppSlot slot);
  static void frameScreen(UiScreen& screen, void* user);
  void buildFrame(UiScreen& screen);
  static void onFrameEvent(const freeink::ui::ActionEvent& event, void* user);

  pim::ui::AppSlot currentApp;
};

#endif  // CROSSPDA_PIM
