#include <PimNoteEdit.h>
#include <gtest/gtest.h>

#include <string>

using namespace pim;
using namespace pim::ui;

namespace {

void typed(const std::string& text, PString& title, PString& body) {
  noteFromTyping(text.c_str(), text.size(), title, body);
}

}  // namespace

// Spec pim-navigation "Quick note": the typed text is kept in the note.
TEST(PimNoteEdit, ShortTextIsTheTitle) {
  PString title, body;
  typed("  Call the plumber ", title, body);
  EXPECT_EQ(title, "Call the plumber");
  EXPECT_TRUE(body.empty());
}

TEST(PimNoteEdit, LongTextIsKeptAsTheBody) {
  const std::string text =
      "Ask Bob about the gates and whether the posts should be set in concrete or gravel this time";  // 91 bytes
  PString title, body;
  typed(text, title, body);
  EXPECT_EQ(body, text.c_str());
  EXPECT_EQ(title, "Ask Bob about the gates and whether the posts should be set");
  EXPECT_LE(title.size(), kTypedTitleMax);

  const std::string word(80, 'x');
  typed(word, title, body);
  EXPECT_EQ(title.size(), kTypedTitleMax);

  std::string accents;
  for (int i = 0; i < 40; ++i) accents += "\xC3\xA9";  // 80 bytes, no spaces
  typed(accents, title, body);
  EXPECT_EQ(title.size(), kTypedTitleMax);  // 30 whole characters
}

TEST(PimNoteEdit, AddingLines) {
  PString body;
  appendLine(body, " - [ ] Buy posts ", 17);
  EXPECT_EQ(body, "- [ ] Buy posts");
  appendLine(body, "Dig holes", 9);
  EXPECT_EQ(body, "- [ ] Buy posts\nDig holes");
  body += "\n";
  appendLine(body, "Done", 4);
  EXPECT_EQ(body, "- [ ] Buy posts\nDig holes\nDone");
  appendLine(body, "   ", 3);
  EXPECT_EQ(body, "- [ ] Buy posts\nDig holes\nDone");
}

TEST(PimNoteEdit, BodiesUpToTheLimitAreEditedWhole) {
  EXPECT_TRUE(bodyEditableInKeyboard(PString("One line")));
  EXPECT_TRUE(bodyEditableInKeyboard(PString()));
  EXPECT_TRUE(bodyEditableInKeyboard(PString("Two\nlines")));
  EXPECT_TRUE(bodyEditableInKeyboard(PString(kBodyEditMax, 'x')));
  EXPECT_FALSE(bodyEditableInKeyboard(PString(kBodyEditMax + 1, 'x')));
  EXPECT_FALSE(bodyEditableInKeyboard(PString("Windows\r\nlines")));
}

TEST(PimNoteEdit, AnEmptyTitleKeepsTheOldOne) {
  PString title("Fencing plan");
  EXPECT_FALSE(titleFromTyping("   ", 3, title));
  EXPECT_EQ(title, "Fencing plan");
  EXPECT_TRUE(titleFromTyping(" Fence ", 7, title));
  EXPECT_EQ(title, "Fence");
}
