#pragma once

#if CROSSPDA_PIM

#include <atomic>
#include <memory>

#include "PimScreen.h"

// Choosing an item to link (spec pim-item-screens "Choosing an item to link
// is a search", design D36): a search row, the role tabs, then the items of
// the tab that can be linked to `record`, most recently changed first, or
// those matching what was typed. Opened over a record's view; a tap writes
// the item to `choice` and closes it.
class LinkSearchScreen final : public PimScreen {
 public:
  // `roles` 0: all four tabs, starting on Notes; one role: only its tab.
  // `leaveOutLinked` false: only `record` itself is left out (Share, Add to).
  // `startRole`: with all four tabs, the tab shown first (0: Notes).
  LinkSearchScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app, const char* heading,
                   const pim::RecordId& record, uint8_t roles, std::shared_ptr<pim::RecordId> choice,
                   bool leaveOutLinked = true, uint8_t startRole = 0);

 protected:
  const char* title() const override { return heading; }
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
  static constexpr freeink::ui::ActionId kTabAction = kFirstScreenAction + 2;
  // With the strip, Back, paging, search and tabs: 23 of the 36 tap areas.
  static constexpr uint8_t kMaxRowsPerPage = 10;
  static constexpr size_t kMaxItems = 200;  // kept per tab or search

  // Loop task: reads the store for the tab and query, then swaps the rows
  // in under RenderLock, on the first page.
  void load();
  void typeQuery();
  void turnPage(int delta);
  uint8_t tabRole() const;
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onSearchEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onTabEvent(const freeink::ui::ActionEvent& event, void* user);

  char heading[48] = "";
  pim::RecordId record{};
  uint8_t roles = 0;
  bool leaveOutLinked = true;
  std::shared_ptr<pim::RecordId> choice;
  uint8_t rowsPerPage = 1;

  // Written on the loop task under RenderLock; read by the render task.
  pim::PString query;
  uint8_t tab = 0;  // index into the tabs, when all four are shown
  pim::PVector<pim::RecordId> ids;
  pim::PVector<pim::PString> titles;  // one per id
  uint16_t page = 0;
  uint16_t pageCount = 1;
  // Row taps are ignored until the new rows are drawn, as tap areas still
  // carry the old rows' indexes.
  std::atomic<bool> rowsDrawn{false};
};

#endif  // CROSSPDA_PIM
