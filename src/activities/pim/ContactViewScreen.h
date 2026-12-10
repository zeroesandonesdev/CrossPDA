#pragma once

#if CROSSPDA_PIM

#include <PimContacts.h>

#include <atomic>
#include <functional>

#include "PimRecordScreen.h"

// One contact (spec pim-item-screens "Contacts list", "Opening a record
// shows its content first"): the name, company and job, then every field
// with a value in a label column, custom fields under their shared labels,
// the notes and linked items. Pages turn with the up/down arrows or the
// side buttons (owner, 2026-12-10; design D30). Fields are changed from
// Details or by tapping their line (design D31).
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
  bool onButtonAction(pim::ui::ButtonAction action) override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void renderOverlay() override { drawn = true; }

 private:
  static constexpr freeink::ui::ActionId kPageAction = kFirstScreenAction;
  static constexpr freeink::ui::ActionId kFieldAction = kFirstScreenAction + 1;
  static constexpr int16_t kNameLine = -1;  // kFieldAction value of the name and subtitle

  // Loop task: reads the contact, then swaps its texts in under RenderLock.
  void load();
  void turnPage(int delta);
  const char* lineLabel(const pim::ui::ContactLine& line) const;
  static void onEvent(const freeink::ui::ActionEvent& event, void* user);

  // Editing (loop task): the shared contact settings (design D31, D33),
  // then Add note.
  static constexpr uint8_t kAddNotePart = 0;
  void editPart(uint8_t part) override;
  void editLine(int16_t line);  // a tapped field line, or kNameLine

  // Read by the render task under RenderLock.
  pim::PString name;
  pim::PString subtitle;
  pim::PVector<pim::ui::ContactLine> lines;
  pim::PString notes;
  pim::PString customLabels[4];  // the store's, or "Custom N"
  uint16_t page = 0;             // written by the loop task under RenderLock
  // Written by the render task: how many pages the last drawing had.
  std::atomic<uint16_t> pageCount{1};
  std::atomic<bool> drawn{false};
};

#endif  // CROSSPDA_PIM
