#include <PimStyledDoc.h>
#include <PimStyledLayout.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

using namespace pim;
using namespace pim::ui;

namespace {

// 10 px a byte; bold 12 px, so styled widths show; placeholders 50 px.
class FixedMeasure final : public TextMeasure {
 public:
  int textWidth(TextFont, const uint8_t style, const char*, const size_t length) const override {
    return static_cast<int>(length) * ((style & kStyleBold) ? 12 : 10);
  }
  int lineHeight(TextFont) const override { return 20; }
  int spaceWidth(TextFont) const override { return 10; }
  int placeholderWidth(TextFont, uint8_t, RunKind, const char*, size_t) const override { return 50; }
};

StyledDoc docOf(const char* text) {
  StyledDoc doc;
  doc.open(text, std::strlen(text));
  return doc;
}

std::string bodyOf(const StyledDoc& doc) { return std::string(doc.text().data(), doc.text().size()); }

void typeText(StyledDoc& doc, const char* text) {
  for (const char* c = text; *c; ++c) ASSERT_TRUE(doc.type(c, 1));
}

std::vector<std::string> rowsOf(const char* text, const int width) {
  StyledDoc doc = docOf(text);
  StyledLine line;
  doc.readLine(0, line);
  const FixedMeasure measure;
  PVector<StyledRow> rows;
  wrapStyledLine(doc.text().data(), line, lineLook(line, width), width, measure, rows);
  std::vector<std::string> out;
  for (const StyledRow& r : rows) out.emplace_back(line.text.data() + r.start, r.end - r.start);
  return out;
}

using Rows = std::vector<std::string>;

}  // namespace

// --- Line markers ---

TEST(PimStyledDoc, Markers) {
  StyledDoc doc = docOf("  * item\n3) third\n- [x] done\nplain");
  StyledLine line;
  PString out;
  doc.readLine(0, line);
  markerFor(doc.text().data(), line, BlockKind::Checkbox, 0, out);
  EXPECT_EQ(out, "  - [ ] ");  // the indent is kept
  continuationMarker(doc.text().data(), line, out);
  EXPECT_EQ(out, "  * ");
  doc.readLine(1, line);
  continuationMarker(doc.text().data(), line, out);
  EXPECT_EQ(out, "4) ");
  doc.readLine(2, line);
  continuationMarker(doc.text().data(), line, out);
  EXPECT_EQ(out, "- [ ] ");  // the next box is unticked
  doc.readLine(3, line);
  continuationMarker(doc.text().data(), line, out);
  EXPECT_EQ(out, "");
  markerFor(doc.text().data(), line, BlockKind::Heading, 2, out);
  EXPECT_EQ(out, "## ");
}

// --- Rows ---

TEST(PimStyledDoc, RowsKeepSpaces) {
  EXPECT_EQ(rowsOf("aa bb cc", 50), (Rows{"aa bb ", "cc"}));
  EXPECT_EQ(rowsOf("a   b", 200), (Rows{"a   b"}));  // every space kept
  EXPECT_EQ(rowsOf("", 50), (Rows{""}));
  EXPECT_EQ(rowsOf("abcdefgh", 50), (Rows{"abcde", "fgh"}));  // a word too wide breaks
  // Bold is wider here: "**bbbb**" is 48 px, so "aa " (30) and it don't share 60 px.
  EXPECT_EQ(rowsOf("aa **bbbb**", 60), (Rows{"aa ", "bbbb"}));
  // A word across runs doesn't break between them.
  EXPECT_EQ(rowsOf("x Warm**ing**", 80), (Rows{"x ", "Warming"}));
}

TEST(PimStyledDoc, RowsAndCarets) {
  StyledDoc doc = docOf("aa ![img](x.png) bb");
  StyledLine line;
  doc.readLine(0, line);
  const FixedMeasure measure;
  const LineLook look = lineLook(line, 100);
  PVector<StyledRow> rows;
  wrapStyledLine(doc.text().data(), line, look, 100, measure, rows);
  ASSERT_EQ(rows.size(), 2u);  // "aa " + the 50 px link fit 100 px; " bb" wraps
  const uint32_t linkEnd = rows[0].end - 1;  // before the space after it
  EXPECT_EQ(styledWidth(doc.text().data(), line, look, 0, linkEnd, measure), 80);
  // A tap on the link's right half is after it; never inside.
  EXPECT_EQ(colAtX(doc.text().data(), line, look, rows, 0, 70, measure), linkEnd);
  EXPECT_EQ(colAtX(doc.text().data(), line, look, rows, 0, 40, measure), 3u);
  EXPECT_EQ(rowOfCol(rows, rows[1].start), 1u);  // at the wrap: the next row
  // List items are indented behind their marker.
  StyledDoc list = docOf("- item");
  list.readLine(0, line);
  EXPECT_EQ(lineLook(line, 400).indent, kMarkerWidth);
}

// --- Editing ---

TEST(PimStyledDoc, TypingAndCaret) {
  StyledDoc doc = docOf("Do the **Warm-up**");
  doc.setCaret(DocPos{0, 11});
  EXPECT_EQ(doc.typingStyle(), kStyleBold);
  typeText(doc, "ing");
  EXPECT_EQ(bodyOf(doc), "Do the **Warming-up**");
  EXPECT_EQ(doc.caret().col, 14u);
  EXPECT_EQ(doc.takeChangedFrom(), 0u);
  EXPECT_EQ(doc.takeChangedFrom(), doc.lineCount());  // taken
}

// Spec "Bold as you type", through the formatting row.
TEST(PimStyledDoc, BoldAsYouType) {
  StyledDoc doc = docOf("Plan ");
  doc.setCaret(DocPos{0, 5});
  EXPECT_EQ(doc.styleButton(kStyleBold), StyleButton::Pending);
  EXPECT_TRUE(doc.styleShown(kStyleBold));
  typeText(doc, "Note");
  EXPECT_EQ(doc.styleButton(kStyleBold), StyleButton::Pending);
  EXPECT_FALSE(doc.styleShown(kStyleBold));
  typeText(doc, " later");
  EXPECT_EQ(bodyOf(doc), "Plan **Note** later");
}

TEST(PimStyledDoc, EnterInLists) {
  StyledDoc doc = docOf("1. one");
  doc.setCaret(DocPos{0, 3});
  ASSERT_TRUE(doc.enter());
  EXPECT_EQ(bodyOf(doc), "1. one\n2. ");
  EXPECT_EQ(doc.caret().line, 1u);
  typeText(doc, "two");
  ASSERT_TRUE(doc.enter());
  ASSERT_TRUE(doc.enter());  // on the empty item: the list ends
  EXPECT_EQ(bodyOf(doc), "1. one\n2. two\n");
  EXPECT_EQ(doc.caret().line, 2u);

  StyledDoc boxes = docOf("- [x] done");
  boxes.setCaret(DocPos{0, 4});
  ASSERT_TRUE(boxes.enter());
  EXPECT_EQ(bodyOf(boxes), "- [x] done\n- [ ] ");

  StyledDoc heading = docOf("# Plan");
  heading.setCaret(DocPos{0, 4});
  ASSERT_TRUE(heading.enter());
  EXPECT_EQ(bodyOf(heading), "# Plan\n");  // a heading is followed by text
}

TEST(PimStyledDoc, BackspaceRemovesMarkerFirst) {
  StyledDoc doc = docOf("one\n- **two**");
  doc.setCaret(DocPos{1, 0});
  ASSERT_TRUE(doc.backspace());
  EXPECT_EQ(bodyOf(doc), "one\n**two**");
  ASSERT_TRUE(doc.backspace());  // then joins
  EXPECT_EQ(bodyOf(doc), "one**two**");
  EXPECT_EQ(doc.caret().line, 0u);
  EXPECT_EQ(doc.caret().col, 3u);
  EXPECT_EQ(doc.lineCount(), 1u);
  EXPECT_FALSE(docOf("x").backspace());  // nothing before the caret
}

TEST(PimStyledDoc, LineButtons) {
  StyledDoc doc = docOf("a\nb\nc");
  doc.setCaret(DocPos{0, 0});
  doc.setCaret(DocPos{1, 1}, true);  // lines 0 and 1 selected
  ASSERT_TRUE(doc.lineButton(LineButton::Bullet));
  EXPECT_EQ(bodyOf(doc), "- a\n- b\nc");
  EXPECT_TRUE(doc.lineShown(LineButton::Bullet));
  ASSERT_TRUE(doc.lineButton(LineButton::Checkbox));
  EXPECT_EQ(bodyOf(doc), "- [ ] a\n- [ ] b\nc");
  ASSERT_TRUE(doc.lineButton(LineButton::Checkbox));  // off again
  EXPECT_EQ(bodyOf(doc), "a\nb\nc");

  StyledDoc heading = docOf("Plan");
  for (const char* expected : {"# Plan", "## Plan", "### Plan", "Plan"}) {
    ASSERT_TRUE(heading.lineButton(LineButton::Heading));
    EXPECT_EQ(bodyOf(heading), expected);
  }
}

TEST(PimStyledDoc, SelectionEdits) {
  StyledDoc doc = docOf("one two\nthree");
  doc.selectWord(DocPos{0, 5});
  EXPECT_EQ(doc.selectionStart().col, 4u);
  EXPECT_EQ(doc.selectionEnd().col, 7u);
  EXPECT_EQ(doc.styleButton(kStyleItalic), StyleButton::Changed);
  EXPECT_EQ(bodyOf(doc), "one *two*\nthree");
  // A selection over two lines: typing replaces it.
  doc.setCaret(DocPos{0, 4});
  doc.setCaret(DocPos{1, 2}, true);
  typeText(doc, "X");
  EXPECT_EQ(bodyOf(doc), "one Xree");
  // Bold over several lines.
  StyledDoc lines = docOf("ab\ncd");
  lines.setCaret(DocPos{0, 1});
  lines.setCaret(DocPos{1, 1}, true);
  EXPECT_EQ(lines.styleButton(kStyleBold), StyleButton::Changed);
  EXPECT_EQ(bodyOf(lines), "a**b**\n**c**d");
  EXPECT_TRUE(lines.styleShown(kStyleBold));
  EXPECT_EQ(lines.styleButton(kStyleBold), StyleButton::Changed);
  EXPECT_EQ(bodyOf(lines), "ab\ncd");
}

TEST(PimStyledDoc, CaretMoves) {
  StyledDoc doc = docOf("ab\n![x](y)c");
  doc.setCaret(DocPos{0, 2});
  ASSERT_TRUE(doc.moveRight());
  EXPECT_EQ(doc.caret().line, 1u);
  ASSERT_TRUE(doc.moveRight());  // over the link in one step
  EXPECT_EQ(doc.caret().col, 7u);
  ASSERT_TRUE(doc.moveLeft());
  EXPECT_EQ(doc.caret().col, 0u);
  ASSERT_TRUE(doc.moveLeft());
  EXPECT_EQ(doc.caret().line, 0u);
  EXPECT_EQ(doc.caret().col, 2u);
  doc.setCaret(DocPos{1, 3});  // inside the link: moved to its start
  EXPECT_EQ(doc.caret().col, 0u);
}

// The line table follows fence edits: lines below are read with their new state.
TEST(PimStyledDoc, FenceEditsReindex) {
  StyledDoc doc = docOf("a\n```\n*b*\n```");
  StyledLine line;
  doc.readLine(2, line);
  EXPECT_TRUE(line.isCode());
  doc.setCaret(DocPos{1, 0});
  ASSERT_TRUE(doc.backspace());  // joins "a```": the fence is gone
  doc.readLine(1, line);
  EXPECT_FALSE(line.isCode());
  EXPECT_EQ(line.text, "b");
}

TEST(PimStyledDoc, LongPressWordKeepsApostrophes) {
  StyledDoc doc = docOf("I don't  know");
  doc.selectWord(DocPos{0, 3});
  EXPECT_EQ(doc.selectionStart(), (DocPos{0, 2}));
  EXPECT_EQ(doc.selectionEnd(), (DocPos{0, 7}));
  doc.selectWord(DocPos{0, 7});  // at the word's end
  EXPECT_EQ(doc.selectionStart(), (DocPos{0, 2}));
  doc.selectWord(DocPos{0, 8});  // between two spaces: nothing selected
  EXPECT_FALSE(doc.hasSelection());
}

TEST(PimStyledDoc, BoldComesOffAcrossCode) {
  StyledDoc doc = docOf("**one**\n```\ncode\n```\n**two**");
  doc.setSelection(DocPos{0, 0}, DocPos{4, 3});
  EXPECT_TRUE(doc.styleShown(kStyleBold));
  EXPECT_EQ(doc.styleButton(kStyleBold), StyleButton::Changed);
  EXPECT_EQ(bodyOf(doc), "one\n```\ncode\n```\ntwo");
}

TEST(PimStyledDoc, OpenRefusesTooLong) {
  StyledDoc doc = docOf("kept");
  const std::string tooLong(kStyledBodyMax + 1, 'x');
  EXPECT_FALSE(doc.open(tooLong.data(), tooLong.size()));
  EXPECT_EQ(bodyOf(doc), "kept");
  StyledDoc empty;
  EXPECT_EQ(empty.lineCount(), 1u);
}

TEST(PimStyledDoc, CrLfLines) {
  StyledDoc doc = docOf("one\r\ntwo");
  ASSERT_EQ(doc.lineCount(), 2u);
  StyledLine line;
  doc.readLine(0, line);
  EXPECT_EQ(std::string(line.text.data(), line.size()), "one");
  doc.setCaret(DocPos{1, 3});
  typeText(doc, "!");
  EXPECT_EQ(bodyOf(doc), "one\r\ntwo!");
}

// A tap on the note view opens the editor at the tapped source byte.
TEST(PimStyledDoc, PositionOfASourceByte) {
  StyledDoc doc = docOf("red fence\n- **big** gate");
  EXPECT_EQ(doc.posAtSource(0), (DocPos{0, 0}));
  EXPECT_EQ(doc.posAtSource(4), (DocPos{0, 4}));
  EXPECT_EQ(doc.posAtSource(9), (DocPos{0, 9}));  // the line's end
  // "- **" is hidden: its bytes go to the text after it.
  EXPECT_EQ(doc.posAtSource(10), (DocPos{1, 0}));
  EXPECT_EQ(doc.posAtSource(14), (DocPos{1, 0}));
  EXPECT_EQ(doc.posAtSource(15), (DocPos{1, 1}));  // after "b"
  EXPECT_EQ(doc.posAtSource(100), (DocPos{1, 8}));
}

// An escape's backslash is hidden: bytes after it map one column back.
TEST(PimStyledDoc, PositionAfterAnEscape) {
  StyledDoc doc = docOf("2\\*3");
  EXPECT_EQ(doc.posAtSource(1), (DocPos{0, 1}));
  EXPECT_EQ(doc.posAtSource(2), (DocPos{0, 1}));
  EXPECT_EQ(doc.posAtSource(3), (DocPos{0, 2}));
}

// The editor shows a link as written, so its bytes map one to one; a code
// line shows its source as written too.
TEST(PimStyledDoc, PositionInALinkAndInCode) {
  StyledDoc link = docOf("see [name](:/id) ok");
  EXPECT_EQ(link.posAtSource(4), (DocPos{0, 4}));
  EXPECT_EQ(link.posAtSource(6), (DocPos{0, 6}));
  EXPECT_EQ(link.posAtSource(12), (DocPos{0, 12}));
  EXPECT_EQ(link.posAtSource(17), (DocPos{0, 17}));
  StyledDoc code = docOf("```\ncode x\n```");
  EXPECT_EQ(code.posAtSource(6), (DocPos{1, 2}));
}
