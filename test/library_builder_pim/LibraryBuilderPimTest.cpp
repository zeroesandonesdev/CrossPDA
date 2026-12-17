#include <gtest/gtest.h>

#include <string>

#include "Epub.h"
#include "LibraryBuilder.h"
#include "LibraryIndexFile.h"

using namespace library;

namespace {

constexpr char INDEX[] = "/.crosspoint/library.idx";

bool indexHolds(const char* path) {
  LibraryIndexFile index;
  if (!index.open(INDEX)) return false;
  for (uint16_t ordinal = 0; ordinal < index.bookCount(); ++ordinal) {
    ClixRecord record{};
    std::string text;
    if (index.readRecord(ordinal, record) && index.readPath(record, text) && text == path) return true;
  }
  return false;
}

uint16_t indexCount() {
  LibraryIndexFile index;
  return index.open(INDEX) ? index.bookCount() : 0;
}

}  // namespace

// The organiser's word lists and logs are not books (any case of the name).
TEST(LibraryBuilderPimTest, OrganiserFolderIsNotLibrary) {
  EXPECT_FALSE(isLibraryBookFile("/CrossPDA/words/en-GB.txt"));
  EXPECT_FALSE(isLibraryBookFile("/crosspda/LICENSES.txt"));
  EXPECT_TRUE(isLibraryBookFile("/Books/CrossPDA/guide.txt"));
  EXPECT_TRUE(isLibraryBookFile("/CrossPDA-books/guide.txt"));
}

// A book the last index listed that is now only under the organiser's
// folder drops out on the next rebuild; the walk never opens the folder.
TEST(LibraryBuilderPimTest, RebuildDropsBooksUnderTheOrganiserFolder) {
  fake::reset();
  bookMetadata.clear();
  fake::add("/a.epub");
  fake::add("/words.txt", "word list");
  BuildStats stats;
  ASSERT_TRUE(buildLibraryIndex("/", stats, true));
  ASSERT_EQ(indexCount(), 2u);

  fake::files.erase("/words.txt");
  fake::add("/CrossPDA/words/words.txt", "word list");
  fake::add("/CrossPDA/LICENSES.txt");
  ASSERT_TRUE(buildLibraryIndex("/", stats, true));
  EXPECT_EQ(indexCount(), 1u);
  EXPECT_TRUE(indexHolds("/a.epub"));
  EXPECT_EQ(fake::directoryEntriesByPath["/CrossPDA/words"], 0u);
  EXPECT_EQ(fake::directoryEntriesByPath["/CrossPDA/LICENSES.txt"], 0u);
}
