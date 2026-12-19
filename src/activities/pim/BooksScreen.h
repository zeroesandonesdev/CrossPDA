#pragma once

#if CROSSPDA_PIM

#include <string>

#include "PimScreen.h"

// Books (spec pim-books "Books screen", design D40, D42): Continue Reading
// with the last book's title under it, then Library, Bookmarks, Highlights,
// Transfer, Get books (OPDS) and Plugins. Opened from the Launcher; Back
// returns there, and leaving a book or a CrossPoint screen opened here
// returns here. Get books and Plugins are greyed as CrossPoint's home hides
// them (no OPDS server; plugins turned off).
class BooksScreen final : public PimScreen {
 public:
  BooksScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;

 private:
  enum Row : uint8_t { kContinue, kLibrary, kBookmarks, kHighlights, kTransfer, kGetBooks, kPlugins, kRowCount };
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;

  void openRow(Row row);
  bool rowEnabled(Row row) const;
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);

  // Set on entry, before the first draw.
  std::string bookPath;
  std::string bookTitle;
  bool hasOpds = false;     // an OPDS server is set up
  bool hasPlugins = false;  // the plugin system is on
};

#endif  // CROSSPDA_PIM
