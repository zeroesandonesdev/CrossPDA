#pragma once

#if CROSSPDA_PIM

#include "PimRecordScreen.h"

// One project (pim-projects design D11): the name in the title row, then
// the summary block (status, priority, start and target dates), read from
// the card. A project that is gone or in the Trash shows a short message.
// For now the action bar has Back only; the tabs, the Overview's sections
// and the record bar (New, Delete, Details) come with task 4.2.
class ProjectViewScreen final : public PimRecordScreen {
 public:
  ProjectViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& project,
                    pim::ui::AppSlot app);

 protected:
  const char* title() const override;
  uint8_t actionCount() const override { return 0; }  // Back only until 4.2 adds the record bar
  void onNew() override {}
  void onDetails() override {}
  void reload() override { load(); }
  void onEnterScreen() override { load(); }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  // Render task: the summary block at the top of `area`; returns its height.
  int16_t drawSummary(UiScreen& screen, freeink::ui::Rect area);

 private:
  static constexpr size_t kLines = 4;
  static constexpr size_t kValueSize = 32;

  // Loop task: reads the card, then swaps the text in under RenderLock.
  void load();

  // Read by the render task under RenderLock.
  pim::PString name;
  char values[kLines][kValueSize] = {};
};

#endif  // CROSSPDA_PIM
