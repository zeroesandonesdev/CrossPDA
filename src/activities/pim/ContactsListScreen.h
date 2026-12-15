#pragma once

#if CROSSPDA_PIM

#include <PimContacts.h>

#include "PimListScreen.h"

// The Contacts list (spec pim-item-screens "Contacts list"): "Smith, Bob"
// with the company on the right, by last name, then first name, and an index
// down the right edge (design D40): letter groups A-B to W-X, then YZ# (Y, Z,
// digits and symbols). Tapping
// a group lists only its contacts and splits the index into its letters;
// tapping a letter lists only that letter (again: the group); Back returns
// to the group, then to all. Every notebook is shown; the title row has the
// category filter.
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
  bool onBack() override;
  // Back also leaves a chosen group or letter, with nothing behind in the history.
  bool backEnabled() const override { return group != pim::ui::kAllGroups || PimListScreen::backEnabled(); }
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
  // A tapped index cell: a group, or one of the chosen group's letters.
  void chooseIndex(int16_t cell);
  // The group and letter, kept in the history so Back returns to them.
  int64_t anchorTime() const override;
  void saveIndexChoice();
  static void onLetter(const freeink::ui::ActionEvent& event, void* user);

  // Read by the render task under RenderLock.
  pim::PVector<ContactRow> rows;
  uint8_t group = pim::ui::kAllGroups;  // the group listed; written by the loop task under RenderLock
  char onlyLetter = '\0';               // and the letter, once one is chosen
  uint16_t groupsPresent = 0;           // bit per group with a contact (in the category)
  uint32_t lettersPresent = 0;          // bit per letter, 'A' = bit 0, '#' = bit 26
};

#endif  // CROSSPDA_PIM
