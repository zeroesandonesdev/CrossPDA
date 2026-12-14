#pragma once

#if CROSSPDA_PIM

#include <PimDatePicker.h>

#include <cstdint>
#include <memory>
#include <string>

#include "PimScreen.h"

// The date picker (spec pim-text-entry "Date picker", design D40): a row of
// years (this year, next year, Other..., which lists more years), the twelve
// months, and the chosen month's days. Tapping a day chooses the date and
// closes the picker; Back cancels. Opened by PimScreen::pickDate().
class DatePickerScreen final : public PimScreen {
 public:
  // `initial` (YYYYMMDD; 0 for today) is shown first. `picked` gets the
  // chosen date, and stays 0 if the picker is cancelled.
  DatePickerScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app, const char* title,
                   uint32_t initial, std::shared_ptr<uint32_t> picked);

 protected:
  const char* title() const override { return heading.c_str(); }
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  bool backEnabled() const override { return true; }
  bool onBack() override;

 private:
  static constexpr freeink::ui::ActionId kContentAction = kFirstScreenAction;
  static void onContentEvent(const freeink::ui::ActionEvent& event, void* user);
  void onHit(pim::ui::PickerHit hit);
  void pickOtherYear();
  void show(int newYear, int newMonth);  // under RenderLock

  std::string heading;  // a copy: the caller's text may not outlive the picker
  std::shared_ptr<uint32_t> picked;
  // Written on the loop task under RenderLock; read by the render task.
  int thisYear = 2000;
  int year = 2000;
  int month = 1;
  int day = 1;  // drawn chosen; kept within the month
  // Set by the render task under the lock; read by taps under it.
  pim::ui::DatePickerLayout layout{};
  bool laidOut = false;
};

#endif  // CROSSPDA_PIM
