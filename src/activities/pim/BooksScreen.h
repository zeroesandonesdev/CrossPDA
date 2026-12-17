#pragma once

#if CROSSPDA_PIM

#include <atomic>
#include <string>

#include "PimScreen.h"

// Books (spec pim-books "Books screen", design D40): the last book's cover,
// title and author, then Continue Reading, Library, Bookmarks, Highlights,
// Transfer, Get books (OPDS) and Plugins. Opened from the Launcher; Back
// returns there, and leaving a book or a CrossPoint screen opened here
// returns here. Highlights is greyed until highlights replace clippings
// (task 27.4); Get books and Plugins are greyed as CrossPoint's home hides
// them (no OPDS server; plugins turned off).
class BooksScreen final : public PimScreen {
 public:
  BooksScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void loop() override;

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  void renderOverlay() override { drawn = true; }

 private:
  enum Row : uint8_t { kContinue, kLibrary, kBookmarks, kHighlights, kTransfer, kGetBooks, kPlugins, kRowCount };
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;

  // Loop task: the cover thumbnail at the drawn height, made from the book
  // if it isn't cached yet (once, after the first draw), as CrossPoint's home.
  void loadCover();
  void openRow(Row row);
  bool rowEnabled(Row row) const;
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);

  // Set on entry, before the first draw; the cover path once loadCover()
  // has found or made it (under RenderLock). Paths are std::string: they go
  // to the storage calls as they are, and live only while Books is shown.
  std::string bookPath;
  std::string bookTitle;
  std::string bookAuthor;
  std::string coverTemplate;  // RecentBook::coverBmpPath, "[HEIGHT]" in it
  std::string coverFile;      // the thumbnail drawn; empty: none
  bool coverPending = false;
  bool hasOpds = false;            // an OPDS server is set up
  bool hasPlugins = false;         // the plugin system is on
  std::atomic<bool> drawn{false};  // set once the first frame is drawn
};

#endif  // CROSSPDA_PIM
