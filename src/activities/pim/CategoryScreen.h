#pragma once

#if CROSSPDA_PIM

#include <atomic>
#include <memory>

#include "PimScreen.h"

// Details, Category, Existing category (spec pim-item-screens "Categories in
// every app", design D40): a search row, then the categories by name, or
// those matching what was typed, a page at a time. A tap writes the
// category's tag to `choice` and closes the screen; Back closes it without one.
class CategoryScreen final : public PimScreen {
 public:
  CategoryScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app,
                 std::shared_ptr<pim::RecordId> choice);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  uint8_t actionCount() const override { return pageCount > 1 ? 2 : 0; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override { return index == 0 ? page > 0 : page + 1 < pageCount; }
  void onAction(uint8_t index) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;
  bool onBack() override;
  bool backEnabled() const override { return true; }

 private:
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;
  static constexpr freeink::ui::ActionId kSearchAction = kFirstScreenAction + 1;
  // With the strip, Back, paging and search: 22 of the 36 tap areas.
  static constexpr uint8_t kMaxRowsPerPage = 11;

  // Loop task: reads the categories for the query, then swaps the rows in
  // under RenderLock, on the first page.
  void load();
  void typeQuery();
  void turnPage(int delta);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onSearchEvent(const freeink::ui::ActionEvent& event, void* user);

  std::shared_ptr<pim::RecordId> choice;
  uint8_t rowsPerPage = 1;

  // Written on the loop task under RenderLock; read by the render task.
  pim::PString query;
  pim::PVector<pim::RecordId> ids;
  pim::PVector<pim::PString> names;  // one per id
  uint16_t page = 0;
  uint16_t pageCount = 1;
  // Row taps are ignored until the new rows are drawn, as tap areas still
  // carry the old rows' indexes.
  std::atomic<bool> rowsDrawn{false};
};

#endif  // CROSSPDA_PIM
