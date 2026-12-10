#pragma once

#if CROSSPDA_PIM

#include <PimLauncher.h>

#include "PimScreen.h"

// Every app as a tile (spec pim-home "The launcher lists every app"). Apps
// that don't exist yet, and Sync until a sync partner exists, are greyed and
// do nothing. Books is CrossPoint's own home screen.
class LauncherScreen final : public PimScreen {
 public:
  LauncherScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);
  // The home screen until Today exists (task 8.2): the Home gesture stays.
  bool isHomeActivity() const override { return true; }

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  void onAction(uint8_t index) override;

 private:
  static bool tileEnabled(pim::ui::LauncherApp tile);
  static void onTileEvent(const freeink::ui::ActionEvent& event, void* user);
  void openTile(pim::ui::LauncherApp tile);
};

#endif  // CROSSPDA_PIM
