#pragma once

#if CROSSPDA_PIM

#include "PimScreen.h"

// Base of the record views (spec pim-item-screens "Record action bar"): New,
// Edit and Details for the item `item`, after Back. Details holds only Delete
// until 3.4 and 3.5 give Delete its own button and Edit's choices to Details.
class PimRecordScreen : public PimScreen {
 protected:
  PimRecordScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app,
                  const pim::RecordId& item);

  enum RecordAction : uint8_t { kNew, kEdit, kDetails };

  bool filtersByNotebook() const override { return false; }
  uint8_t actionCount() const override { return 3; }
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
