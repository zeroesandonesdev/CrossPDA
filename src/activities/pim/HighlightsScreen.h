#pragma once

#if CROSSPDA_PIM

#include <PimBooks.h>
#include <PimDateFormat.h>
#include <PimViewPages.h>

#include <string>

#include "PimListScreen.h"

// Highlights (spec pim-books "Highlights replace clippings", design D40). A
// book's highlights are its CrossPoint clippings: the same files, read as
// they are, so nothing is converted and CrossPoint Sync keeps working.
// - The books list (book 0): every book in the library with highlights, the
//   newest highlight first, with its count. A tap opens that book's list.
// - A book's list: its highlights in book order, each its start and the date
//   it was made. A tap opens the book there (leaving it returns here); a long
//   press shows the highlight in full (HighlightViewScreen).
// Back, Previous and Next on both. Books no longer in the library or the
// recent books aren't listed: a store's name can't be turned back into a path.
class HighlightsScreen final : public PimListScreen {
 public:
  // `book`: bookKey() of the book whose highlights are listed; 0 for the books.
  HighlightsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, int64_t book);

  // The key of the book at `path`: the number in its clipping store's name.
  static int64_t bookKey(const std::string& path);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  uint8_t actionCount() const override { return 2; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;
  bool usesLongPress() const override { return book != 0; }
  int64_t anchorTime() const override { return book; }

  uint32_t listCount() const override;
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  void onRowLongPress(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override;
  const char* emptyText() const override;

 private:
  struct Book {
    pim::PString path;
    int64_t key = 0;
    char count[8] = "";
  };
  struct Highlight {
    pim::PString start;  // the preview: its start, on one line
    uint16_t index = 0;  // in the book's clipping store
    uint16_t spine = 0;
    uint16_t page = 0;
    uint32_t offset = UINT32_MAX;
    uint32_t textOffset = 0;  // checks the store is unchanged before Delete
    char date[pim::ui::kDateTextSize] = "";
  };

  // Loop task: reads the books or the book's highlights, then swaps them in
  // under RenderLock. The clipping store is loaded only while reading.
  void loadBooks();
  void loadHighlights();
  void load() { book == 0 ? loadBooks() : loadHighlights(); }

  const int64_t book;
  // Read by the render task under RenderLock; written by the loop task under it.
  pim::PVector<Book> books;
  pim::PVector<pim::ui::BookmarkBook> groups;  // per book: title, newest, count
  pim::PVector<uint16_t> bookOrder;            // the rows of the books list
  pim::PString bookPath;                       // a book's list: its path and title
  pim::PString bookTitle;
  pim::PVector<Highlight> highlights;  // book order
};

// One highlight in full (spec pim-books "Reading one highlight"), opened
// from a book's highlights (history kind kScreenHighlight): its text, a page
// at a time, with Back and Delete. An organiser screen like the others: the
// app strip and Home work, and Back returns to the list.
class HighlightViewScreen final : public PimScreen {
 public:
  // `ref`: pim::ui::highlightRef() of the highlight shown.
  HighlightViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& ref);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  uint8_t actionCount() const override;
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;

 private:
  // Loop task: finds the book and reads the highlight's text, if its store
  // still holds it where the list saw it.
  bool readHighlight(std::string& path, std::string& title, pim::PString& out) const;
  void deleteHighlight();
  void turnPage(int delta);

  const pim::RecordId ref;
  // Set on entry, before the first draw, under RenderLock.
  bool found = false;
  pim::PString bookPath;
  pim::PString bookTitle;
  pim::PString text;  // the whole highlight, at most CLIPPING_TEXT_MAX bytes (PSRAM)
  pim::PVector<pim::ui::TextLine> lines;
  uint16_t linesPerPage = 1;
  uint16_t pageCount = 1;
  uint16_t page = 0;  // written on the loop task under RenderLock
};

#endif  // CROSSPDA_PIM
