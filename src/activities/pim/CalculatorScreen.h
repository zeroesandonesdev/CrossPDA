#pragma once

#if CROSSPDA_PIM

#include <PimCalculator.h>

#include "PimScreen.h"

// The Calculator (spec pim-calculator, task 14.1): the number at the top,
// right-aligned, with M while the memory isn't 0, then a 4 by 6 grid of
// keys. Copy to note puts the number shown in a new note or at the end of
// an existing one. The memory and the number shown are saved (settings area
// 12) when the memory changes and when the screen closes, so both survive
// sleep. Touch only: the side buttons keep their usual actions.
class CalculatorScreen final : public PimScreen {
 public:
  CalculatorScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onExit() override;

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  uint8_t actionCount() const override { return 1; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;

 private:
  static constexpr freeink::ui::ActionId kKeyAction = kFirstScreenAction;

  void press(pim::ui::CalcKey key);
  void save();  // when it differs from what was saved last
  void copyToNote();
  bool numberText(char* out, size_t size) const;  // the number to copy; false in error
  void copyInto(const pim::RecordId& note);
  void copyToNewNote();
  void drawDisplay(UiScreen& screen, freeink::ui::Rect band) const;
  static void onKeyEvent(const freeink::ui::ActionEvent& event, void* user);

  // Written on the loop task under RenderLock; read by the render task.
  pim::ui::Calculator calc;
  const char* notice = nullptr;  // Copied to note, until the next key
  // Loop task: what the store holds.
  pim::ui::CalculatorState saved;
};

#endif  // CROSSPDA_PIM
