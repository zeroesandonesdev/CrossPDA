#pragma once

#if CROSSPDA_PIM

#include <PimBooks.h>
#include <PimDateFormat.h>

#include "PimListScreen.h"

// Bookmarks (spec pim-books "Bookmarks screen", design D40): every book's
// bookmarks, grouped by book, the book with the newest bookmark first; each
// with its page and the date it was added (bookmarks made before organiser
// builds dated them show no date). Back, Previous and Next. A tap on a
// bookmark opens the book there (EPUB, TXT and MD; XTC at its last page), a
// tap on a book's heading opens it where reading stopped; leaving the book
// returns here. A long press on a bookmark asks to delete it from the
// book's bookmark file, as the reader's own list does.
class BookmarksScreen final : public PimListScreen {
 public:
  BookmarksScreen(GfxRenderer& renderer, MappedInputManager& mappedInput);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  uint8_t actionCount() const override { return 2; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;
  bool usesLongPress() const override { return true; }

  uint32_t listCount() const override { return static_cast<uint32_t>(rows.size()); }
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  void onRowLongPress(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override;
  const char* emptyText() const override;

 private:
  struct Mark {
    pim::PString label;  // its name, or the start of its page
    pim::PString xpath;  // where it is, as the reader opens it (also checks the file before Delete)
    float percentage = 0.0f;
    uint16_t spine = 0;
    uint16_t chapterPage = 0;
    uint16_t chapterPages = 0;
    bool hasOffset = false;
    uint32_t offset = 0;
    char place[48] = "";  // "Pg. 12  8 Dec"
  };
  struct Book {
    pim::PString path;
    pim::PVector<Mark> marks;  // the file's order: newest first
    char count[8] = "";
  };

  // Loop task: finds the books with bookmark files and reads them, then
  // swaps the rows in under RenderLock.
  void loadBookmarks();
  void deleteBookmark(uint32_t index);

  // Read by the render task under RenderLock; written by the loop task under it.
  pim::PVector<Book> books;
  pim::PVector<pim::ui::BookmarkBook> groups;  // per book: title, newest, count
  pim::PVector<pim::ui::BookmarkRow> rows;
};

#endif  // CROSSPDA_PIM
