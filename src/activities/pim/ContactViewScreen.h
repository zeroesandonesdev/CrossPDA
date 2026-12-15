#pragma once

#if CROSSPDA_PIM

#include <PimContacts.h>

#include <atomic>
#include <functional>

#include "PimRecordScreen.h"

// One contact (spec pim-item-screens "Contact view shows labels"): the name,
// then every field with a value and its label ("Company:", "Mobile:",
// "Postcode:", custom fields under their shared labels), the notes and the
// linked items. Pages turn with the arrows or the side buttons (owner,
// 2026-12-10; design D30). Fields are changed from Details or by tapping
// their line (design D31, D40).
class ContactViewScreen final : public PimRecordScreen {
 public:
  ContactViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                    pim::ui::AppSlot app);

 protected:
  const char* title() const override;
  void onNew() override;
  void onDetails() override;
  void reload() override { load(); }
  void onEnterScreen() override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void renderOverlay() override {
    PimRecordScreen::renderOverlay();
    drawn = true;
  }

 private:
  static constexpr freeink::ui::ActionId kFieldAction = kFirstScreenAction;
  static constexpr int16_t kNameLine = -1;  // kFieldAction value of the name

  // Loop task: reads the contact, then swaps its texts in under RenderLock.
  void load();
  const char* lineLabel(const pim::ui::ContactLine& line) const;
  static void onEvent(const freeink::ui::ActionEvent& event, void* user);

  // Editing (loop task): the shared contact settings (design D31, D33).
  void editLine(int16_t line);  // a tapped field line, or kNameLine

  // Read by the render task under RenderLock.
  pim::PString name;
  pim::PVector<pim::ui::ContactLine> lines;
  pim::PString notes;
  pim::PString customLabels[4];  // the store's, or "Custom N"
  std::atomic<bool> drawn{false};
  // Render task only: this drawing's blocks and pages.
  pim::PVector<pim::ui::ViewBlock> blocks;
  pim::PVector<uint16_t> starts;
};

#endif  // CROSSPDA_PIM
