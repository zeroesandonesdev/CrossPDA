#pragma once

#if CROSSPDA_PIM

#include <PimHighlights.h>
#include <PimItem.h>

#include "PimScreen.h"

// Share (design D39, D40; spec pim-text-entry "Share"): the shared text,
// then Note, Task, Event and Contact; each offers New or Add to. Opened over
// the editor or an item view, and closed with Back.
// - New note or task: saved at once (the text's rules are pim::ui::share*),
//   then "Done", and Share closes.
// - New event (today, all day) or contact: its view opens over this screen
//   to add a date or a number; Back from it closes both.
// - Add to: the link search for that kind; the text goes on a new line at
//   the end of the item's note or notes.
// It is opened over (PimScreen::openOver()): Back closes it, and the screens
// it opens are opened over too.
class ShareScreen final : public PimScreen {
 public:
  // `from`: the item the text came from (zero if none), left out of Add to.
  // `isPrivate`: it is private, so new items are private too.
  ShareScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app, pim::PString text,
              const pim::RecordId& from, bool isPrivate);
  // Shared from a book (spec reader-to-notes): Note, New saves it as a
  // highlight (pim::ui::sendHighlight, in the highlights notebook, joining the
  // book's note if the settings say so); Note, Add to names the book first.
  void fromBook(pim::PString path, pim::PString book, pim::PString author, pim::PString chapter);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;

 private:
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;

  pim::ui::HighlightSource bookSource() const;
  void offer(uint8_t role);
  void createNew(uint8_t role);
  void createEvent(uint32_t date);
  void addTo(uint8_t role, const pim::RecordId& id);
  // Saved: "Done", then Share closes.
  void done(uint8_t role);
  // The new event or contact's view, over this screen; Back from it closes Share too.
  void openNew(uint8_t role, const pim::RecordId& id, uint32_t date);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);

  pim::PString text;     // the shared text, whole
  pim::PString preview;  // its start on one line; read by the render task
  pim::RecordId from{};
  bool isPrivate = false;
  // From a book: its file (empty if not from one), title, author and chapter.
  pim::PString bookPath;
  pim::PString bookTitle;
  pim::PString bookAuthor;
  pim::PString bookChapter;
};

#endif  // CROSSPDA_PIM
