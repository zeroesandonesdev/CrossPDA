#include <PimNoteEdit.h>
#include <gtest/gtest.h>

#include <string>

using namespace pim;
using namespace pim::ui;

namespace {

void typed(const std::string& text, PString& title, PString& body) {
  noteFromEditor(text.c_str(), text.size(), title, body);
}

}  // namespace

// Spec pim-navigation "Quick note": the typed text is kept in the note.
TEST(PimNoteEdit, ShortTextIsTheTitle) {
  PString title, body;
  typed("  Call the plumber ", title, body);
  EXPECT_EQ(title, "Call the plumber");
  EXPECT_TRUE(body.empty());
  typed("", title, body);
  EXPECT_TRUE(title.empty());
  typed("\n  \n", title, body);
  EXPECT_TRUE(title.empty());
}

// The first line with text is the title, as it shows; the rest is the body.
TEST(PimNoteEdit, FirstLineIsTheTitle) {
  PString title, body;
  typed("\n# **Fencing** plan\n- [ ] Buy posts\nDig holes", title, body);
  EXPECT_EQ(title, "Fencing plan");
  EXPECT_EQ(body, "- [ ] Buy posts\nDig holes");
}

TEST(PimNoteEdit, LongTextIsKeptAsTheBody) {
  const std::string text =
      "Ask Bob about the gates and whether the posts should be set in concrete or gravel this time";  // 91 bytes
  PString title, body;
  typed(text + "\nmore", title, body);
  EXPECT_EQ(body, (text + "\nmore").c_str());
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

TEST(PimNoteEdit, AnEmptyTitleKeepsTheOldOne) {
  PString title("Fencing plan");
  EXPECT_FALSE(titleFromTyping("   ", 3, title));
  EXPECT_EQ(title, "Fencing plan");
  EXPECT_TRUE(titleFromTyping(" Fence ", 7, title));
  EXPECT_EQ(title, "Fence");
}

TEST(PimNoteEdit, TitleFromAListOrCode) {
  PString title;
  PString body;
  const std::string list = "- **Buy** posts\nmore";
  noteFromEditor(list.data(), list.size(), title, body);
  EXPECT_EQ(title, "Buy posts");
  EXPECT_EQ(body, "more");
  const std::string code = "```\nls -l\n```\nafter";
  noteFromEditor(code.data(), code.size(), title, body);
  EXPECT_EQ(title, "ls -l");
  EXPECT_EQ(body, code.c_str());  // whole, so the block stays closed
}

// Spec pim-text-entry "New note" (design D42): title and body from one screen.
TEST(PimNoteEdit, ScreenSplitsTitleAndBody) {
  PString title, body;
  const std::string text = "  Shopping \n- milk\n- bread";
  EXPECT_TRUE(noteFromScreen(text.c_str(), text.size(), title, body));
  EXPECT_EQ(std::string(title.c_str()), "Shopping");
  EXPECT_EQ(std::string(body.c_str()), "- milk\n- bread");
}

TEST(PimNoteEdit, ScreenBodyWithoutTitleIsUntitled) {
  PString title, body;
  const std::string text = "\nJust a body";
  EXPECT_TRUE(noteFromScreen(text.c_str(), text.size(), title, body));
  EXPECT_TRUE(title.empty());
  EXPECT_EQ(std::string(body.c_str()), "Just a body");
}

TEST(PimNoteEdit, ScreenTitleOnly) {
  PString title, body;
  const std::string text = "Idea\n";
  EXPECT_TRUE(noteFromScreen(text.c_str(), text.size(), title, body));
  EXPECT_EQ(std::string(title.c_str()), "Idea");
  EXPECT_TRUE(body.empty());
}

TEST(PimNoteEdit, ScreenNothingTypedMakesNoNote) {
  PString title, body;
  const std::string text = "   \n \n\t";
  EXPECT_FALSE(noteFromScreen(text.c_str(), text.size(), title, body));
  const std::string none;
  EXPECT_FALSE(noteFromScreen(none.c_str(), none.size(), title, body));
}
