#pragma once

#if CROSSPDA_PIM

#include <PimContacts.h>
#include <PimEventEdit.h>
#include <PimLinks.h>
#include <PimTaskEdit.h>

#include <functional>

#include "PimEditorActivity.h"
#include "PimNavigation.h"
#include "PimScreen.h"

// Base of the record views (spec pim-item-screens "Record action bar"): New,
// Delete and Details for the item `item`, after Back. It also draws the
// item's linked items ("Linked items are on the view, never in a menu"),
// each opening with one tap.
class PimRecordScreen : public PimScreen {
 public:
  // "Note", "Task", "Event" or "Contact".
  static const char* roleLabel(uint8_t role);
  // The view that shows `role`.
  static PimNavigation::ScreenKind viewOf(uint8_t role);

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
  // Link in Details (spec "Link offers New and Existing", design D40): New
  // (a note, task or event linked to this record) or Existing (the link
  // search). Loop task.
  void showLink();
  // Long presses reach the linked rows (Modify link); every other control
  // takes them as taps (PimScreen::loop()).
  bool usesLongPress() const override { return true; }

  // ---- Details (spec "Details menu for settings and links", design D33) ----
  // A Details line. Parts below kRolePart are the view's own and go to
  // editPart(); role settings and the shared lines are handled here.
  struct DetailsEntry {
    const char* label;
    uint8_t part;
  };
  static constexpr uint8_t kRolePart = 100;
  static constexpr size_t kMaxDetails = 24;
  // The view's own lines, then Move, Category (notes and contacts), Link, a
  // settings line for each other role the item has, Private and Copy (design
  // D40). `view` is the view's role (one role). Loop task.
  void showDetails(uint8_t view, const DetailsEntry* own, size_t count);
  virtual void editPart(uint8_t /*part*/) {}
  // Appends `role`'s settings to `out` (room for 11); returns how many. A
  // subtask has no Category: it follows its parent's (design D27, D40).
  size_t addRoleSettings(uint8_t role, DetailsEntry* out) const;

  // ---- Saving (loop task) ----
  // Re-reads the item, lets `change` edit it (false: nothing to save),
  // saves the whole item (a message if that fails) and calls reload(). Runs
  // at once. For what belongs to the item: task and contact fields, roles,
  // notebook, repeat.
  void saveItem(const std::function<bool(pim::Item&)>& change);
  // For what the view shows of one date: the event view of a series first
  // asks "Only <date>" or "All dates" (spec "Changing a repeating event asks
  // what to change"), so `change` must not refer to locals. Otherwise
  // saveItem().
  virtual void saveShown(std::function<bool(pim::Item&)> change);
  // The keyboard, starting with `current`; an empty typing changes nothing.
  void editTitle(const pim::PString& current);
  // Does not repeat, every day ... every year, then "Custom repeat" if
  // `current` is a rule set elsewhere, which is kept if chosen.
  void pickRepeat(pim::ui::RepeatChoice current, std::function<void(pim::ui::RepeatChoice)> onPicked);
  static const char* repeatLabel(pim::ui::RepeatChoice choice);

  // ---- Event settings (PimRecordSettings.cpp) ----
  // The event date Date starts from: the event view's shown occurrence,
  // otherwise the item's start.
  virtual uint32_t eventDate() const;
  // Moves the event shown on `eventDate()` to `date`; a series moves every
  // date by the same calendar step. The event view asks which dates first.
  virtual void moveEventTo(uint32_t date);
  // Moves the whole event, or series, from `from` to `date`.
  void moveWholeEvent(uint32_t from, uint32_t date);
  // Edits work in the event's own time zone (design D19). The zone's table
  // name when the event's times read differently on this device at
  // `eventDate()`, to label menus and dates with; otherwise null.
  const char* eventZoneShown() const;
  // Today in the event's own zone, for Today, Tomorrow and In a week.
  uint32_t eventToday() const;
  // `date`, short, then the zone when eventZoneShown() names one.
  void eventDayLabel(uint32_t date, char* out, size_t size) const;

  // ---- Contact settings used by the contact view's taps (PimRecordContact.cpp) ----
  enum class ContactPart : uint8_t {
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
    CustomLabels
  };  // the first four also make the name menu
  static const char* contactPartLabel(ContactPart part);
  void editContactPart(ContactPart part);
  void editLabelled(bool email, uint8_t index);  // one phone or email
  void editAddress();
  void editContactDate(bool birthday);
  void editCustomField(uint8_t index);
  static const char* phoneLabel(uint8_t label);
  static const char* emailLabel(uint8_t label);
  // The store's four custom field labels, "Custom N" where one isn't set.
  static void customLabelTexts(pim::PString (&out)[4]);
  // A contact line's label; `custom` is from customLabelTexts().
  static const char* contactLineLabel(const pim::ui::ContactLine& line, const pim::PString (&custom)[4]);

  const pim::RecordId item;
  pim::RecordId notebook;  // loop task: where New puts a new item
  bool found = false;      // the item exists; written under RenderLock

 private:
  // ---- Details: role settings and the shared lines (PimRecordSettings.cpp) ----
  enum class TaskPart : uint8_t { DueDate, Priority, Repeat, Category };
  enum class EventPart : uint8_t { Date, Time, Repeat, Location, Category };
  // Part numbers: each role's settings from kRolePart, then the shared lines.
  static constexpr uint8_t kTaskPart = kRolePart;          // + TaskPart
  static constexpr uint8_t kEventPart = kRolePart + 10;    // + EventPart
  static constexpr uint8_t kContactPart = kRolePart + 20;  // + ContactPart
  enum SharedPart : uint8_t {
    kLinkPart = kRolePart + 40,
    kMovePart,
    kCategoryPart,
    kTaskSettings,
    kEventSettings,
    kContactSettings,
    kPrivatePart,
    kCopyPart,
  };
  static_assert(kEventPart + static_cast<uint8_t>(EventPart::Category) < kContactPart, "event parts overlap");
  static_assert(kContactPart + static_cast<uint8_t>(ContactPart::CustomLabels) < kLinkPart, "contact parts overlap");
  void runPart(uint8_t view, uint8_t part);
  void togglePrivateItem();
  // Copy (design D38): the item's text on the clipboard, as `view` shows it.
  void copyText(uint8_t view);
  void showRoleSettings(uint8_t role);
  // Move: Move to notebook or New notebook.
  void showMove();
  void pickNotebook();
  void newNotebookForItem();
  void moveToNotebook(const pim::RecordId& to);
  void editTaskPart(TaskPart part);
  void editDueDate();
  void typeDueDate(uint32_t shown);
  void editCategory();
  void typeCategory();
  void chooseCategory();
  // The category for the item and, for a task, its subtasks; empty removes it.
  void setItemCategory(pim::PString name);
  void editEventPart(EventPart part);
  void editEventTime();
  void editLocation();

  // ---- Contact editing (PimRecordContact.cpp) ----
  // Reads the item as a contact (false: gone or not a contact).
  bool loadContact(pim::Item& contact) const;
  // The keyboard starting with `current`; `set` puts the trimmed typing
  // (maybe empty) into the contact (false: nothing to save). With `name`
  // (a name or the company), the title is then rebuilt (core D4); with no
  // name or company left, a message says so and nothing is saved.
  // Postcodes and phones turn `typingAids` off; `field` gives phones the
  // number pad and emails their suggestions.
  void typeContactField(const char* title, const pim::PString& current,
                        std::function<bool(pim::Item&, const pim::PString&)> set, bool name = false,
                        bool typingAids = true, PimEditorActivity::Field field = PimEditorActivity::Field::Text);
  void editLabelledList(bool email);
  void pickContactLabel(bool email, uint8_t current, std::function<void(uint8_t)> onPicked);
  void typeContactDate(bool birthday);
  void editCustomLabels();

  // ---- Linked items and Link (PimRecordScreen.cpp) ----
  // Kept high, clear of the views' own ids.
  static constexpr freeink::ui::ActionId kLinkedAction = kFirstScreenAction + 15;
  static constexpr int16_t kMoreLinked = -1;  // tap value of the "N more" row
  struct LinkedRow {
    pim::RecordId id;
    uint8_t role = 0;
    pim::PString title;
  };
  // Opens the view of `role` (the row's main role).
  void openLinked(const pim::RecordId& id, uint8_t role);
  void showAllLinked();
  // Link, New: New note, New task or New event, made in the record's
  // notebook, linked to it and opened.
  void newLinked();
  // Modify link: Remove link (both items kept) or Edit link (opens it).
  void modifyLink(const pim::RecordId& id, uint8_t role);
  // Links `chosen` to this record and shows it.
  void linkHere(const pim::RecordId& chosen);
  // The link search screen (D36) for items with one of `roles` (0: any,
  // with tabs) that can be linked; `onChosen` runs with the item tapped.
  void chooseItem(const char* title, uint8_t roles, std::function<void(const pim::RecordId&)> onChosen);
  static void onLinkedEvent(const freeink::ui::ActionEvent& event, void* user);

  pim::PVector<LinkedRow> linked;  // read by the render task under RenderLock
};

#endif  // CROSSPDA_PIM
