#pragma once

#if CROSSPDA_PIM

#include <PimLinks.h>
#include <PimTaskEdit.h>

#include <functional>

#include "PimScreen.h"

// Base of the record views (spec pim-item-screens "Record action bar"): New,
// Delete and Details for the item `item`, after Back. It also draws the
// item's linked items ("Linked items are on the view, never in a menu"),
// each opening with one tap.
class PimRecordScreen : public PimScreen {
 protected:
  PimRecordScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app,
                  const pim::RecordId& item);

  enum RecordAction : uint8_t { kNew, kDelete, kDetails };

  bool filtersByNotebook() const override { return false; }
  uint8_t actionCount() const override { return 3; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  virtual void onNew() = 0;
  virtual void onDetails() = 0;
  // Reads the item again, linked items included, and redraws. Loop task.
  virtual void reload() = 0;

  // Delete: asks first, naming what happens to linked items and the 30 days
  // in Trash, then moves the item to Trash and goes Back.
  virtual void confirmDelete();

  // Linked items. loadLinked() reads them (loop task, takes RenderLock);
  // linkedHeight() and drawLinked() run on the render task. Call
  // registerLinked() from onEnterScreen(). The rows use 1 of the 6 handlers
  // and up to kMaxLinkedRows tap areas (the task view then uses all 6
  // handlers).
  static constexpr uint8_t kMaxLinkedRows = 3;
  void registerLinked();
  void loadLinked();
  int16_t linkedHeight() const;
  void drawLinked(UiScreen& screen, freeink::ui::Rect area);
  // Add note (task Details): a new note attached to this item, or a recent
  // existing one. Loop task.
  void addNote();

  // Details choices shared by the task and event views; each saves at once
  // (design D28). saveChange() re-reads the item, lets `change` edit it
  // (false: nothing to save), saves it and calls reload(). Loop task. A
  // view may ask first, so `change` must not refer to locals.
  virtual void saveChange(std::function<bool(pim::Item&)> change);
  // The keyboard, starting with `current`; an empty typing changes nothing.
  void editTitle(const pim::PString& current);
  // Does not repeat, every day ... every year, then "Custom repeat" if
  // `current` is a rule set elsewhere, which is kept if chosen.
  void pickRepeat(pim::ui::RepeatChoice current, std::function<void(pim::ui::RepeatChoice)> onPicked);
  static const char* repeatLabel(pim::ui::RepeatChoice choice);

  const pim::RecordId item;
  pim::RecordId notebook;  // loop task: where New puts a new item
  bool found = false;      // the item exists; written under RenderLock

 private:
  // Kept high, clear of the views' own ids.
  static constexpr freeink::ui::ActionId kLinkedAction = kFirstScreenAction + 15;
  static constexpr int16_t kMoreLinked = -1;  // tap value of the "N more" row
  struct LinkedRow {
    pim::RecordId id;
    uint8_t role = 0;
    bool opens = false;  // a note, task or event; contacts have no view yet
    pim::PString title;
  };
  void openLinked(const pim::RecordId& id);
  void showAllLinked();
  void attachExisting();
  static void onLinkedEvent(const freeink::ui::ActionEvent& event, void* user);

  pim::PVector<LinkedRow> linked;  // read by the render task under RenderLock
};

#endif  // CROSSPDA_PIM
