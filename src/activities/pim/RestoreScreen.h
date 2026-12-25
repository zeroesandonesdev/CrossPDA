#pragma once

#if CROSSPDA_PIM

#include <PimMemory.h>

#include "PimScreen.h"

// Restore (hub-sync task 7.3, design D15), from Sync > Advanced: "Restore
// latest" (brings back what was deleted since a backup) and "Restore from
// backup" (the backup wins), each with its explanation; then the backups,
// newest first, a confirmation, and the restore on the loop task.
class RestoreScreen final : public PimScreen {
 public:
  RestoreScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  bool onBack() override;
  bool backEnabled() const override { return picking || PimScreen::backEnabled(); }

 private:
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;
  static constexpr size_t kMaxBackups = 8;
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  void pickBackup(bool latest);
  void restore(size_t index);

  // Read by the render task under RenderLock.
  bool picking = false;
  bool latestMode = false;
  bool restoring = false;             // drawn while the loop task restores
  pim::PVector<pim::PString> names;   // file names, newest first
  pim::PVector<pim::PString> labels;  // "2026-12-24 22:10"
  pim::PVector<pim::PString> sizes;   // "48 KB", empty if unknown
};

#endif  // CROSSPDA_PIM
