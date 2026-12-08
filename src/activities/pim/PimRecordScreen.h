#pragma once

#if CROSSPDA_PIM

#include "PimScreen.h"

// Base of the record views (spec pim-item-screens "Record action bar"): New,
// Edit, Link and Details for the item `item`. Details holds only Delete until
// the full Details popup exists; Link is greyed until the Link picker exists.
class PimRecordScreen : public PimScreen {
 protected:
  PimRecordScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app,
                  const pim::RecordId& item);

  enum RecordAction : uint8_t { kNew, kEdit, kLink, kDetails };

  bool filtersByNotebook() const override { return false; }
  uint8_t actionCount() const override { return 4; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  virtual void onNew() = 0;
  virtual void onEdit() = 0;

  // Delete: asks first, naming what happens to linked items and the 30 days
  // in Trash, then moves the item to Trash and goes Back.
  void confirmDelete();

  const pim::RecordId item;
  pim::RecordId notebook;  // loop task: where New puts a new item
  bool found = false;      // the item exists; written under RenderLock
};

#endif  // CROSSPDA_PIM
