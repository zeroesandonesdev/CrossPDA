#pragma once

#if CROSSPDA_PIM

#include <PimSearchResults.h>

#include "PimListScreen.h"

// Global search results (spec pim-navigation "Global search", design D34):
// PIM_SERVICE.searchQuery()'s hits under a heading per role, title matches
// first. A tap opens the item; Back returns here. Projects show their
// status and target date (pim-projects D11).
class SearchResultsScreen final : public PimListScreen {
 public:
  SearchResultsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app);

 protected:
  const char* title() const override { return heading; }
  bool filtersByNotebook() const override { return false; }
  uint8_t actionCount() const override { return 1; }
  const char* actionLabel(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;

  uint32_t listCount() const override { return static_cast<uint32_t>(rows.size()); }
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override { return rows[index].id; }  // zero for a heading
  pim::RecordId pageAnchor(uint32_t top) const override;
  bool alignedPages() const override { return true; }
  const char* emptyText() const override;

 private:
  // At most this many rows are kept (the store's search itself is not capped).
  static constexpr size_t kMaxResults = 200;

  char heading[48] = "";
  // Read by the render task under RenderLock.
  pim::PVector<pim::ui::SearchRow> rows;
  // The project rows' status and target date, from their summaries; the
  // Projects group is one run of rows starting at projectsFrom.
  struct ProjectDetail {
    char text[48];
  };
  pim::PVector<ProjectDetail> details;
  uint32_t projectsFrom = 0;
};

#endif  // CROSSPDA_PIM
