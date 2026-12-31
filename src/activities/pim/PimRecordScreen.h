#pragma once

#if CROSSPDA_PIM

#include <EpdFontFamily.h>
#include <PimContacts.h>
#include <PimEventEdit.h>
#include <PimLinks.h>
#include <PimTaskEdit.h>
#include <PimViewPages.h>
#include <PimViewSelection.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <string>
#include <utility>
#include <vector>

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
  // While a word is selected: Copy, Share and Look Up (with a dictionary).
  uint8_t actionCount() const override { return selection.active && !hasDictionary ? 2 : 3; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  virtual void onNew() = 0;
  virtual void onDetails() = 0;
  // Whether this record is private (its own flag or its series'): its
  // editors then keep Look Up out of the vocabulary history. Loop task.
  bool recordPrivate() const;
  // Reads the item again, linked items included, and redraws. Loop task.
  virtual void reload() = 0;
  // A sync changed the store: the view shows what is stored now.
  void onStoreChanged() override { reload(); }

  // Delete: asks first, naming what happens to linked items and the 30 days
  // in Trash, then moves the item to Trash and goes Back.
  virtual void confirmDelete();
  // The sentence after the Trash one in Delete's question (empty: none);
  // by default, what happens to the linked items.
  virtual void deleteEffectSentence(char* out, size_t size) const;

  // Linked items, after a "Projects:" row naming the item's projects
  // (pim-projects D11) and a note's attachments, first (D7). loadLinked() reads them (loop task, takes
  // RenderLock); linkedHeight() and drawLinked() run on the render task.
  // Call registerLinked() from onEnterScreen(). The rows use 1 of the 6
  // handlers and up to kMaxLinkedRows + 1 tap areas (the task view then
  // uses all 6 handlers).
  static constexpr uint8_t kMaxLinkedRows = 3;
  void registerLinked();
  void loadLinked();
  int16_t linkedHeight() const;
  uint8_t linkedTaps() const {
    return static_cast<uint8_t>(std::min<size_t>(linked.size(), kMaxLinkedRows) + (projectIds.empty() ? 0 : 1));
  }
  void drawLinked(UiScreen& screen, freeink::ui::Rect area);
  // Link in Details (spec "Link offers New and Existing", design D40): New
  // (a note, task or event linked to this record) or Existing (the link
  // search). Loop task.
  void showLink();
  // Link, New: New note, New task or New event, made in the record's
  // notebook (a task in none), linked to it and opened. Link, Existing: links `chosen` to
  // this record and shows it. A project overrides both: the item joins it
  // (pim-projects D18).
  virtual void newLinked();
  virtual void linkHere(const pim::RecordId& chosen);
  // The bar's New is Link (a project, D18); on in a view opened over Share,
  // where Link goes straight to the search.
  virtual bool linkInNew() const { return false; }
  // The link search screen (D36) for items with one of `roles` (0: any,
  // with tabs) that can be linked; `onChosen` runs with the item tapped.
  // `startRole`: with tabs, the tab shown first.
  void chooseItem(const char* title, uint8_t roles, std::function<void(const pim::RecordId&)> onChosen,
                  uint8_t startRole = 0);
  // Long presses reach the linked rows (Modify link); every other control
  // takes them as taps (PimScreen::loop()).
  // Not while a handle is dragged: a long press would end the contact unseen.
  bool usesLongPress() const override { return !dragging; }

  // ---- Pages and labelled lines (design D40; 19.5: every view whose content
  // runs over pages with Previous and Next) ----
  // Call registerPages() from onEnterScreen(): it takes 1 handler and
  // returns to the page a followed link left. The side buttons turn pages.
  static constexpr int16_t kViewSide = 16;
  static constexpr int16_t kViewTop = 12;
  static constexpr int16_t kViewGap = 8;
  static constexpr int16_t kLabelWidth = 136;
  static constexpr int16_t kMinLineHeight = 40;  // + kViewGap: a tappable line's 48 px  // "Anniversary:", "Event time:" in the small font
  static constexpr uint8_t kContentTaps = 26;  // UiAppHost's tap areas left by the frame
  void registerPages();
  bool onButtonAction(pim::ui::ButtonAction action) override;
  // Render task: splits `blocks` into pages under a head of `headHeight` and
  // `headTaps` (page 1 only), leaving room for the arrows when there are
  // several; `starts` has room for count + 1. Returns the page to show and
  // sets `pages`.
  uint16_t layoutPages(const pim::ui::ViewBlock* blocks, size_t count, freeink::ui::Rect content, int16_t headHeight,
                       uint8_t headTaps, uint16_t* starts, uint16_t& pages);
  // Render task: "2/3" and the arrows at the bottom right (owner, 2026-12-10).
  void drawPageArrows(UiScreen& screen, freeink::ui::Rect content, uint16_t shown, uint16_t pages);
  // Render task, for a view that pages itself in place of layoutPages():
  // how many pages the page turns go through.
  void setPageCount(uint16_t pages) { pageCount = std::max<uint16_t>(pages, 1); }
  // Turns `delta` pages and keeps the page in the history anchor's time for
  // Back; false, and nothing changes, past the first or last. Loop task.
  bool turnPage(int delta);
  // Today's local date, or 0 without a trusted clock.
  static uint32_t todayOrZero();
  // Render task: "Label:" in small text on the value's baseline, then the value.
  void drawLabelled(UiScreen& screen, freeink::ui::Rect row, const char* label, const char* value);
  // Render task: `text` wrapped to `width` in the small font into
  // `noteLines` (at most kMaxNoteLines), for blocks of one line each.
  static constexpr size_t kMaxNoteLines = 400;
  void wrapNotes(UiScreen& screen, const pim::PString& text, int16_t width);
  void drawNoteLine(UiScreen& screen, freeink::ui::Rect row, const pim::PString& text, size_t line);
  pim::PVector<pim::ui::TextLine> noteLines;  // render task only; a last line past the limit reads "..."
  // Render task only: what `noteLines` was wrapped from, so a redraw doesn't measure again.
  size_t wrappedSize = SIZE_MAX;
  uint32_t wrappedHash = 0;
  int16_t wrappedWidth = -1;
  // The page shown; written by the loop task under RenderLock.
  uint16_t viewPage = 0;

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
  // D40). A project has no Move or Link (pim-projects D11). `view` is the
  // view's role (one role). Loop task.
  void showDetails(uint8_t view, const DetailsEntry* own, size_t count);
  virtual void editPart(uint8_t /*part*/) {}
  // Appends `role`'s settings to `out` (room for 11); returns how many. A
  // subtask has no Category: it follows its parent's (design D27, D40).
  // `taskView`: the task view's own Details, which also set or remove the
  // event time (tasks-without-notebooks D3).
  size_t addRoleSettings(uint8_t role, DetailsEntry* out, bool taskView = false) const;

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
  // Every X day (design D40) asks the days, ticked from `weekdays` (bit 0 =
  // Monday; 0: `due`'s weekday), and passes them with Weekdays.
  void pickRepeat(pim::ui::RepeatChoice current, uint8_t weekdays, uint32_t due,
                  std::function<void(pim::ui::RepeatChoice, uint8_t)> onPicked);
  static const char* repeatLabel(pim::ui::RepeatChoice choice);
  // The repeat as a view shows it: the label, or "Mon, Thu" for Every X day.
  static void repeatText(const pim::PString& rule, uint32_t due, char* out, size_t size);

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
  // The owner's Details list (design D40); Custom field lists the four
  // fields and Custom labels.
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
    Postcode,
    Custom
  };  // the first four also make the name menu
  static const char* contactPartLabel(ContactPart part);
  void editContactPart(ContactPart part);
  void editLabelled(bool email, uint8_t index);  // one phone or email
  void editAddress();
  void editPostcode();
  void editContactDate(bool birthday);
  void editCustomField(uint8_t index);
  static const char* phoneLabel(uint8_t label);
  static const char* emailLabel(uint8_t label);
  // The store's four custom field labels, "Custom N" where one isn't set.
  static void customLabelTexts(pim::PString (&out)[4]);
  // A contact line's label; `custom` is from customLabelTexts().
  static const char* contactLineLabel(const pim::ui::ContactLine& line, const pim::PString (&custom)[4]);

  // ---- Task and event settings, for Details and the views' taps ----
  enum class TaskPart : uint8_t { DueDate, Priority, Repeat, Category, SkipMissed, EventTime, RemoveEventTime };
  enum class EventPart : uint8_t { EventTime, Repeat, Location, Category };
  void editTaskPart(TaskPart part);
  void editEventPart(EventPart part);
  void editCategory();
  // A date's quick choices (design D40): Today, Tomorrow, Week today, Other
  // date... (the date picker at `shown`) and, with `noneLabel`, that choice
  // giving 0. `onDate` isn't called while today is unknown. Loop task.
  void pickQuickDate(const char* title, uint32_t shown, const char* noneLabel, std::function<void(uint32_t)> onDate);

  const pim::RecordId item;
  pim::RecordId notebook;  // loop task: where New puts a new item
  bool found = false;      // the item exists; written under RenderLock

  // ---- Selecting text (design D40; spec pim-text-entry "Selecting text") ----
  // A long press on a word of the title, a line's value or the notes selects
  // it, with a handle at each end to drag; a long press on another word of
  // the same block extends to it. A selection stays in its block: the title,
  // one line's value, or the notes (or a note's body). The action bar then
  // shows Copy, Share and Look Up; Back, a page turn or a tap on the content
  // ends it, and that tap does nothing else (owner, 2026-12-15).
  // The views name the text they draw (render task): `text` drawn with
  // renderer.drawText() at (x, y), or with the UI target in `rect` (one
  // line, left aligned). Spans of a group that follow one another form one
  // block.
  enum class SpanGroup : uint8_t { Own, Notes, NoteBody };
  void addWordSpan(int16_t x, int16_t y, int16_t height, const char* text, size_t length, int fontId,
                   EpdFontFamily::Style style, SpanGroup group = SpanGroup::Own);
  void addWordSpan(freeink::ui::Rect rect, const char* text, size_t length, const freeink::ui::TextStyle& style,
                   SpanGroup group = SpanGroup::Own);
  // Render task: the title in `fontId`, bold, cut to `width`, as a word span.
  void drawViewTitle(int fontId, int16_t x, int16_t y, int16_t width, const char* title);
  // Loop task: ends the selection, if any.
  void clearWordSelection();
  bool onLongPressAt(int16_t x, int16_t y) override;
  bool wantsTouchFirst() const override { return selection.active; }
  bool takeTouch(const freeink::ui::InputSnapshot& snap) override;
  void onTouchRouted() override { clearWordSelection(); }
  bool onBack() override;
  bool backEnabled() const override;
  Rect contentArea() const;
  void renderOverlay() override;
  // Opened over Share (PimScreen::openOver()), a deleted item closes the
  // view; otherwise the history goes back.
  void leaveDeleted();

 private:
  // ---- Details: role settings and the shared lines (PimRecordSettings.cpp) ----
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
    kExportPart,    // notes only (spec pim-export)
    kProjectsPart,  // not for a project (pim-projects D11)
  };
  static_assert(kEventPart + static_cast<uint8_t>(EventPart::Category) < kContactPart, "event parts overlap");
  static_assert(kContactPart + static_cast<uint8_t>(ContactPart::Custom) < kLinkPart, "contact parts overlap");
  void runPart(uint8_t view, uint8_t part);
  void togglePrivateItem();
  // Copy (design D38): the item's text on the clipboard, as `view` shows it.
  void copyText(uint8_t view);
  // Export (spec pim-export): the note as a .md or .txt file.
  void exportNote();
  void showRoleSettings(uint8_t role);
  // Move: Move to notebook or New notebook.
  void showMove();
  void pickNotebook();
  void newNotebookForItem();
  void moveToNotebook(const pim::RecordId& to);
  void editDueDate();
  void typeCategory();
  void chooseCategory();
  // The category for the item and, for a task, its subtasks; empty removes it.
  void setItemCategory(pim::PString name);
  // Event time (design D40): Date (the date picker), All day, Start, End.
  // On a task with no time (tasks-without-notebooks D3), All day and Start
  // on `newDate` (0: the due date).
  void editEventTime(uint32_t newDate = 0);
  // Remove event time on a task (D3).
  void removeTaskTime();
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
  // `stored` reads the field from the record read again on save: if it is
  // no longer `current` (a sync changed it), nothing is saved and a message
  // says so (pim::ui::typedFieldSave). Null for a new entry (Add phone).
  void typeContactField(const char* title, const pim::PString& current,
                        std::function<pim::PString(const pim::Item&)> stored,
                        std::function<bool(pim::Item&, const pim::PString&)> set, bool name = false,
                        bool typingAids = true, PimEditorActivity::Field field = PimEditorActivity::Field::Text);
  void editLabelledList(bool email);
  void pickContactLabel(bool email, uint8_t current, std::function<void(uint8_t)> onPicked);
  void typeContactDate(bool birthday);
  void editCustomLabels();

  // ---- Linked items and Link (PimRecordScreen.cpp) ----
  // Kept high, clear of the views' own ids.
  static constexpr freeink::ui::ActionId kLinkedAction = kFirstScreenAction + 15;
  static constexpr int16_t kMoreLinked = -1;   // tap value of the "N more" row
  static constexpr int16_t kProjectsRow = -2;  // tap value of the "Projects:" row
  struct LinkedRow {
    pim::RecordId id;
    uint8_t role = 0;
    pim::PString title;
    pim::PString detail;  // a file: ", 1.2 MB, On the computer", never cut
  };
  // Opens the view of `role` (the row's main role); a file (kRoleFile)
  // only says it opens on the computer (pim-projects D7).
  void openLinked(const pim::RecordId& id, uint8_t role);
  void showAllLinked();
  // A popup of `labels`, one per target; the line chosen opens its target
  // (id and role).
  void openFromList(const char* title, const char* const* labels,
                    pim::PVector<std::pair<pim::RecordId, uint8_t>> targets);
  // The Projects row's tap: its project, or with several a list of them.
  void openProjects();
  // Details > Projects (pim-projects D11, D18): the item's projects, ticked,
  // then every other project; a tick saves at once and shows the list again
  // with the focus on `focusOn`. New project... makes one with the item in it.
  void pickProjects(const pim::RecordId& focusOn = pim::RecordId{});
  // Modify link: Edit linked item (opens it), Edit link (links another item
  // in its place) or Remove link (both items kept).
  void modifyLink(const pim::RecordId& id, uint8_t role);
  // Links `chosen` to this record, then removes the link to `old`.
  void replaceLink(const pim::RecordId& old, const pim::RecordId& chosen);
  static void onLinkedEvent(const freeink::ui::ActionEvent& event, void* user);
  // The ticked days, re-shown after each tick until Done.
  // `focus`: the line focused first (the day just ticked, when shown again).
  void pickWeekdays(uint8_t weekdays, std::function<void(uint8_t)> onDone, int focus = 0);
  static constexpr freeink::ui::ActionId kPageAction = kFirstScreenAction + 14;
  static void onPageEvent(const freeink::ui::ActionEvent& event, void* user);
  // Written by the render task (layoutPages(), setPageCount()): how many pages the last drawing had.
  std::atomic<uint16_t> pageCount{1};

  pim::PVector<LinkedRow> linked;  // read by the render task under RenderLock
  // The item's projects, in the Projects list's order, and their names
  // joined by ", "; written under RenderLock like `linked`.
  pim::PVector<pim::RecordId> projectIds;
  pim::PString projectNames;

  // Selection. Spans: written by the render task, read by the loop task
  // under RenderLock; their text is copied, so a reload can't leave them
  // pointing at freed strings. Cleared at the first span of a drawing.
  static constexpr size_t kSpanMax = 255;  // bytes kept of one span
  struct SpanDraw {
    freeink::ui::TextStyle uiStyle;  // when `ui`
    int fontId = 0;                  // when not `ui`
    uint8_t style = 0;               // EpdFontFamily::Style, when not `ui`
    bool ui = false;
    int16_t x = 0;
    int16_t maxWidth = INT16_MAX;  // the text is cut to this, with "..."
  };
  // Measures `text` as span `i` draws it; `target` is for UI spans.
  int spanWidth(size_t i, const char* text, const freeink::ui::DrawTarget& target) const;
  // Each shown character of span `i` with its screen edges: `visit(at, next,
  // left, right)` until it returns false. A span cut with "..." ends there.
  template <typename Visit>
  void forEachChar(size_t i, const freeink::ui::DrawTarget& target, Visit visit) const;
  void addSpan(const SpanDraw& draw, int16_t y, int16_t height, const char* text, size_t length, SpanGroup group);
  // Under RenderLock: the byte of span `i` nearest x (a character's start or end).
  uint32_t spanByteAt(size_t i, int x, const freeink::ui::DrawTarget& target) const;
  void selectionAction(uint8_t index);
  void shareSelection();
  void lookUpSelection();
  bool spansOpen = false;  // render task: this drawing has added a span
  SpanGroup lastGroup = SpanGroup::Own;
  pim::PVector<pim::ui::SelectSpan> spans;
  pim::PVector<SpanDraw> spanDraws;  // one per span
  pim::PString spanText;
  // Written by the loop task under RenderLock.
  pim::ui::ViewSelection selection;
  pim::PString selectedWord;  // its text
  // Written by the render task: where the handles were drawn (line top, height).
  struct HandlePlace {
    int16_t x = 0;
    int16_t y = 0;
    int16_t height = 0;
    bool shown = false;
  };
  HandlePlace handles[2];  // the start's, the end's
  // Loop task: a handle being dragged, and which.
  bool dragging = false;
  bool dragStart = false;
  bool hasDictionary = false;  // loop task, when the selection is made
};

#endif  // CROSSPDA_PIM
