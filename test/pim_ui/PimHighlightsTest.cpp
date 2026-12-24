#include <PimHighlights.h>
#include <PimWords.h>
#include <gtest/gtest.h>

#include <cstring>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

HighlightSource kim() {
  HighlightSource source;
  source.path = "/Books/kim.epub";
  source.book = "Kim";
  source.author = "Rudyard Kipling";
  source.chapter = "Chapter 3";
  return source;
}

PVector<RecordId> notes(PimStore& store) { return store.itemsWithRole(kRoleNote); }

bool send(PimStore& store, const char* quote, const HighlightSource& source = kim(), bool perBook = true,
          const RecordId& notebook = RecordId{}) {
  return sendHighlight(store, quote, std::strlen(quote), source, perBook, notebook);
}

Item onlyNote(PimStore& store) {
  const PVector<RecordId> made = notes(store);
  EXPECT_EQ(made.size(), 1u);
  Item note;
  if (!made.empty()) EXPECT_TRUE(store.getItem(made[0], note));
  return note;
}

constexpr const char* kKimHeader = "*Kim* \xE2\x80\x94 Rudyard Kipling";

}  // namespace

TEST(PimHighlights, Entry) {
  PString out;
  const char* quote = "\xE2\x80\x83He sat, in defiance of *orders*,\n\n  astride the gun. \n";
  highlightEntry(quote, std::strlen(quote), "Chapter 1", out);
  EXPECT_EQ(out, PString("> He sat, in defiance of \\*orders\\*,\n> astride the gun.\n\n*Chapter 1*"));
  highlightEntry("Just this", 9, "", out);
  EXPECT_EQ(out, PString("> Just this"));
  highlightEntry(" \n ", 3, "Ch_2", out);
  EXPECT_EQ(out, PString("*Ch\\_2*"));
}

TEST(PimHighlights, CrLfLines) {
  PString out;
  const char* quote = "one\r\ntwo\r\n";
  highlightEntry(quote, std::strlen(quote), "", out);
  EXPECT_EQ(out, PString("> one\n> two"));
}

TEST(PimHighlights, QuoteLinesThatLookLikeMarkdown) {
  PString out;
  const char* quote = "# Heading\n- dash\n+ plus\n> nested\n12. Twelve\n3) three\n<u>under</u> [link](x) ![i] ~~s~~";
  highlightEntry(quote, std::strlen(quote), "", out);
  EXPECT_EQ(out, PString("> \\# Heading\n> \\- dash\n> \\+ plus\n> \\> nested\n> 12\\. Twelve\n> 3\\) three\n"
                         "> \\<u>under\\</u> \\[link](x) \\!\\[i] \\~\\~s\\~\\~"));
  highlightEntry("2026 was", 8, "", out);  // digits without a full stop are text
  EXPECT_EQ(out, PString("> 2026 was"));
}

TEST(PimHighlights, Header) {
  PString out;
  bookNoteHeader("Kim", "Rudyard Kipling", out);
  EXPECT_EQ(out, PString(kKimHeader));
  bookNoteHeader("Kim", "", out);
  EXPECT_EQ(out, PString("*Kim*"));
  bookNoteHeader("  The\n  *Jungle*\tBook ", " Rudyard \n Kipling ", out);
  EXPECT_EQ(out, PString("*The \\*Jungle\\* Book* \xE2\x80\x94 Rudyard Kipling"));
}

TEST(PimHighlights, ChapterIsCleaned) {
  PString out;
  highlightEntry("x", 1, " Part\n  One_\t", out);
  EXPECT_EQ(out, PString("> x\n\n*Part One\\_*"));
}

TEST(PimHighlights, AppendEntry) {
  PString body("*Kim*\n\n> one\n\n*Chapter 1*\n\n");
  appendEntry(body, PString("> two\n\n*Chapter 1*"));
  EXPECT_EQ(body, PString("*Kim*\n\n> one\n\n*Chapter 1*\n\n> two\n\n*Chapter 1*"));
  PString empty;
  appendEntry(empty, PString("> x"));
  EXPECT_EQ(empty, PString("> x"));
}

TEST(PimHighlights, NotePerHighlight) {
  PString title;
  PString body;
  const char* quote = "\xE2\x80\x83The Great Game that never ceases day and night.";
  highlightNote(quote, std::strlen(quote), kim(), title, body);
  EXPECT_EQ(title, PString("The Great Game that never ceases day and night."));
  EXPECT_EQ(body, PString("> The Great Game that never ceases day and night.\n\n*Chapter 3*\n\n") + kKimHeader);
}

TEST(PimHighlights, LongFirstLineGivesACutTitle) {
  PString title;
  PString body;
  const char* quote =
      "Now Kim did not know the word for it, but he was aware that the old man was talking of matters beyond him.";
  highlightNote(quote, std::strlen(quote), kim(), title, body);
  EXPECT_EQ(title, PString("Now Kim did not know the word for it, but he was aware that"));
  EXPECT_NE(body.find("beyond him."), PString::npos);  // the body keeps the whole quote
}

// Spec reader-to-notes "Quote from a book".
TEST(PimHighlights, QuoteFromABook) {
  store_test::Device device;
  store_test::Device::Session s(device);
  ASSERT_TRUE(send(s.store, "Who is the Hindu?"));
  const Item note = onlyNote(s.store);
  EXPECT_EQ(note.title, PString("Kim"));
  EXPECT_EQ(note.body, PString(kKimHeader) + "\n\n> Who is the Hindu?\n\n*Chapter 3*");
  EXPECT_EQ(note.sourceKind, static_cast<uint8_t>(SourceKind::Book));
  EXPECT_EQ(note.sourceReference, PString("/Books/kim.epub"));
  EXPECT_EQ(note.sourceFrom, PString("Kim \xE2\x80\x94 Rudyard Kipling"));  // "From the book Kim — Rudyard Kipling"
  EXPECT_EQ(note.notebook, s.store.defaultNotebook());
}

// Spec reader-to-notes "Second highlight from the same book".
TEST(PimHighlights, SecondHighlightFromTheSameBook) {
  store_test::Device device;
  store_test::Device::Session s(device);
  ASSERT_TRUE(send(s.store, "one"));
  ASSERT_TRUE(send(s.store, "two"));  // the same chapter: named again
  EXPECT_EQ(onlyNote(s.store).body, PString(kKimHeader) + "\n\n> one\n\n*Chapter 3*\n\n> two\n\n*Chapter 3*");
}

TEST(PimHighlights, EmptyAuthor) {
  store_test::Device device;
  store_test::Device::Session s(device);
  HighlightSource source = kim();
  source.author = "";
  ASSERT_TRUE(send(s.store, "one", source));
  const Item note = onlyNote(s.store);
  EXPECT_EQ(note.sourceFrom, PString("Kim"));
  EXPECT_EQ(note.body, PString("*Kim*\n\n> one\n\n*Chapter 3*"));
}

TEST(PimHighlights, BookWithoutATitleUsesTheFileName) {
  store_test::Device device;
  store_test::Device::Session s(device);
  HighlightSource source = kim();
  source.book = " ";
  source.path = "/Books/Old Tales.v2.epub";
  ASSERT_TRUE(send(s.store, "one", source));
  ASSERT_TRUE(send(s.store, "two", source));  // found again by that name
  const Item note = onlyNote(s.store);
  EXPECT_EQ(note.title, PString("Old Tales.v2"));
  EXPECT_EQ(note.body.compare(0, 14, "*Old Tales.v2*"), 0);
  EXPECT_NE(note.body.find("> two"), PString::npos);

  store_test::Device other;
  store_test::Device::Session t(other);
  ASSERT_TRUE(send(t.store, "Lone line", source, false));
  const Item single = onlyNote(t.store);
  EXPECT_EQ(single.title, PString("Lone line"));
  EXPECT_NE(single.body.find("*Old Tales.v2* \xE2\x80\x94 Rudyard Kipling"), PString::npos);
  EXPECT_EQ(single.sourceFrom, PString("Old Tales.v2 \xE2\x80\x94 Rudyard Kipling"));
}

TEST(PimHighlights, OtherBookOrSameTitleElsewhereMakesANewNote) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item typed = store_test::withRoles("Kim", kRoleNote);  // the user's own note, no book source
  ASSERT_TRUE(s.store.createItem(typed));
  ASSERT_TRUE(send(s.store, "one"));
  HighlightSource other = kim();
  other.path = "/Books/kim (2).epub";
  ASSERT_TRUE(send(s.store, "two", other));
  EXPECT_EQ(notes(s.store).size(), 3u);
  Item mine;
  ASSERT_TRUE(s.store.getItem(typed.id, mine));
  EXPECT_TRUE(mine.body.empty());
}

TEST(PimHighlights, RenamedOrTrashedBookNoteMakesANewNote) {
  store_test::Device device;
  store_test::Device::Session s(device);
  ASSERT_TRUE(send(s.store, "one"));
  Item renamed = onlyNote(s.store);
  renamed.title = "Kim notes";
  ASSERT_TRUE(s.store.saveItem(renamed));
  ASSERT_TRUE(send(s.store, "two"));
  EXPECT_EQ(notes(s.store).size(), 2u);
  Item kept;
  ASSERT_TRUE(s.store.getItem(renamed.id, kept));
  EXPECT_EQ(kept.body.find("> two"), PString::npos);

  store_test::Device other;
  store_test::Device::Session t(other);
  ASSERT_TRUE(send(t.store, "one"));
  const RecordId first = notes(t.store)[0];
  ASSERT_TRUE(t.store.trashItem(first));
  ASSERT_TRUE(send(t.store, "two"));
  const Item fresh = onlyNote(t.store);  // the trashed one is not listed
  EXPECT_NE(fresh.id, first);
  EXPECT_EQ(fresh.body, PString(kKimHeader) + "\n\n> two\n\n*Chapter 3*");
}

TEST(PimHighlights, PerHighlightAndChosenNotebook) {
  store_test::Device device;
  store_test::Device::Session s(device);
  RecordId reading;
  ASSERT_TRUE(s.store.createNotebook(PString("Reading"), RecordId{}, reading));
  ASSERT_TRUE(send(s.store, "one", kim(), false, reading));
  ASSERT_TRUE(send(s.store, "two", kim(), false, reading));
  const PVector<RecordId> made = notes(s.store);
  ASSERT_EQ(made.size(), 2u);
  for (const RecordId& id : made) {
    Item note;
    ASSERT_TRUE(s.store.getItem(id, note));
    EXPECT_EQ(note.notebook, reading);
    EXPECT_EQ(note.sourceReference, PString("/Books/kim.epub"));
  }
  // A notebook that no longer exists: the default one.
  RecordId gone{};
  gone[0] = 0x55;
  ASSERT_TRUE(send(s.store, "three", kim(), false, gone));
  bool sawDefault = false;
  for (const RecordId& id : notes(s.store)) {
    Item note;
    ASSERT_TRUE(s.store.getItem(id, note));
    if (note.title == PString("three")) sawDefault = note.notebook == s.store.defaultNotebook();
  }
  EXPECT_TRUE(sawDefault);
}

TEST(PimHighlights, HiddenPrivateBookNoteIsNotWritten) {
  store_test::Device device;
  store_test::Device::Session s(device);
  ASSERT_TRUE(send(s.store, "one"));
  const RecordId first = notes(s.store)[0];
  Item note;
  ASSERT_TRUE(s.store.getItem(first, note));
  note.isPrivate = true;
  ASSERT_TRUE(s.store.saveItem(note));
  s.store.setPrivateShown(false);
  ASSERT_TRUE(send(s.store, "two"));
  Item kept;
  ASSERT_TRUE(s.store.getItem(first, kept));
  EXPECT_EQ(kept.body, PString(kKimHeader) + "\n\n> one\n\n*Chapter 3*");
  s.store.setPrivateShown(true);
  EXPECT_EQ(notes(s.store).size(), 2u);
}

TEST(PimHighlights, NothingToSend) {
  store_test::Device device;
  store_test::Device::Session s(device);
  EXPECT_FALSE(send(s.store, "  \n"));
  EXPECT_TRUE(notes(s.store).empty());
}

TEST(PimHighlights, ReadOnlyStore) {
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    ASSERT_TRUE(send(s.store, "one"));
  }
  // A newer format version: the store opens read-only (as in BackupTest).
  std::vector<uint8_t>& bytes = device.card.mutableContents("/CrossPDA/records-1.log");
  bytes[46] = 2;
  const uint32_t size = bytes[2] | bytes[3] << 8 | bytes[4] << 16 | bytes[5] << 24;
  const uint32_t crc = pim::crc32(bytes.data(), size - 4);
  for (int i = 0; i < 4; ++i) bytes[size - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
  store_test::Device::Session s(device);
  ASSERT_FALSE(s.store.writable());
  EXPECT_FALSE(send(s.store, "two"));
}

TEST(PimHighlights, BookNotesTeachNoWords) {
  LearnedWords words;
  Item note;
  note.title = "Kim";
  note.body = "> Zamzammah gun";
  note.sourceKind = static_cast<uint8_t>(SourceKind::Book);
  EXPECT_FALSE(learnFromItem(words, nullptr, note));
  note.sourceKind = static_cast<uint8_t>(SourceKind::SharedText);
  EXPECT_TRUE(learnFromItem(words, nullptr, note));
}

// Share, Note, Add to from a book (spec reader-to-notes "Send a highlight to
// Notes"): the book named before the quote unless the note is this book's.
TEST(PimHighlights, AppendHighlightNamesTheBook) {
  HighlightSource source;
  source.path = "/books/kim.epub";
  source.book = "Kim";
  source.author = "Kipling";
  source.chapter = "One";
  Item note;
  note.body = "Shopping";
  ASSERT_TRUE(appendHighlight(note, "the gun", 7, source, 1000));
  EXPECT_EQ(note.body, "Shopping\n\n*Kim* \xE2\x80\x94 Kipling\n\n> the gun\n\n*One*");
  Item book;
  book.sourceReference = "/books/kim.epub";
  book.body = "*Kim*";
  ASSERT_TRUE(appendHighlight(book, "more", 4, source, 1000));
  EXPECT_EQ(book.body, "*Kim*\n\n> more\n\n*One*");
}

// Share from a book shows the text it added (owner, 2026-12-24): the last
// entry's first quote line.
TEST(PimHighlights, LastHighlightStart) {
  const PString body = "*Kim*\n\n> first\n\n*One*\n\n> two\n> lines\n\n*Two*";
  EXPECT_EQ(lastHighlightStart(body), body.find("> two"));
  EXPECT_EQ(lastHighlightStart("> only"), 0u);
  EXPECT_EQ(lastHighlightStart("Shopping\n> not after a blank line"), PString::npos);
  EXPECT_EQ(lastHighlightStart(""), PString::npos);
  // A new note when not one per book: the book line after the entry.
  EXPECT_EQ(lastHighlightStart("> q\n\n*Ch*\n\n*Book*"), 0u);
  // A CRLF body keeps its "\r" before the blank line appendEntry() adds.
  const PString crlf = "Shop\r\n\n> q";
  EXPECT_EQ(lastHighlightStart(crlf), crlf.find("> q"));
}

TEST(PimHighlights, AppendHighlightKeepsAFullBody) {
  HighlightSource source;
  source.path = "/books/kim.epub";
  Item note;
  note.body = "Notes";
  EXPECT_FALSE(appendHighlight(note, "the gun", 7, source, 12));
  EXPECT_EQ(note.body, "Notes");
  EXPECT_FALSE(appendHighlight(note, "  ", 2, source, 1000));  // no text
  EXPECT_EQ(note.body, "Notes");
}

// Share from a book opens the note written (owner, 2026-12-19).
TEST(PimHighlights, SavedNoteIsReported) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const HighlightSource source = kim();
  RecordId first{};
  ASSERT_TRUE(sendHighlight(s.store, "one", 3, source, true, RecordId{}, &first));
  EXPECT_EQ(first, onlyNote(s.store).id);
  RecordId joined{};
  ASSERT_TRUE(sendHighlight(s.store, "two", 3, source, true, RecordId{}, &joined));
  EXPECT_EQ(joined, first);  // the book's note
  RecordId own{};
  ASSERT_TRUE(sendHighlight(s.store, "three", 5, source, false, RecordId{}, &own));
  EXPECT_NE(own, first);
  Item note;
  ASSERT_TRUE(s.store.getItem(own, note));
  EXPECT_EQ(note.title, PString("three"));
}
