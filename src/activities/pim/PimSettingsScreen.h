#pragma once

#if CROSSPDA_PIM

#include <PimSettingsRows.h>

#include "PimScreen.h"
#include "components/OptionPopup.h"

// The organiser's own settings (Launcher > Settings), saved in the store.
// Rows with choices open a popup; Buttons opens the
// button page, and the last row opens CrossPoint's settings, which keep
// 12/24-hour time and everything for the reader.
class PimSettingsScreen final : public PimScreen {
 public:
  PimSettingsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::SettingsPage page);
  void loop() override;

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  void renderOverlay() override { popup.render(renderer); }

 private:
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;

  void openRow(pim::ui::SettingRow row);
  void choose(pim::ui::SettingRow row, int index);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);

  pim::ui::SettingsPage page;
  OptionPopup popup;
};

#endif  // CROSSPDA_PIM
