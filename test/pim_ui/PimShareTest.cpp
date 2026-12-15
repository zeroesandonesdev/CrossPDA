#include <PimNoteEdit.h>
#include <PimShare.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>

using namespace pim;
using namespace pim::ui;

namespace {

PString one(const char* text, const size_t max = kTypedTitleMax) {
  PString out;
  shareOneLine(text, std::strlen(text), max, out);
  return out;
}

}  // namespace

// Spec "An event from a note": "Dentist" becomes the title as it is.
TEST(PimShare, TitleIsTheText) {
  PString title;
  ASSERT_TRUE(shareTitle("Dentist", 7, title));
  EXPECT_EQ(title, "Dentist");
}

TEST(PimShare, TitleIsOneLineOfPlainText) {
  EXPECT_EQ(one("Ring **the** bank\nabout the  loan"), "Ring the bank about the loan");
  EXPECT_EQ(one("- buy milk\r\n- buy eggs"), "buy milk buy eggs");
  EXPECT_EQ(one("  \n\t spaced \n "), "spaced");
}

TEST(PimShare, TitleIsCutAtAWord) {
  const std::string longText(29, 'a');  // two words fit in 60, three do not
  const std::string text = longText + " " + longText + " " + longText;
  PString title;
  ASSERT_TRUE(shareTitle(text.c_str(), text.size(), title));
  EXPECT_EQ(std::string(title.c_str(), title.size()), longText + " " + longText);
  EXPECT_LE(title.size(), kTypedTitleMax);
  // One long word: cut between characters, never inside one.
  std::string word;
  for (int i = 0; i < 40; ++i) word += "\xC3\xA9";  // é
  EXPECT_EQ(one(word.c_str(), 9).size(), 8u);
}

TEST(PimShare, NothingSharedMakesNoTitle) {
  PString title = "kept";
  EXPECT_FALSE(shareTitle(" \n ", 3, title));
  EXPECT_TRUE(title.empty());
}

TEST(PimShare, NoteTakesItsFirstLineAsTheTitle) {
  PString title;
  PString body;
  const char* text = "Rondo in A\nPractise the left hand.";
  ASSERT_TRUE(shareNote(text, std::strlen(text), title, body));
  EXPECT_EQ(title, "Rondo in A");
  EXPECT_EQ(body, "Practise the left hand.");
  EXPECT_FALSE(shareNote("\n\n", 2, title, body));
}

TEST(PimShare, ContactNameSplitsAtTheLastWord) {
  PString first;
  PString last;
  ASSERT_TRUE(shareName("Sam Jones", 9, first, last));
  EXPECT_EQ(first, "Sam");
  EXPECT_EQ(last, "Jones");
  ASSERT_TRUE(shareName(" Mary  Ann\nSmith ", 17, first, last));
  EXPECT_EQ(first, "Mary Ann");
  EXPECT_EQ(last, "Smith");
  ASSERT_TRUE(shareName("Sam", 3, first, last));
  EXPECT_EQ(first, "Sam");
  EXPECT_TRUE(last.empty());
  EXPECT_FALSE(shareName("  ", 2, first, last));
}

// Spec "Adding to a contact": the number goes on a new line of the notes.
TEST(PimShare, AddToPutsTheTextOnANewLine) {
  PString notes = "Met at the fair.";
  ASSERT_TRUE(appendShared(notes, "07700 900123", 12, 1024));
  EXPECT_EQ(notes, "Met at the fair.\n07700 900123");
  PString empty;
  ASSERT_TRUE(appendShared(empty, " text \n", 7, 1024));
  EXPECT_EQ(empty, "text");
  PString ended = "line\n";
  ASSERT_TRUE(appendShared(ended, "more", 4, 1024));
  EXPECT_EQ(ended, "line\nmore");
  PString crlf = "a\r\nb";
  ASSERT_TRUE(appendShared(crlf, "c", 1, 1024));
  EXPECT_EQ(crlf, "a\r\nb\r\nc");
}

TEST(PimShare, AddToRefusesBlankOrTooLong) {
  PString body = "abc";
  EXPECT_FALSE(appendShared(body, " \n", 2, 1024));
  EXPECT_FALSE(appendShared(body, "defg", 4, 7));
  EXPECT_EQ(body, "abc");
  EXPECT_TRUE(appendShared(body, "def", 3, 7));
  EXPECT_EQ(body, "abc\ndef");
}

TEST(PimShare, MarkersAloneAreNoText) {
  PString title = "kept";
  const char* markers = "- [ ] \n- \n# ";  // an empty box, list item and heading
  EXPECT_FALSE(shareTitle(markers, std::strlen(markers), title));
  EXPECT_TRUE(title.empty());
}

TEST(PimShare, LongTextStaysWithinTheLimits) {
  std::string text;
  for (int i = 0; i < 400; ++i) text += "word" + std::to_string(i) + (i % 7 == 6 ? "\n" : " ");
  PString title;
  ASSERT_TRUE(shareTitle(text.c_str(), text.size(), title));
  EXPECT_LE(title.size(), kTypedTitleMax);
  EXPECT_EQ(std::string(title.c_str(), 11), "word0 word1");
  EXPECT_NE(title.back(), ' ');
  PString first;
  PString last;
  ASSERT_TRUE(shareName(text.c_str(), text.size(), first, last));
  EXPECT_LE(first.size(), kShareNameMax);
  EXPECT_LE(last.size(), kShareNameMax);
  EXPECT_FALSE(first.empty());
  EXPECT_FALSE(last.empty());
}

TEST(PimShare, AddToABodyEndingInCrLf) {
  PString body = "a\r\nb\r\n";
  ASSERT_TRUE(appendShared(body, "c", 1, 1024));
  EXPECT_EQ(body, "a\r\nb\r\nc");
}
