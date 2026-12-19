#pragma once

#if CROSSPDA_PIM

#include <LibraryIndexFile.h>
#include <PimBooks.h>

#include "PimListScreen.h"

// The Library in the organiser's layout (spec pim-books "Library in the
// organiser layout", design D40): the books of CrossPoint's library index,
// one page at a time, with a view row of Recent, Title, Author and Read and
// an action bar of Back, Sync (refresh the library from the card) and
// Search. Pages turn with Previous and Next or the Earlier and "N more"
// rows, as the Agenda's do. A tap opens the book in the reader; leaving it
// returns to this view and page. The title row's chip switches between the
// list and a grid of covers (pim-apps-ui 30.5, saved in area 9 tag 5).
class LibraryScreen final : public PimListScreen {
 public:
  // `anchor`: the history's, libraryAnchor() (0: Recent, first page).
  LibraryScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, int64_t anchor = 0);
  static int64_t libraryAnchor(pim::ui::LibraryView view, uint16_t part) {
    return static_cast<int64_t>(view) | (static_cast<int64_t>(part) << 8);
  }

  void onExit() override;
  void loop() override;

  // Opens the library index into `index`, rebuilding it first (with a
  // "Rebuilding" popup) when `refresh`, or when it is missing, marked dirty
  // (a book was moved or added) or built with the other metadata setting.
  // Loop task only. False if it still can't be opened.
  static bool openFreshIndex(GfxRenderer& renderer, library::LibraryIndexFile& index, bool refresh);

 protected:
  const char* title() const override;
  // The chip at the title row's right: List or Covers (one tap switches).
  bool filtersByNotebook() const override { return true; }
  const char* pickerLabel() const override;
  void onNotebookPicker() override;
  uint8_t actionCount() const override { return 2; }
  const char* actionLabel(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;

  // The list is the page: Earlier, the page's books, "N more".
  uint32_t listCount() const override;
  void fillRow(uint32_t index, freeink::ui::ListItem& item) const override;
  void onRow(uint32_t index) override;
  pim::RecordId rowId(uint32_t index) const override;
  const char* emptyText() const override;
  int16_t reservedBottom() const override { return pim::ui::kMinTouchSize; }

 private:
  static constexpr freeink::ui::ActionId kViewAction = kFirstListAction;

  // A cover's state in the Covers view: Unknown until looked for or made.
  enum class Cover : uint8_t { Unknown, Ready, None };
  struct PageRow {
    pim::PString title;
    pim::PString author;
    pim::PString path;
    pim::PString thumb;  // Covers view: the thumbnail file, when the format has one
    Cover cover = Cover::Unknown;
  };

  // Loop task. Opens the index (refreshing it first if it is missing or
  // stale, or with `refresh`), then shows `to`.
  void openIndex(bool refresh);
  // `restorePart`: the page the history recorded (on entry); else the first.
  void show(pim::ui::LibraryView to, bool restorePart = false);
  // The rows of a search: books whose title or author has every word.
  void search(const pim::PString& query);
  // Reads page `wanted` (past the last: the last) and swaps it in under
  // RenderLock, then records it in the history.
  void showPart(uint16_t wanted);
  bool readRow(const pim::ui::LibraryRow& row, PageRow& out, std::string& text);
  library::SortOrder sortOrder() const;
  // Swaps in new rows and shows their page `part` (loop task).
  void setRows(pim::PVector<pim::ui::LibraryRow>&& loaded, uint16_t part);
  static void onViewEvent(const freeink::ui::ActionEvent& event, void* user);
  // Books, or cells, per page: the list's rows, or the covers grid's cells.
  uint8_t perPage() const;
  pim::ui::CoverGrid grid() const;
  // Covers view: finds each book's cached thumbnail (loop task, before the
  // page is swapped in).
  static void findCover(PageRow& row);
  // Covers view: makes the first missing cover on the shown page once it
  // has been drawn, one per loop pass (loop task).
  void makeNextCover();
  void buildCovers(UiScreen& screen, freeink::ui::Rect area);

  // Loop task only: the index stays open while the Library is shown (a few
  // hundred bytes; nothing that grows with the library stays resident).
  library::LibraryIndexFile index;
  uint16_t restoredPart = 0;  // the history's page, used on entry
  // Read by the render task under RenderLock; written by the loop task under it.
  pim::ui::LibraryView view = pim::ui::LibraryView::Recent;
  pim::PVector<pim::ui::LibraryRow> rows;  // at most the library (512 books) plus 10 opened: ~3 KB of PSRAM
  pim::PVector<PageRow> page;              // the page's books, at most kMaxRows
  uint16_t part = 0;                       // the page shown
  size_t pageFirst = 0;                    // the page's first book in `rows`
  bool covers = false;                     // the Covers view
  bool earlier = false;                    // an Earlier row comes first
  char moreText[24] = "";                  // the "N more" row; empty: none
  pim::PString query;                      // a search's text; empty: the view's rows
  char searchTitle[40] = "";
  bool indexFailed = false;
};

#endif  // CROSSPDA_PIM
