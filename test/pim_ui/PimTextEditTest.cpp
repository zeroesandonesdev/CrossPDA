#include <PimTextEdit.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <utility>
#include <vector>

using namespace pim;
using namespace pim::ui;

namespace {

// 10 px per byte.
class FixedMeasure final : public TextMeasure {
 public:
  int textWidth(TextFont, uint8_t, const char*, const size_t length) const override {
    return static_cast<int>(length) * 10;
  }
  int lineHeight(TextFont) const override { return 20; }
  int spaceWidth(TextFont) const override { return 10; }
  int placeholderWidth(TextFont, uint8_t, RunKind, const char*, size_t) const override { return 0; }
};

std::vector<std::string> wrap(const char* text, const int width) {
  const FixedMeasure measure;
  PVector<WrappedLine> lines;
  wrapPlainText(text, strlen(text), width, measure, TextFont::Body, lines);
  std::vector<std::string> out;
  for (const WrappedLine& line : lines) out.emplace_back(text + line.start, line.end - line.start);
  return out;
}

using Lines = std::vector<std::string>;

}  // namespace

TEST(PimTextEdit, EmptyTextHasOneLine) { EXPECT_EQ(wrap("", 100), Lines{""}); }

TEST(PimTextEdit, LineBreaksStartNewLines) {
  EXPECT_EQ(wrap("milk\neggs", 100), (Lines{"milk", "eggs"}));
  EXPECT_EQ(wrap("milk\n\neggs", 100), (Lines{"milk", "", "eggs"}));
}

TEST(PimTextEdit, ATrailingLineBreakEndsWithAnEmptyLine) { EXPECT_EQ(wrap("milk\n", 100), (Lines{"milk", ""})); }

TEST(PimTextEdit, WrapsAfterTheSpacesBetweenWords) {
  // 100 px fits 10 bytes: "buy the " then "fence posts" is too wide, so "fence " and "posts".
  EXPECT_EQ(wrap("buy the fence posts", 100), (Lines{"buy the ", "fence ", "posts"}));
}

TEST(PimTextEdit, ALongWordIsBrokenWhereItMeetsTheEdge) {
  EXPECT_EQ(wrap("abcdefghijklmnop", 50), (Lines{"abcde", "fghij", "klmno", "p"}));
  EXPECT_EQ(wrap("hi abcdefghij", 50), (Lines{"hi ", "abcde", "fghij"}));
}

TEST(PimTextEdit, AWideCharacterIsNeverSplit) {
  // "é" is two bytes (20 px here); a 10 px line still takes it whole.
  EXPECT_EQ(wrap("\xC3\xA9\xC3\xA9", 10), (Lines{"\xC3\xA9", "\xC3\xA9"}));
}

TEST(PimTextEdit, TheCursorAtAWrapGoesToTheNextLine) {
  const char* text = "buy the fence\neggs";
  const FixedMeasure measure;
  PVector<WrappedLine> lines;
  wrapPlainText(text, strlen(text), 100, measure, TextFont::Body, lines);  // "buy the ", "fence", "eggs"
  ASSERT_EQ(lines.size(), 3u);
  EXPECT_EQ(lineOfCursor(lines, 0), 0u);
  EXPECT_EQ(lineOfCursor(lines, 8), 1u);   // the wrap point: start of "fence"
  EXPECT_EQ(lineOfCursor(lines, 13), 1u);  // before the line break
  EXPECT_EQ(lineOfCursor(lines, 14), 2u);  // after it
  EXPECT_EQ(lineOfCursor(lines, 18), 2u);  // the end
}

TEST(PimTextEdit, ATapPicksTheNearestCharacterEdge) {
  const char* text = "milk";
  const FixedMeasure measure;
  const WrappedLine line{0, 4};
  EXPECT_EQ(cursorAtX(text, 4, line, -5, measure, TextFont::Body), 0u);
  EXPECT_EQ(cursorAtX(text, 4, line, 4, measure, TextFont::Body), 0u);
  EXPECT_EQ(cursorAtX(text, 4, line, 6, measure, TextFont::Body), 1u);
  EXPECT_EQ(cursorAtX(text, 4, line, 26, measure, TextFont::Body), 3u);
  EXPECT_EQ(cursorAtX(text, 4, line, 500, measure, TextFont::Body), 4u);
  EXPECT_EQ(cursorX(text, line, 2, measure, TextFont::Body), 20);
}

TEST(PimTextEdit, CharacterStepsKeepUtf8Whole) {
  const char* text = "a\xC3\xA9z";
  EXPECT_EQ(nextChar(text, 4, 1), 3u);
  EXPECT_EQ(previousChar(text, 3), 1u);
  EXPECT_EQ(previousChar(text, 0), 0u);
  EXPECT_EQ(nextChar(text, 4, 4), 4u);
}

TEST(PimTextEdit, ALongRunWithoutSpacesWrapsInBoundedWork) {
  // Counts measured bytes: wrapping must not re-measure the rest of a long run on every line.
  class CountingMeasure final : public TextMeasure {
   public:
    mutable size_t bytes = 0;
    int textWidth(TextFont, uint8_t, const char*, const size_t length) const override {
      bytes += length;
      return static_cast<int>(length) * 10;
    }
    int lineHeight(TextFont) const override { return 20; }
    int spaceWidth(TextFont) const override { return 10; }
    int placeholderWidth(TextFont, uint8_t, RunKind, const char*, size_t) const override { return 0; }
  };
  const std::string text(8000, 'x');
  const CountingMeasure measure;
  PVector<WrappedLine> lines;
  wrapPlainText(text.data(), text.size(), 450, measure, TextFont::Body, lines);
  EXPECT_EQ(lines.size(), 178u);  // 45 bytes a line
  EXPECT_LT(measure.bytes, 8000u * 20);
}

TEST(PimTextEdit, ATapPastAWrappedLineStaysOnIt) {
  const char* text = "ab abcdefghij";
  const FixedMeasure measure;
  PVector<WrappedLine> lines;
  wrapPlainText(text, strlen(text), 50, measure, TextFont::Body, lines);  // "ab ", "abcde", "fghij"
  ASSERT_EQ(lines.size(), 3u);
  const size_t pos = cursorAtX(text, strlen(text), lines[0], 500, measure, TextFont::Body);
  EXPECT_EQ(lineOfCursor(lines, pos), 0u);
  EXPECT_EQ(cursorAtX(text, strlen(text), lines[2], 500, measure, TextFont::Body), strlen(text));
}

TEST(PimTextEdit, ALongMultibyteWordFillsTheLine) {
  // Six two-byte letters at 10 px a byte: 120 px of line takes exactly six bytes' worth, three letters.
  const std::string word = "\xD0\xB0\xD0\xB1\xD0\xB2\xD0\xB3\xD0\xB4\xD0\xB5";
  EXPECT_EQ(wrap(word.c_str(), 60), (Lines{"\xD0\xB0\xD0\xB1\xD0\xB2", "\xD0\xB3\xD0\xB4\xD0\xB5"}));
}
