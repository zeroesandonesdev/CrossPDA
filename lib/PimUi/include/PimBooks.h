#pragma once

// The organiser's Library and Bookmarks lists (spec pim-books, design D40;
// X4 Pro builds only). Pure: the screens read CrossPoint's library index,
// recent books and bookmark files and pass what they read here.
#include <PimItem.h>

#include <cstddef>
#include <cstdint>

namespace pim::ui {

// The Library's view row, in order.
enum class LibraryView : uint8_t { Recent, Title, Author, Read };
constexpr uint8_t kLibraryViewCount = 4;
constexpr uint16_t kNotInLibrary = 0xFFFF;

// A Library row: a recently opened book (`value` indexes CrossPoint's
// recent books) or a book of the library index (`value` is its row in the
// view's sort order).
struct LibraryRow {
  uint16_t value = 0;
  bool opened = false;
  // An opened book's row in the index's newest-first order, so its name is
  // read as the other rows' are; kNotInLibrary if it isn't in the index.
  uint16_t indexRow = kNotInLibrary;
};

// The index order a Library list reads: a search lists by title.
enum class LibraryOrder : uint8_t { Title, Recent, Author };
LibraryOrder libraryOrder(LibraryView view, bool searching);

// Recent: the opened books, last read first, then (with `others`) every
// other book of the index, newest arrival first. `openedAsc` holds each
// opened book's row in the index's oldest-first arrival order (kNotInLibrary
// if it isn't in the index); index rows are returned in newest-first order
// (total - 1 - asc).
PVector<LibraryRow> recentLibraryRows(const uint16_t* openedAsc, size_t openedCount, uint16_t total,
                                      bool others = true);
// Every index row, 0 to total - 1, in the view's sort order.
PVector<LibraryRow> sortedLibraryRows(uint16_t total);
// Read: a book in CrossPoint's Read folder ("/read/..."), where finished
// books are moved (setting "Move Finished Books to Read Folder").
bool inReadFolder(const char* path);
// Search: every word of `query` is in the title or the author, ASCII letters
// folded to lower case. A blank query matches every book.
bool libraryMatches(const char* title, const char* author, const char* query);

// One book with bookmarks, as the Bookmarks screen groups them. The book's
// bookmarks are in its file's order, newest first (the reader adds new ones
// at the front).
struct BookmarkBook {
  PString title;
  // UTC seconds of its newest dated bookmark; 0 if none is dated.
  int64_t newest = 0;
  uint16_t count = 0;
};

// A row: the book's heading, or its bookmark `mark` (0 = newest).
struct BookmarkRow {
  uint16_t book = 0;
  uint16_t mark = 0;
  bool heading = false;
};

// Books in order, newest bookmark first (books with no dated bookmark last,
// by title), each a heading row then its bookmarks. Books with no
// bookmarks are left out.
PVector<BookmarkRow> bookmarkRows(const PVector<BookmarkBook>& books);
// "Pg. 12" for the page in its chapter when known, else "43%". `pageFormat`
// is the label with one %u; `out` has room for `size`.
void bookmarkPlace(uint16_t chapterPage, uint16_t chapterPages, float percentage, const char* pageFormat, char* out,
                   size_t size);

}  // namespace pim::ui
