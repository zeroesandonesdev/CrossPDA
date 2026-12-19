#include <PimBooks.h>
#include <gtest/gtest.h>

using namespace pim::ui;
using pim::PString;
using pim::PVector;

// Recent: opened books first in read order, then the rest newest arrival
// first, without the opened books again.
TEST(PimBooks, RecentPutsOpenedBooksFirst) {
  // Five books; arrival rows (oldest first) 0-4. Opened: the book that
  // arrived third (asc 2), then one not in the index.
  const uint16_t opened[] = {2, kNotInLibrary};
  const PVector<LibraryRow> rows = recentLibraryRows(opened, 2, 5);
  ASSERT_EQ(rows.size(), 6u);
  EXPECT_TRUE(rows[0].opened);
  EXPECT_EQ(rows[0].value, 0);
  EXPECT_EQ(rows[0].indexRow, 2);  // newest-first row of asc 2, for its name
  EXPECT_TRUE(rows[1].opened);
  EXPECT_EQ(rows[1].value, 1);
  EXPECT_EQ(rows[1].indexRow, kNotInLibrary);
  // Newest-first rows 0, 1, 3, 4 (asc 4, 3, 1, 0); row 2 is asc 2, opened.
  const uint16_t expected[] = {0, 1, 3, 4};
  for (size_t i = 0; i < 4; ++i) {
    EXPECT_FALSE(rows[2 + i].opened);
    EXPECT_EQ(rows[2 + i].value, expected[i]) << i;
  }
}

// "Opened books only": the opened books, nothing else from the index.
TEST(PimBooks, RecentOpenedOnly) {
  const uint16_t opened[] = {4};
  const PVector<LibraryRow> rows = recentLibraryRows(opened, 1, 5, false);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_TRUE(rows[0].opened);
  EXPECT_EQ(rows[0].indexRow, 0);
}

// Each view reads its own index order; a search reads by title.
TEST(PimBooks, LibraryOrderPerView) {
  EXPECT_EQ(libraryOrder(LibraryView::Recent, false), LibraryOrder::Recent);
  EXPECT_EQ(libraryOrder(LibraryView::Title, false), LibraryOrder::Title);
  EXPECT_EQ(libraryOrder(LibraryView::Author, false), LibraryOrder::Author);
  EXPECT_EQ(libraryOrder(LibraryView::Read, false), LibraryOrder::Title);
  EXPECT_EQ(libraryOrder(LibraryView::Author, true), LibraryOrder::Title);
}

TEST(PimBooks, RecentWithNothingOpened) {
  const PVector<LibraryRow> rows = recentLibraryRows(nullptr, 0, 3);
  ASSERT_EQ(rows.size(), 3u);
  for (uint16_t i = 0; i < 3; ++i) EXPECT_EQ(rows[i].value, i);
}

// Title and Author: the index's own order, every book once.
TEST(PimBooks, ByAuthorListsEveryBookInIndexOrder) {
  const PVector<LibraryRow> rows = sortedLibraryRows(4);
  ASSERT_EQ(rows.size(), 4u);
  for (uint16_t i = 0; i < 4; ++i) {
    EXPECT_EQ(rows[i].value, i);
    EXPECT_FALSE(rows[i].opened);
  }
}

TEST(PimBooks, ReadFolder) {
  EXPECT_TRUE(inReadFolder("/read/Persuasion.epub"));
  EXPECT_TRUE(inReadFolder("/Read/Emma.epub"));
  EXPECT_TRUE(inReadFolder("/read/Austen/Emma.epub"));
  EXPECT_FALSE(inReadFolder("/read/"));
  EXPECT_FALSE(inReadFolder("/books/read/Emma.epub"));
  EXPECT_FALSE(inReadFolder("/reader.epub"));
  EXPECT_FALSE(inReadFolder(nullptr));
}

TEST(PimBooks, SearchMatchesTitleOrAuthorWords) {
  EXPECT_TRUE(libraryMatches("Persuasion", "Jane Austen", "austen"));
  EXPECT_TRUE(libraryMatches("Persuasion", "Jane Austen", "PERSU jane"));
  EXPECT_FALSE(libraryMatches("Persuasion", "Jane Austen", "emma austen"));
  EXPECT_TRUE(libraryMatches("Persuasion", "", "  "));
  EXPECT_TRUE(libraryMatches("Persuasion", nullptr, ""));
  EXPECT_FALSE(libraryMatches("", "", "x"));
}

// Bookmarks grouped by book, the book with the newest bookmark first, each
// book's bookmarks after its heading.
TEST(PimBooks, BookmarksGroupedNewestFirst) {
  PVector<BookmarkBook> books(3);
  books[0].title = "Emma";
  books[0].newest = 1000;
  books[0].count = 1;
  books[1].title = "Persuasion";
  books[1].newest = 5000;
  books[1].count = 2;
  books[2].title = "Undated";
  books[2].count = 1;
  const PVector<BookmarkRow> rows = bookmarkRows(books);
  ASSERT_EQ(rows.size(), 7u);
  EXPECT_TRUE(rows[0].heading);
  EXPECT_EQ(rows[0].book, 1);
  EXPECT_FALSE(rows[1].heading);
  EXPECT_EQ(rows[1].mark, 0);
  EXPECT_EQ(rows[2].mark, 1);
  EXPECT_TRUE(rows[3].heading);
  EXPECT_EQ(rows[3].book, 0);
  EXPECT_TRUE(rows[5].heading);
  EXPECT_EQ(rows[5].book, 2);  // undated last
}

// Deleting a bookmark: one row fewer; a book's last bookmark takes its
// heading with it.
TEST(PimBooks, DeletingABookmark) {
  PVector<BookmarkBook> books(2);
  books[0].title = "Emma";
  books[0].newest = 1000;
  books[0].count = 2;
  books[1].title = "Persuasion";
  books[1].newest = 2000;
  books[1].count = 1;
  EXPECT_EQ(bookmarkRows(books).size(), 5u);
  books[0].count = 1;
  EXPECT_EQ(bookmarkRows(books).size(), 4u);
  books[1].count = 0;
  const PVector<BookmarkRow> rows = bookmarkRows(books);
  ASSERT_EQ(rows.size(), 2u);
  EXPECT_EQ(rows[0].book, 0);
}

TEST(PimBooks, UndatedBooksByTitle) {
  PVector<BookmarkBook> books(2);
  books[0].title = "Persuasion";
  books[0].count = 1;
  books[1].title = "Emma";
  books[1].count = 1;
  const PVector<BookmarkRow> rows = bookmarkRows(books);
  ASSERT_EQ(rows.size(), 4u);
  EXPECT_EQ(rows[0].book, 1);
  EXPECT_EQ(rows[2].book, 0);
}

TEST(PimBooks, BookmarkPlace) {
  char out[16];
  bookmarkPlace(11, 30, 0.4f, "Pg. %u", out, sizeof(out));
  EXPECT_STREQ(out, "Pg. 12");
  bookmarkPlace(0, 0, 0.43f, "Pg. %u", out, sizeof(out));
  EXPECT_STREQ(out, "43%");
  bookmarkPlace(31, 30, 1.5f, "Pg. %u", out, sizeof(out));
  EXPECT_STREQ(out, "100%");
}

// Highlights list books as Bookmarks does: newest first, undated last by title.
TEST(PimBooks, HighlightBooksNewestFirst) {
  PVector<BookmarkBook> books(3);
  books[0].title = "Emma";
  books[0].count = 2;
  books[1].title = "Persuasion";
  books[1].count = 3;
  books[1].newest = 200;
  books[2].title = "Gone";
  books[2].count = 0;  // no highlights left: not listed
  const PVector<uint16_t> order = booksNewestFirst(books);
  ASSERT_EQ(order.size(), 2u);
  EXPECT_EQ(order[0], 1);
  EXPECT_EQ(order[1], 0);
}

// A book's highlights are in its clipping store, "epub_<hash of path>.bin".
TEST(PimBooks, HighlightStoreKey) {
  uint64_t key = 0;
  EXPECT_TRUE(highlightStoreKey("epub_1205587546.bin", key));
  EXPECT_EQ(key, 1205587546u);
  EXPECT_TRUE(highlightStoreKey("epub_18446744073709551615.bin", key));  // a 64-bit hash on the PC
  EXPECT_EQ(key, UINT64_MAX);
  EXPECT_FALSE(highlightStoreKey("epub_18446744073709551616.bin", key));  // too large
  EXPECT_FALSE(highlightStoreKey("epub_12.bin.tmp", key));
  EXPECT_FALSE(highlightStoreKey("epub_12.bin.bak", key));
  EXPECT_FALSE(highlightStoreKey("epub_12.del", key));
  EXPECT_FALSE(highlightStoreKey("epub_.bin", key));
  EXPECT_FALSE(highlightStoreKey("txt_12.bin", key));
  EXPECT_FALSE(highlightStoreKey(nullptr, key));
}

// Highlights are listed in book order: chapter, then place in the chapter.
TEST(PimBooks, HighlightOrder) {
  PVector<HighlightPlace> places(4);
  places[0].spine = 2;
  places[0].offset = 50;
  places[1].spine = 1;
  places[1].page = 3;  // not anchored: by page
  places[2].spine = 2;
  places[2].offset = 10;
  places[3].spine = 1;
  places[3].page = 1;
  const PVector<uint16_t> order = highlightOrder(places);
  ASSERT_EQ(order.size(), 4u);
  EXPECT_EQ(order[0], 3);
  EXPECT_EQ(order[1], 1);
  EXPECT_EQ(order[2], 2);
  EXPECT_EQ(order[3], 0);
}

// The highlight view's history item: the book, the store place and the text offset.
TEST(PimBooks, HighlightRefRoundTrip) {
  const pim::RecordId ref = highlightRef(UINT64_MAX - 5, 513, 0x01020304);
  EXPECT_NE(ref, pim::RecordId{});
  uint64_t key = 0;
  uint16_t index = 0;
  uint32_t offset = 0;
  ASSERT_TRUE(readHighlightRef(ref, key, index, offset));
  EXPECT_EQ(key, UINT64_MAX - 5);
  EXPECT_EQ(index, 513);
  EXPECT_EQ(offset, 0x01020304u);
  EXPECT_FALSE(readHighlightRef(pim::RecordId{}, key, index, offset));
}

// Spec pim-navigation "Copying a file": the number goes before the extension.
TEST(PimBooks, NumberedFileName) {
  char out[32];
  ASSERT_TRUE(numberedFileName("Moby Dick.epub", 2, out, sizeof(out)));
  EXPECT_STREQ(out, "Moby Dick (2).epub");
  ASSERT_TRUE(numberedFileName("a.b.txt", 3, out, sizeof(out)));
  EXPECT_STREQ(out, "a.b (3).txt");
  ASSERT_TRUE(numberedFileName("README", 2, out, sizeof(out)));
  EXPECT_STREQ(out, "README (2)");
  ASSERT_TRUE(numberedFileName(".epub", 2, out, sizeof(out)));
  EXPECT_STREQ(out, ".epub (2)");
  EXPECT_FALSE(numberedFileName("a long name.epub", 10, out, 12));
}

// pim-apps-ui 30.5: 3 x 2 covers in the portrait content area (480 x 536),
// at least three cells however small the area.
TEST(PimBooks, CoverGridFitsTheArea) {
  CoverGrid portrait = coverGrid(480, 536);
  EXPECT_EQ(portrait.columns, 3);
  EXPECT_EQ(portrait.rows, 2);
  CoverGrid landscape = coverGrid(800, 216);
  EXPECT_EQ(landscape.columns, 5);
  EXPECT_EQ(landscape.rows, 1);
  CoverGrid tiny = coverGrid(10, 10);  // three cells: Earlier, a book, "N more"
  EXPECT_EQ(tiny.columns, 3);
  EXPECT_EQ(tiny.rows, 1);
}
