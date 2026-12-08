#pragma once

#if CROSSPDA_PIM

#include <PimDateFormat.h>

#include "PimListScreen.h"

// Trash (spec pim-item-screens "Trash screen", core-data-model design D13): trashed items
// newest first with the date each was deleted. Tap an item, then Restore or
// Delete now; Empty Trash deletes everything. Deleting for good asks first.
class TrashScreen final : public PimListScreen {
 public:
  TrashScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;

  uint32_t listCount() const override { return static_cast<uint32_t>(rows.size()); }
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override { return rows[index].id; }
  const char* emptyText() const override;

 private:
  struct TrashRow {
    pim::RecordId id{};
    pim::PString title;
    char deleted[pim::ui::kDateTextSize] = "";
  };

  // Loop task: reads the store, then swaps the rows in under RenderLock.
  void loadTrash();

  // Read by the render task under RenderLock.
  pim::PVector<TrashRow> rows;
  int32_t selectedRow = -1;
  bool emptying = false;
};

#endif  // CROSSPDA_PIM
