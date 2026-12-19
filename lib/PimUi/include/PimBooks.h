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

// The books' indexes, newest first (books with nothing dated last, by
// title); books with a count of 0 are left out. Bookmarks and Highlights.
PVector<uint16_t> booksNewestFirst(const PVector<BookmarkBook>& books);
// Books in order, newest bookmark first (booksNewestFirst()), each a
// heading row then its bookmarks.
PVector<BookmarkRow> bookmarkRows(const PVector<BookmarkBook>& books);
// "Pg. 12" for the page in its chapter when known, else "43%". `pageFormat`
// is the label with one %u; `out` has room for `size`.
void bookmarkPlace(uint16_t chapterPage, uint16_t chapterPages, float percentage, const char* pageFormat, char* out,
                   size_t size);

// Highlights (spec pim-books "Highlights replace clippings"): a book's
// highlights are its CrossPoint clippings, read where CrossPoint keeps them.
// `key`: the number in a clipping store's file name, "epub_<key>.bin" (the
// hash of the book's path). False for any other name.
bool highlightStoreKey(const char* name, uint64_t& key);

// A highlight as a history entry's item (not a record): its book's store
// key, its place in the store and its text's offset there (to check the
// store still holds it at that place). Never the zero id.
RecordId highlightRef(uint64_t key, uint16_t index, uint32_t textOffset);
// False if `ref` isn't a highlightRef().
bool readHighlightRef(const RecordId& ref, uint64_t& key, uint16_t& index, uint32_t& textOffset);

// Where a highlight is in its book. `offset` is UINT32_MAX when the
// highlight isn't anchored to the text (then `page` places it).
struct HighlightPlace {
  uint16_t spine = 0;
  uint16_t page = 0;
  uint32_t offset = UINT32_MAX;
};
// The highlights' indexes in book order: by chapter, then by text offset
// (or page when either isn't anchored), then as stored.
PVector<uint16_t> highlightOrder(const PVector<HighlightPlace>& places);

// A copied file's name in a folder that already has `entry` (spec
// pim-navigation "Copying a file"): "name (n).ext", the extension after the
// last dot (a leading dot is part of the name). False if it doesn't fit in
// `size` bytes with its terminator.
bool numberedFileName(const char* entry, unsigned n, char* out, size_t size);

// The Library's Covers view (pim-apps-ui 30.5): as many columns and rows as
// fit cells of at least kCoverCellMinWidth x kCoverCellMinHeight px in a
// `width` x `height` area, at least one of each, and at least kMinCoverCells
// cells (narrower columns then).
constexpr int16_t kCoverCellMinWidth = 150;
constexpr int16_t kCoverCellMinHeight = 250;
constexpr uint8_t kMinCoverCells = 3;
struct CoverGrid {
  uint8_t columns = 1;
  uint8_t rows = 1;
};
CoverGrid coverGrid(int16_t width, int16_t height);

}  // namespace pim::ui
