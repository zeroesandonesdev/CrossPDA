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
  static const char* phoneLabel(uint8_t label);
  static const char* emailLabel(uint8_t label);
  static void onEvent(const freeink::ui::ActionEvent& event, void* user);

  // Editing (loop task). Each change is saved at once (design D28).
  enum class EditPart : uint8_t {
    FirstName,
    LastName,
    Company,
    JobTitle,
    Phones,
    Emails,
    Address,
    Birthday,
    Anniversary,
    Custom,
    CustomLabels,
    AddNote,
    Link
  };  // Details order; the name menu uses the first four
  static const char* partLabel(EditPart part);
  void edit(EditPart part);
  void editLine(int16_t line);  // a tapped field line, or kNameLine
  // The keyboard starting with `current`; `set` puts the trimmed typing
  // (maybe empty) into the contact (false: nothing to save). With `name`
  // (a name or the company), the title is then rebuilt (core D4); with no
  // name or company left, a message says so and nothing is saved.
  void typeField(const char* title, const pim::PString& current,
                 std::function<bool(pim::Item&, const pim::PString&)> set, bool name = false);
  void editLabelledList(bool email);
  void editLabelled(bool email, uint8_t index);
  void pickLabel(bool email, uint8_t current, std::function<void(uint8_t)> onPicked);
  void editAddress();
  void editDate(bool birthday);
  void typeDate(bool birthday);
  void editCustomField(uint8_t index);
  void editCustomLabels();

  pim::Item card;  // loop task: the contact as loaded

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
