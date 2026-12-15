#include <PimViewSelection.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>

using namespace pim;
using namespace pim::ui;

namespace {

// "Call Sam today" as three pieces on one line (block 1), then two note
// lines (block 2), and a title (block 0) first.
const char* kText = "Fix fence" "Call " "Sam" " today" "Buy nails " "and paint";
// {offset, length, block, x, y, width, height}
const SelectSpan kSpans[] = {
    {0, 9, 0, 16, 10, 120, 30},    // "Fix fence"
    {9, 5, 1, 16, 50, 50, 20},     // "Call "
    {14, 3, 1, 66, 50, 40, 20},    // "Sam"
    {17, 6, 1, 106, 50, 60, 20},   // " today"
    {23, 10, 2, 16, 80, 100, 20},  // "Buy nails "
    {33, 9, 2, 16, 100, 90, 20},   // "and paint"
};
constexpr size_t kCount = sizeof(kSpans) / sizeof(kSpans[0]);

std::string textOf(const ViewSelection& selection) {
  PString out;
  selectionText(kText, kSpans, kCount, selection, out);
  return std::string(out.c_str(), out.size());
}

}  // namespace

TEST(PimViewSelection, LongPressSelectsTheWord) {
  ViewSelection selection;
  ASSERT_TRUE(pressWord(kText, kSpans, kCount, 0, 5, selection));  // "fence"
  EXPECT_EQ(textOf(selection), "fence");
  ViewSelection none;
  EXPECT_FALSE(pressWord(kText, kSpans, kCount, 3, 0, none));  // the space before "today"
  EXPECT_FALSE(none.active);
}

// Spec: holding "Call" then "today" takes in the bold "Sam" between them.
TEST(PimViewSelection, AnotherWordOfTheBlockExtendsAcrossStyles) {
  ViewSelection selection;
  ASSERT_TRUE(pressWord(kText, kSpans, kCount, 1, 0, selection));
  ASSERT_TRUE(pressWord(kText, kSpans, kCount, 3, 2, selection));
  EXPECT_EQ(textOf(selection), "Call Sam today");
}

TEST(PimViewSelection, ExtendingCrossesLinesButNotBlocks) {
  ViewSelection selection;
  ASSERT_TRUE(pressWord(kText, kSpans, kCount, 4, 4, selection));  // "nails"
  ASSERT_TRUE(pressWord(kText, kSpans, kCount, 5, 6, selection));  // "paint"
  EXPECT_EQ(textOf(selection), "nails and paint");
  ASSERT_TRUE(pressWord(kText, kSpans, kCount, 0, 0, selection));  // another block: starts again
  EXPECT_EQ(textOf(selection), "Fix");
}

TEST(PimViewSelection, DraggedEndsSwapWhenTheyCross) {
  ViewSelection selection;
  ASSERT_TRUE(pressWord(kText, kSpans, kCount, 4, 4, selection));  // "nails" [27, 32)
  EXPECT_FALSE(moveSelectionEnd(selection, false, 42));             // the end to "paint"'s end
  EXPECT_EQ(textOf(selection), "nails and paint");
  EXPECT_TRUE(moveSelectionEnd(selection, false, 23));  // past the start: now the start moves
  EXPECT_EQ(textOf(selection), "Buy ");
  EXPECT_TRUE(moveSelectionEnd(selection, true, 27));  // onto the fixed end: no change
  EXPECT_EQ(textOf(selection), "Buy ");
}

TEST(PimViewSelection, HandlesFindTheNearestLineOfTheBlock) {
  EXPECT_EQ(blockSpanAt(kSpans, kCount, 2, 30, 85), 4u);
  EXPECT_EQ(blockSpanAt(kSpans, kCount, 2, 30, 300), 5u);  // below: the last line
  EXPECT_EQ(blockSpanAt(kSpans, kCount, 2, 30, 0), 4u);    // above: the first
  EXPECT_EQ(blockSpanAt(kSpans, kCount, 7, 0, 0), SIZE_MAX);
}

// On a line of several pieces, the piece under x, or the nearest one.
TEST(PimViewSelection, HandlesFindThePieceAlongTheLine) {
  EXPECT_EQ(blockSpanAt(kSpans, kCount, 1, 20, 55), 1u);   // "Call "
  EXPECT_EQ(blockSpanAt(kSpans, kCount, 1, 80, 55), 2u);   // "Sam"
  EXPECT_EQ(blockSpanAt(kSpans, kCount, 1, 150, 55), 3u);  // " today"
  EXPECT_EQ(blockSpanAt(kSpans, kCount, 1, 400, 55), 3u);  // past the end: the last
  EXPECT_EQ(blockSpanAt(kSpans, kCount, 1, 0, 55), 1u);    // before the start: the first
  EXPECT_EQ(blockSpanAt(kSpans, kCount, 1, 80, 200), 2u);  // below the line, under "Sam"
}

TEST(PimViewSelection, PartsAreRelativeToTheirSpan) {
  ViewSelection selection;
  selection.active = true;
  selection.block = 2;
  selection.start = 27;
  selection.end = 36;
  uint16_t from = 0;
  uint16_t to = 0;
  ASSERT_TRUE(selectedPart(selection, kSpans[4], from, to));
  EXPECT_EQ(from, 4u);
  EXPECT_EQ(to, 10u);
  ASSERT_TRUE(selectedPart(selection, kSpans[5], from, to));
  EXPECT_EQ(from, 0u);
  EXPECT_EQ(to, 3u);
  EXPECT_FALSE(selectedPart(selection, kSpans[0], from, to));
}
