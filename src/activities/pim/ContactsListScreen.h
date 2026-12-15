#pragma once

#if CROSSPDA_PIM

#include <PimContacts.h>

#include "PimListScreen.h"

// The Contacts list (spec pim-item-screens "Contacts list"): "Smith, Bob"
// with the company on the right, by last name, then first name, and a strip
// of letter pairs down the right edge that jumps to the pair's first name
// (owner, 2026-12-09; design D29). Every notebook is shown; the title row
// has the category filter (design D40).
class ContactsListScreen final : public PimListScreen {
 public:
  ContactsListScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  uint8_t actionCount() const override { return 2; }
  const char* actionLabel(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;
  void onNotebookChanged() override;
  const char* pickerLabel() const override { return categoryLabel(); }
  void onNotebookPicker() override { pickCategoryFilter(); }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;

  uint32_t listCount() const override { return static_cast<uint32_t>(rows.size()); }
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override { return rows[index].id; }
  const char* emptyText() const override;

 private:
  static constexpr freeink::ui::ActionId kLetterAction = kFirstListAction;

  struct ContactRow {
    pim::RecordId id{};
    pim::PString name;     // "Smith, Bob"
    pim::PString company;  // read from the card when its page is shown; kept after
  };

  // Loop task: reads the store, then swaps the rows in under RenderLock.
  // `select` (if listed) has its page shown.
  void loadContacts(const pim::RecordId& select, bool restorePage);
  // Reads the page's companies from their cards.
  void beforePage(uint32_t top) override;
  static void onLetter(const freeink::ui::ActionEvent& event, void* user);

  // Read by the render task under RenderLock.
  pim::PVector<ContactRow> rows;
  pim::PVector<char> letters;  // each row's letter, for the strip
};

#endif  // CROSSPDA_PIM
