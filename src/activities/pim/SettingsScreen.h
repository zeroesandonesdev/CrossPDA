#pragma once

#if CROSSPDA_PIM

#include "PimScreen.h"

// Settings (spec pim-navigation "One Settings screen", design D37): the
// reader's sections, then Organiser, in the organiser's look. Opened from the
// Launcher and, through ActivityManager::goToSettings(), from the reader.
class SettingsScreen final : public PimScreen {
 public:
  SettingsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;

 private:
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
};

#endif  // CROSSPDA_PIM
