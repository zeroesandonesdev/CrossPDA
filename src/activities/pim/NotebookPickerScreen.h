#pragma once

#if CROSSPDA_PIM

#include <PimNotebookPicker.h>

#include <atomic>

#include "PimScreen.h"

// The notebook picker (spec pim-navigation): All, recent and pinned
// notebooks, then the tree one level at a time, one page per screen. Opened
// over an app's screen; picking sets that app's notebook and closes it. A
// long press on a notebook pins or unpins it.
class NotebookPickerScreen final : public PimScreen {
 public:
  NotebookPickerScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  uint8_t actionCount() const override { return actions; }
  const char* actionLabel(uint8_t index) const override;
  void onAction(uint8_t index) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;
  bool onBack() override;
  bool backEnabled() const override { return true; }  // up a level, or close
  bool usesLongPress() const override { return true; }

 private:
  // Loop task: reads the store, then swaps the rows in under RenderLock.
  void showLevel(const pim::RecordId& level);
  void pick(const pim::RecordId& notebook);
  void turnPage(int delta);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);

  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;

  // Read by the render task under RenderLock; written by the loop task under it.
  pim::PVector<pim::ui::PickerRow> rows;
  pim::RecordId level{};
  uint16_t page = 0;
  uint16_t pageCount = 1;
  uint8_t rowsPerPage = 1;
  uint8_t actions = 0;  // 2 (Previous, Next) when there is more than one page
  // Set when the rows change; row taps are ignored until they are drawn, as
  // tap areas still carry the old rows' indexes.
  std::atomic<bool> rowsDrawn{false};
};

#endif  // CROSSPDA_PIM
