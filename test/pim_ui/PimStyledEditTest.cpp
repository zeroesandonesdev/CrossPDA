#include <PimStyledEdit.h>
#include <gtest/gtest.h>

#include <chrono>
#include <cstring>
#include <string>

using namespace pim;
using namespace pim::ui;

namespace {

// A body and its lines, read from the top.
struct Doc {
  PString body;
  explicit Doc(const char* text) : body(text) {}

  StyledLine line(const size_t index) const {
    StyledLine out;
    MarkdownLineState state;
    uint32_t start = 0;
    for (size_t i = 0;; ++i) {
      readStyledLine(body.data(), body.size(), start, state, out);
      if (i == index) return out;
      state = out.after;
      start = out.next;
    }
  }
  std::string text() const { return std::string(body.data(), body.size()); }
};

// The visible text as "style:text" pieces joined by "|", grouped by style;
// B bold, I italic, U underline.
std::string shown(const StyledLine& line) {
  std::string out;
  int last = -1;
  for (uint32_t i = 0; i < line.size(); ++i) {
    const char c = line.text[i];
    const uint8_t style = line.styles[i];
    if (style != last) {
      if (last >= 0) out += "|";
      if (style & kStyleBold) out += "B";
      if (style & kStyleItalic) out += "I";
      if (style & kStyleUnderline) out += "U";
      out += ":";
      last = style;
    }
    out += c;
  }
  return out;
}

bool type(Doc& doc, const size_t lineIndex, const uint32_t col, const char* text, const uint8_t style) {
  BodyChange change;
  return insertText(doc.body, doc.line(lineIndex), col, text, std::strlen(text), style, change);
}

}  // namespace

// Spec pim-text-entry "Typing inside bold".
TEST(PimStyledEdit, TypingInsideBold) {
  Doc doc("Do the **Warm-up** first");
  const StyledLine line = doc.line(0);
  EXPECT_EQ(line.text, "Do the Warm-up first");
  EXPECT_EQ(styleAt(line, 11), kStyleBold);
  ASSERT_TRUE(type(doc, 0, 11, "ing", styleAt(line, 11)));
  EXPECT_EQ(doc.text(), "Do the **Warming-up** first");
  EXPECT_EQ(shown(doc.line(0)), ":Do the |B:Warming-up|: first");
}

// At a run's edge the text goes inside the run whose style it takes.
TEST(PimStyledEdit, TypingAtRunEdges) {
  Doc plainBefore("a **b** c");
  ASSERT_TRUE(type(plainBefore, 0, 2, "X", 0));
  EXPECT_EQ(plainBefore.text(), "a X**b** c");

  Doc boldStart("a **b** c");
  ASSERT_TRUE(type(boldStart, 0, 2, "X", kStyleBold));
  EXPECT_EQ(boldStart.text(), "a **Xb** c");

  Doc boldEnd("a **b** c");
  ASSERT_TRUE(type(boldEnd, 0, 3, "X", kStyleBold));
  EXPECT_EQ(boldEnd.text(), "a **bX** c");

  Doc plainAfter("a **b** c");
  ASSERT_TRUE(type(plainAfter, 0, 3, "X", 0));
  EXPECT_EQ(plainAfter.text(), "a **b**X c");

  Doc italicInsideBold("**a *b* c**");
  ASSERT_TRUE(type(italicInsideBold, 0, 3, "X", kStyleBold | kStyleItalic));
  EXPECT_EQ(italicInsideBold.text(), "**a *bX* c**");
}

// A space typed at a bold word's end can't go inside the markers, so it goes
// after them; the next bold word brings it back inside.
TEST(PimStyledEdit, TypingSpacesInBold) {
  Doc doc("**Note**");
  ASSERT_TRUE(type(doc, 0, 4, " ", kStyleBold));
  EXPECT_EQ(doc.text(), "**Note** ");
  ASSERT_TRUE(type(doc, 0, 5, "x", kStyleBold));
  EXPECT_EQ(doc.text(), "**Note x**");
  EXPECT_EQ(shown(doc.line(0)), "B:Note x");
}

// Text typed in a style different from both sides gets its own markers.
TEST(PimStyledEdit, TypingInAnotherStyle) {
  Doc inside("**abcd**");
  ASSERT_TRUE(type(inside, 0, 2, "X", 0));
  EXPECT_EQ(shown(inside.line(0)), "B:ab|:X|B:cd");

  Doc underline("plain");
  ASSERT_TRUE(type(underline, 0, 5, "U", kStyleUnderline));
  EXPECT_EQ(underline.text(), "plain<u>U</u>");
}

// Spec "Bold a word".
TEST(PimStyledEdit, BoldAWord) {
  Doc doc("Rondo drill");
  uint8_t typing = 0;
  BodyChange change;
  ASSERT_EQ(pressStyleButton(doc.body, doc.line(0), 2, 2, kStyleBold, typing, change), StyleButton::Changed);
  EXPECT_EQ(doc.text(), "**Rondo** drill");
  EXPECT_EQ(typing, kStyleBold);
  EXPECT_EQ(change.start, 0u);
  EXPECT_EQ(change.removed, 11u);
  EXPECT_EQ(change.added, 15u);
  // Again removes it.
  ASSERT_EQ(pressStyleButton(doc.body, doc.line(0), 2, 2, kStyleBold, typing, change), StyleButton::Changed);
  EXPECT_EQ(doc.text(), "Rondo drill");
  EXPECT_EQ(typing, 0);
}

// Spec "Bold as you type": a pending style, switched off at the word's end.
TEST(PimStyledEdit, BoldAsYouType) {
  Doc doc("Plan ");
  uint8_t typing = styleAt(doc.line(0), 5);
  BodyChange change;
  EXPECT_EQ(pressStyleButton(doc.body, doc.line(0), 5, 5, kStyleBold, typing, change), StyleButton::Pending);
  EXPECT_EQ(typing, kStyleBold);
  uint32_t col = 5;
  for (const char* c : {"N", "o", "t", "e"}) {
    ASSERT_TRUE(type(doc, 0, col++, c, typing));
  }
  EXPECT_EQ(doc.text(), "Plan **Note**");
  EXPECT_EQ(pressStyleButton(doc.body, doc.line(0), col, col, kStyleBold, typing, change), StyleButton::Pending);
  EXPECT_EQ(typing, 0);
  for (const char* c : {" ", "l", "a", "t", "e", "r"}) {
    ASSERT_TRUE(type(doc, 0, col++, c, typing));
  }
  EXPECT_EQ(doc.text(), "Plan **Note** later");
  EXPECT_EQ(shown(doc.line(0)), ":Plan |B:Note|: later");
}

// Spec "Removing underline".
TEST(PimStyledEdit, RemovingUnderline) {
  Doc doc("<u>Keep it short</u> please");
  uint8_t typing = 0;
  BodyChange change;
  ASSERT_TRUE(allHaveStyle(doc.line(0), 0, 13, kStyleUnderline));
  ASSERT_EQ(pressStyleButton(doc.body, doc.line(0), 0, 13, kStyleUnderline, typing, change), StyleButton::Changed);
  EXPECT_EQ(doc.text(), "Keep it short please");
}

// Toggling part of a run splits it; a mixed selection gets the style.
TEST(PimStyledEdit, TogglingPartsOfRuns) {
  Doc middle("**abcdef**");
  BodyChange change;
  ASSERT_TRUE(toggleStyle(middle.body, middle.line(0), 2, 4, kStyleBold, change));
  EXPECT_EQ(middle.text(), "**ab**cd**ef**");

  Doc mixed("**ab**cd");
  ASSERT_TRUE(toggleStyle(mixed.body, mixed.line(0), 0, 4, kStyleBold, change));
  EXPECT_EQ(mixed.text(), "**abcd**");

  // Italic inside a bold word: '*' markers would merge, so '_' is used.
  Doc nested("**abcd**");
  ASSERT_TRUE(toggleStyle(nested.body, nested.line(0), 2, 4, kStyleItalic, change));
  EXPECT_EQ(shown(nested.line(0)), "B:ab|BI:cd");

  // Spaces at a selection's edges stay outside the markers.
  Doc spaces("one two three");
  ASSERT_TRUE(toggleStyle(spaces.body, spaces.line(0), 3, 8, kStyleBold, change));
  EXPECT_EQ(spaces.text(), "one **two** three");

  // Only spaces: nothing to make bold.
  EXPECT_FALSE(toggleStyle(spaces.body, spaces.line(0), 3, 4, kStyleBold, change));
}

TEST(PimStyledEdit, WordAround) {
  Doc doc("don't stop, **Rondo**");
  const StyledLine line = doc.line(0);
  uint32_t start = 0;
  uint32_t end = 0;
  ASSERT_TRUE(wordAround(line, 2, start, end));
  EXPECT_EQ(start, 0u);
  EXPECT_EQ(end, 5u);  // the apostrophe is inside the word
  EXPECT_FALSE(wordAround(line, 5, start, end));  // at the word's end
  EXPECT_FALSE(wordAround(line, 0, start, end));  // at its start
  ASSERT_TRUE(wordAround(line, 14, start, end));
  EXPECT_EQ(start, 12u);
  EXPECT_EQ(end, 17u);
}

// Deleting inside a run changes only its bytes; across runs or emptying one
// rewrites the markers.
TEST(PimStyledEdit, DeletingAcrossRuns) {
  Doc inside("**abcd**");
  BodyChange change;
  ASSERT_TRUE(deleteText(inside.body, inside.line(0), 1, inside.line(0), 3, change));
  EXPECT_EQ(inside.text(), "**ad**");
  EXPECT_EQ(change.start, 0u);

  Doc across("plain **bold** *it* end");
  ASSERT_TRUE(deleteText(across.body, across.line(0), 3, across.line(0), 12, change));
  EXPECT_EQ(shown(across.line(0)), ":pla|I:t|: end");

  Doc emptied("a **b** c");
  ASSERT_TRUE(deleteText(emptied.body, emptied.line(0), 2, emptied.line(0), 3, change));
  EXPECT_EQ(emptied.text(), "a  c");

  Doc link("a ![receipt.jpg](:/abc) b");
  const StyledLine line = link.line(0);
  EXPECT_EQ(nextCaret(line, 2), line.size() - 2);  // over the link in one step
  ASSERT_TRUE(deleteText(link.body, line, 2, line, nextCaret(line, 2), change));
  EXPECT_EQ(link.text(), "a  b");
}

// Backspace at a line's start joins it to the line above, in that line's kind.
TEST(PimStyledEdit, JoiningLines) {
  Doc list("- one\n- **two**\nthree");
  BodyChange change;
  const StyledLine first = list.line(0);
  ASSERT_TRUE(deleteText(list.body, first, first.size(), list.line(1), 0, change));
  EXPECT_EQ(list.text(), "- one**two**\nthree");
  EXPECT_EQ(shown(list.line(0)), ":one|B:two");

  // A selection over several lines.
  Doc lines("**ab**\nmiddle\n*cd*");
  ASSERT_TRUE(deleteText(lines.body, lines.line(0), 1, lines.line(2), 1, change));
  EXPECT_EQ(shown(lines.line(0)), "B:a|I:d");
  EXPECT_EQ(lines.line(0).next, lines.body.size());
}

// Typed Markdown characters show as typed (owner's choice, 2026-12-10).
TEST(PimStyledEdit, TypedMarkersShowAsTyped) {
  Doc star("a *b");
  ASSERT_TRUE(type(star, 0, 4, "*", 0));
  EXPECT_EQ(star.text(), "a *b\\*");
  EXPECT_EQ(star.line(0).text, "a *b*");

  Doc lone("5 ");
  ASSERT_TRUE(type(lone, 0, 2, "* 3", 0));
  EXPECT_EQ(lone.text(), "5 * 3");  // nothing to format: stored as typed

  Doc heading("x");
  ASSERT_TRUE(type(heading, 0, 0, "# ", 0));
  EXPECT_EQ(heading.line(0).block.kind, BlockKind::Paragraph);
  EXPECT_EQ(heading.line(0).text, "# x");

  Doc numbered("x");
  ASSERT_TRUE(type(numbered, 0, 0, "1. ", 0));
  EXPECT_EQ(numbered.line(0).block.kind, BlockKind::Paragraph);
  EXPECT_EQ(numbered.line(0).text, "1. x");

  Doc box("- item");
  ASSERT_TRUE(type(box, 0, 0, "[ ] ", 0));
  EXPECT_EQ(box.line(0).block.kind, BlockKind::Bullet);
  EXPECT_EQ(box.line(0).text, "[ ] item");

  Doc underline("a");
  ASSERT_TRUE(type(underline, 0, 1, "<u>b</u>", 0));
  EXPECT_EQ(underline.line(0).text, "a<u>b</u>");
}

// Escapes and links elsewhere in a rewritten line are kept byte for byte.
TEST(PimStyledEdit, RewriteKeepsEscapesAndLinks) {
  Doc doc("\\*not\\* **abcd** ![receipt.jpg](:/abc)");
  BodyChange change;
  ASSERT_TRUE(toggleStyle(doc.body, doc.line(0), 7, 9, kStyleBold, change));
  EXPECT_EQ(doc.text(), "\\*not\\* **a**bc**d** ![receipt.jpg](:/abc)");
}

// Spec "Editing around an image".
TEST(PimStyledEdit, EditingAroundAnImage) {
  Doc doc("![receipt.jpg](:/0123456789abcdef0123456789abcdef)");
  ASSERT_TRUE(type(doc, 0, 0, "Paid ", 0));
  EXPECT_EQ(doc.text(), "Paid ![receipt.jpg](:/0123456789abcdef0123456789abcdef)");
  const StyledLine line = doc.line(0);
  ASSERT_EQ(line.pieces.size(), 2u);
  EXPECT_EQ(line.pieces[1].kind, RunKind::Image);
}

TEST(PimStyledEdit, SplittingLines) {
  Doc bold("**abcd**");
  BodyChange change;
  ASSERT_TRUE(splitLine(bold.body, bold.line(0), 2, "", change));
  EXPECT_EQ(bold.text(), "**ab**\n**cd**");

  Doc list("- one two");
  ASSERT_TRUE(splitLine(list.body, list.line(0), 3, "- ", change));
  EXPECT_EQ(list.text(), "- one\n-  two");
  EXPECT_EQ(list.line(1).text, " two");

  Doc start("**ab**");
  ASSERT_TRUE(splitLine(start.body, start.line(0), 0, "", change));
  EXPECT_EQ(start.text(), "\n**ab**");

  Doc crlf("ab\r\nnext");
  ASSERT_TRUE(splitLine(crlf.body, crlf.line(0), 1, "", change));
  EXPECT_EQ(crlf.text(), "a\r\nb\r\nnext");

  // A heading's rest would turn the new paragraph into a heading.
  Doc text("x # y");
  ASSERT_TRUE(splitLine(text.body, text.line(0), 2, "", change));
  EXPECT_EQ(text.line(1).block.kind, BlockKind::Paragraph);
  EXPECT_EQ(text.line(1).text, "# y");
}

// Code shows its source, so typing there is stored as it is.
TEST(PimStyledEdit, CodeLines) {
  Doc doc("```\na*b\n```\nafter");
  ASSERT_TRUE(doc.line(1).isCode());
  ASSERT_TRUE(type(doc, 1, 3, "*", 0));
  EXPECT_EQ(doc.text(), "```\na*b*\n```\nafter");
  BodyChange change;
  EXPECT_FALSE(toggleStyle(doc.body, doc.line(1), 0, 2, kStyleBold, change));
  // A fence typed inside code would change every line below.
  EXPECT_FALSE(type(doc, 1, 0, "```", 0));
}

TEST(PimStyledEdit, EmptyLinesAndMarkers) {
  Doc heading("#");
  ASSERT_TRUE(type(heading, 0, 0, "Plan", 0));
  EXPECT_EQ(heading.text(), "# Plan");

  Doc box("- [ ]");
  ASSERT_TRUE(type(box, 0, 0, "Buy", 0));
  EXPECT_EQ(box.text(), "- [ ] Buy");

  Doc empty("");
  ASSERT_TRUE(type(empty, 0, 0, "b", kStyleBold));
  EXPECT_EQ(empty.text(), "**b**");

  EXPECT_FALSE(type(empty, 0, 0, "a\nb", 0));
}

// Caret steps keep UTF-8 letters whole.
TEST(PimStyledEdit, CaretSteps) {
  Doc doc("é**b**");
  const StyledLine line = doc.line(0);
  EXPECT_EQ(nextCaret(line, 0), 2u);
  EXPECT_EQ(previousCaret(line, 2), 0u);
  EXPECT_EQ(nextCaret(line, 3), 3u);
  EXPECT_EQ(previousCaret(line, 0), 0u);
}

// Supports spec "Long bodies remain editable": an edit costs a few passes over its
// line, so even one 100 KB line is quick, including the worst case, a style
// change that tries every marker form.
TEST(PimStyledEdit, LongLine) {
  PString body;
  while (body.size() < 100 * 1024) body += "word **bold** *it* ";
  Doc doc("");
  doc.body = body;
  const auto begin = std::chrono::steady_clock::now();
  const uint32_t end = doc.line(0).size();
  ASSERT_TRUE(type(doc, 0, end, "x", 0));
  BodyChange change;
  ASSERT_TRUE(toggleStyle(doc.body, doc.line(0), 5, 7, kStyleItalic, change));
  const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
  EXPECT_LT(ms, 1000);
}

// Fence lines are visible text, so deleting one is allowed and the lines
// below change (owner's choice, 2026-12-10).
TEST(PimStyledEdit, DeletingFenceText) {
  Doc doc("```\nx```\n```\n**b**");
  BodyChange change;
  ASSERT_TRUE(deleteText(doc.body, doc.line(1), 0, doc.line(1), 1, change));
  EXPECT_EQ(doc.text(), "```\n```\n```\n**b**");
  EXPECT_TRUE(change.belowChanged);

  Doc join("a\n```\ncode\n```");
  const StyledLine first = join.line(0);
  ASSERT_TRUE(deleteText(join.body, first, first.size(), join.line(1), 0, change));
  EXPECT_EQ(join.text(), "a```\ncode\n```");
  EXPECT_TRUE(change.belowChanged);

  Doc plain("a\nb");
  ASSERT_TRUE(deleteText(plain.body, plain.line(0), 1, plain.line(1), 0, change));
  EXPECT_FALSE(change.belowChanged);
  EXPECT_EQ(change.start, 0u);
  EXPECT_EQ(change.removed, 3u);
  EXPECT_EQ(change.added, 2u);
}

// Enter next to a fence: the halves keep their bytes, in whatever kind they parse to.
TEST(PimStyledEdit, SplittingAtFences) {
  Doc closing("```\na\n```");
  BodyChange change;
  ASSERT_TRUE(splitLine(closing.body, closing.line(2), 3, "", change));
  EXPECT_EQ(closing.text(), "```\na\n```\n");
  EXPECT_FALSE(change.belowChanged);
  EXPECT_EQ(change.start, 6u);
  EXPECT_EQ(change.removed, 3u);
  EXPECT_EQ(change.added, 4u);

  Doc opening("```\na\n```");
  ASSERT_TRUE(splitLine(opening.body, opening.line(0), 0, "", change));
  EXPECT_EQ(opening.text(), "\n```\na\n```");

  // A split that would open or close a fence is refused, as typing one is.
  Doc inside("```\nx```y\n```\n**b**");
  EXPECT_FALSE(splitLine(inside.body, inside.line(1), 1, "", change));
  Doc fence("```js\na\n```");
  EXPECT_FALSE(splitLine(fence.body, fence.line(0), 2, "", change));
}

// A heading can't show spaces before its text; an edit that leaves some is kept.
TEST(PimStyledEdit, HeadingStartSpaces) {
  Doc doc("# a b");
  BodyChange change;
  ASSERT_TRUE(deleteText(doc.body, doc.line(0), 0, doc.line(0), 1, change));
  EXPECT_EQ(doc.line(0).text, "b");
  EXPECT_EQ(doc.line(0).block.kind, BlockKind::Heading);
  // Typed spaces there could not show, so typing them is refused.
  Doc empty("#");
  EXPECT_FALSE(type(empty, 0, 0, " ", 0));
  Doc text("# x");
  EXPECT_FALSE(type(text, 0, 0, "  hi", 0));
  ASSERT_TRUE(type(text, 0, 1, " y", 0));
  EXPECT_EQ(text.line(0).text, "x y");
}

TEST(PimStyledEdit, TypedFenceShowsAsTyped) {
  Doc doc("");
  ASSERT_TRUE(type(doc, 0, 0, "~~~", 0));
  EXPECT_EQ(doc.line(0).block.kind, BlockKind::Paragraph);
  EXPECT_EQ(doc.line(0).text, "~~~");
  ASSERT_TRUE(type(doc, 0, 0, "`", 0));
  EXPECT_EQ(doc.line(0).text, "`~~~");
}

// Underline shows on spaces, so it is removed from spaces too.
TEST(PimStyledEdit, UnderlineOnSpaces) {
  Doc doc("<u>a b</u>");
  BodyChange change;
  ASSERT_TRUE(allHaveStyle(doc.line(0), 1, 2, kStyleUnderline));
  ASSERT_TRUE(toggleStyle(doc.body, doc.line(0), 1, 2, kStyleUnderline, change));
  EXPECT_EQ(shown(doc.line(0)), "U:a|: |U:b");

  // Typing at an underline's end stays inside, spaces included.
  Doc edge("<u>a</u>");
  ASSERT_TRUE(type(edge, 0, 1, " b", kStyleUnderline));
  EXPECT_EQ(edge.text(), "<u>a b</u>");
}

// The owner's rule: one line's markers are written in one form; other lines stay.
TEST(PimStyledEdit, RewriteIsOneLine) {
  Doc doc("__x__ **abcd**\n__y__");
  BodyChange change;
  ASSERT_TRUE(toggleStyle(doc.body, doc.line(0), 3, 5, kStyleBold, change));
  EXPECT_EQ(doc.text(), "**x a**bc**d**\n__y__");
}

TEST(PimStyledEdit, StylesAtTheCaret) {
  Doc doc("**a**b");
  EXPECT_EQ(styleAt(doc.line(0), 0), kStyleBold);  // at the start: the byte after
  EXPECT_EQ(styleAt(doc.line(0), 2), 0);
  EXPECT_EQ(styleAt(Doc("").line(0), 0), 0);

  Doc word("Rondo drill");
  uint8_t typing = 0;
  BodyChange change;
  ASSERT_EQ(pressStyleButton(word.body, word.line(0), 8, 8, kStyleItalic, typing, change), StyleButton::Changed);
  ASSERT_EQ(pressStyleButton(word.body, word.line(0), 2, 2, kStyleUnderline, typing, change), StyleButton::Changed);
  EXPECT_EQ(word.text(), "<u>Rondo</u> *drill*");
  // Nothing to act on: refused, the typing style unchanged.
  Doc spaces("a  b");
  typing = 0;
  EXPECT_EQ(pressStyleButton(spaces.body, spaces.line(0), 1, 3, kStyleBold, typing, change), StyleButton::Refused);
  EXPECT_EQ(typing, 0);
}

// Pasted digits followed by many dots: the escape check stays linear.
TEST(PimStyledEdit, ManyDots) {
  PString body("1");
  body.append(50000, '.');
  body += " **ab**";
  Doc doc("");
  doc.body = body;
  const auto begin = std::chrono::steady_clock::now();
  BodyChange change;
  ASSERT_TRUE(toggleStyle(doc.body, doc.line(0), 50002, 50003, kStyleBold, change));
  const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
  EXPECT_LT(ms, 1000);
}
