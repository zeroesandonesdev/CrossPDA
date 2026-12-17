#pragma once

#if CROSSPDA_PIM

#include <PimLauncher.h>

#include "PimScreen.h"

// The user's apps as tiles, 12 to a page, in the order chosen in
// Settings > Organiser > Launcher (spec pim-home "The Launcher's pages of
// apps"). Sync is greyed and does nothing until a sync partner exists.
// Books opens CrossPoint's own home screen until the Books screen exists
// (group 27). Action bar: Previous, Resume, Search, Next, with no Back
// (design D40).
class LauncherScreen final : public PimScreen {
 public:
  // `page`: from the history entry's anchor, so Back returns to it.
  LauncherScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, uint8_t page = 0);
  // The home screen: the Home gesture and Home button stay here.
  bool isHomeActivity() const override { return true; }
  // An app's name, as on its tile.
  static const char* appName(pim::ui::LauncherApp app);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  bool showsBack() const override { return false; }
  uint8_t actionCount() const override { return 4; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;

 private:
  uint8_t pageCount() const;
  // Shows page `page + step`, if there is one, and keeps it for Back.
  void turnPage(int step);
  static bool tileEnabled(pim::ui::LauncherApp tile);
  static void onTileEvent(const freeink::ui::ActionEvent& event, void* user);
  void openTile(pim::ui::LauncherApp tile);

  uint8_t page;  // read by the render task under RenderLock
};

#endif  // CROSSPDA_PIM
