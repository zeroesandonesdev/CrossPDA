#pragma once

#if CROSSPDA_PIM

#include "PimListScreen.h"

// The Notes list in Memo style (spec pim-item-screens): each note's title
// (the "first line"), in the notebook's manual order, with a mark on notes
// that have linked items. The title row has the Notebooks button and the
// category filter (spec pim-navigation "Notebooks button and category
// filter").
// Show... offers moving notes: tap a note, then Up, Down or To top.
class NotesListScreen final : public PimListScreen {
 public:
  NotesListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  uint8_t actionCount() const override { return 3; }  // arranging: Back ends it
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;
  void onNotebookChanged() override;
  bool showsNotebooksButton() const override { return true; }
  const char* pickerLabel() const override { return categoryLabel(); }
  void onNotebookPicker() override { pickCategoryFilter(); }
  bool onBack() override;
  bool backEnabled() const override;

  uint32_t listCount() const override { return static_cast<uint32_t>(rows.size()); }
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override { return rows[index].id; }
  const char* emptyText() const override;

 private:
  struct NoteRow {
    pim::RecordId id{};
    pim::RecordId notebook{};
    pim::PString title;
    bool linked = false;
  };

  // Loop task: reads the store, then swaps the rows in under RenderLock.
  // `select` (if listed) becomes the selected note and its page is shown.
  void loadNotes(const pim::RecordId& select, bool restorePage);
  void move(pim::ui::NoteMove move);
  void setArranging(bool on);

  // Read by the render task under RenderLock.
  pim::PVector<NoteRow> rows;
  bool arranging = false;    // moving notes: taps select, actions move
  int32_t selectedRow = -1;  // while arranging
};

#endif  // CROSSPDA_PIM
