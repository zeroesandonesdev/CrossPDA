#include <PimNoteLayout.h>
#include <gtest/gtest.h>

#include <string>

using namespace pim;
using namespace pim::ui;

namespace {

// 10 px per byte; lines 20 px, headings 30 px.
class FixedMeasure final : public TextMeasure {
 public:
  int textWidth(TextFont, uint8_t, const char*, const size_t length) const override {
    return static_cast<int>(length) * 10;
  }
  int lineHeight(const TextFont font) const override { return font == TextFont::Body ? 20 : 30; }
  int spaceWidth(TextFont) const override { return 10; }
  // "[image: name]" or "[file: name]".
  int placeholderWidth(TextFont, uint8_t, const RunKind kind, const char*, const size_t length) const override {
    return static_cast<int>(length + (kind == RunKind::Image ? 9 : 8)) * 10;
  }
};

NoteLayoutParams params(const int16_t width, const int16_t pageHeight = 1000, const int16_t firstPageTop = 0,
                        const uint8_t maxBoxes = 0) {
  NoteLayoutParams p;
  p.width = width;
  p.pageHeight = pageHeight;
  p.firstPageTop = firstPageTop;
  p.maxBoxesPerPage = maxBoxes;
  return p;
}

struct Laid {
  std::string text;
  ParsedMarkdown parsed;
  NoteLayout layout;
};

void lay(Laid& out, const std::string& text, const int16_t width, const int16_t pageHeight = 1000,
         const int16_t firstPageTop = 0, const uint8_t maxBoxes = 0) {
  out.text = text;
  parseMarkdown(out.text.c_str(), out.text.size(), out.parsed);
  layoutNote(out.text.c_str(), out.parsed, params(width, pageHeight, firstPageTop, maxBoxes), FixedMeasure(),
             out.layout);
}

// A line's pieces joined by "|", each as "x:text".
std::string line(const Laid& laid, const size_t index) {
  const LaidLine& l = laid.layout.lines[index];
  std::string out;
  for (uint32_t i = l.firstPiece; i < l.firstPiece + l.pieceCount; ++i) {
    const LaidPiece& p = laid.layout.pieces[i];
    if (!out.empty()) out += "|";
    out += std::to_string(p.x) + ":" + laid.text.substr(p.start, p.end - p.start);
  }
  return out;
}

}  // namespace

TEST(PimNoteLayout, WrapsAtSpaces) {
  Laid laid;
  lay(laid, "aa bb cc", 50);
  ASSERT_EQ(laid.layout.lines.size(), 2u);
  EXPECT_EQ(line(laid, 0), "0:aa|30:bb");
  EXPECT_EQ(line(laid, 1), "0:cc");
  EXPECT_TRUE(laid.layout.lines[0].firstOfBlock);
  EXPECT_FALSE(laid.layout.lines[1].firstOfBlock);
}

TEST(PimNoteLayout, StyledPartsOfAWordStayTogether) {
  Laid laid;
  lay(laid, "xx **bo**ld", 50);
  ASSERT_EQ(laid.layout.lines.size(), 2u);
  EXPECT_EQ(line(laid, 0), "0:xx");
  EXPECT_EQ(line(laid, 1), "0:bo|20:ld");
  EXPECT_EQ(laid.layout.pieces[laid.layout.lines[1].firstPiece].style, kStyleBold);
}

TEST(PimNoteLayout, LongWordsBreakBetweenCharacters) {
  Laid laid;
  lay(laid, "abcdefghij", 40);
  ASSERT_EQ(laid.layout.lines.size(), 3u);
  EXPECT_EQ(line(laid, 0), "0:abcd");
  EXPECT_EQ(line(laid, 1), "0:efgh");
  EXPECT_EQ(line(laid, 2), "0:ij");

  lay(laid, "\xC3\xA9\xC3\xA9\xC3\xA9", 50);  // "ééé": 20 px each here, never split inside one
  ASSERT_EQ(laid.layout.lines.size(), 2u);
  EXPECT_EQ(line(laid, 0), "0:\xC3\xA9\xC3\xA9");
  EXPECT_EQ(line(laid, 1), "0:\xC3\xA9");
}

TEST(PimNoteLayout, ListItemsAreIndentedBehindTheirMarker) {
  Laid laid;
  lay(laid, "- one\n  - two\n- [ ] Buy posts\n# Head", 400);
  ASSERT_EQ(laid.layout.lines.size(), 4u);
  EXPECT_EQ(line(laid, 0), "40:one");
  EXPECT_EQ(laid.layout.lines[1].textX, kListIndent + kMarkerWidth);
  EXPECT_EQ(line(laid, 2), "40:Buy|80:posts");  // spec pim-text-entry "Checklist": box, then the text
  EXPECT_EQ(line(laid, 3), "0:Head");
  EXPECT_EQ(laid.layout.lines[3].height, 30);
  EXPECT_EQ(laid.layout.pieces[laid.layout.lines[3].firstPiece].style, kStyleBold);
}

// Spec pim-text-entry "Editing around an image": "[image: receipt.jpg]".
TEST(PimNoteLayout, AttachmentsShowAPlaceholder) {
  Laid laid;
  lay(laid, "see ![receipt.jpg](:/abc)", 400);
  ASSERT_EQ(laid.layout.lines.size(), 1u);
  const LaidPiece& link = laid.layout.pieces[1];
  EXPECT_EQ(link.kind, RunKind::Image);
  EXPECT_EQ(laid.text.substr(link.start, link.end - link.start), "receipt.jpg");
  EXPECT_EQ(link.width, 200);  // "[image: " + 11 + "]"
}

TEST(PimNoteLayout, PagesAndBlankLines) {
  Laid laid;
  lay(laid, "a\n\nb\nc\nd", 100, 50, 20);
  ASSERT_EQ(laid.layout.lines.size(), 5u);
  EXPECT_EQ(laid.layout.lines[1].height, 10);  // a blank line is half a line
  // Page 1 starts below the 20 px header: a (20-40), blank (40-50); b starts page 2.
  ASSERT_EQ(laid.layout.pageStarts.size(), 3u);
  EXPECT_EQ(laid.layout.pageStarts[1], 2u);
  EXPECT_EQ(laid.layout.lines[0].y, 20);
  EXPECT_EQ(laid.layout.lines[2].y, 0);
  EXPECT_EQ(laid.layout.pageStarts[2], 4u);

  lay(laid, "", 100, 50);
  EXPECT_EQ(laid.layout.pageStarts.size(), 1u);
}

// Spec pim-text-entry, "Ticking a line".
TEST(PimNoteLayout, TickingALine) {
  PString body("- [ ] Buy posts\n- [x] Dig holes");
  ParsedMarkdown parsed;
  parseMarkdown(body.c_str(), body.size(), parsed);
  ASSERT_TRUE(toggleCheckbox(body, parsed.blocks[0].checkOffset));
  EXPECT_EQ(body, "- [x] Buy posts\n- [x] Dig holes");
  ASSERT_TRUE(toggleCheckbox(body, parsed.blocks[1].checkOffset));
  EXPECT_EQ(body, "- [x] Buy posts\n- [ ] Dig holes");
  EXPECT_FALSE(toggleCheckbox(body, 0));
  EXPECT_FALSE(toggleCheckbox(body, 6));  // not a box
  EXPECT_FALSE(toggleCheckbox(body, static_cast<uint32_t>(body.size())));
}

TEST(PimNoteLayout, SpaceAfterALink) {
  Laid laid;
  lay(laid, "Plan: ![sketch.jpg](:/0123) and more", 1000);
  ASSERT_EQ(laid.layout.lines.size(), 1u);
  EXPECT_EQ(line(laid, 0), "0:Plan:|60:sketch.jpg|260:and|300:more");  // the placeholder is 190 px
}

// A whole string measures 5 px more than its characters added up, as kerning
// and rounding can make it on the device.
TEST(PimNoteLayout, BrokenPartsAreMeasuredWhole) {
  class Wider final : public TextMeasure {
   public:
    int textWidth(TextFont, uint8_t, const char*, const size_t length) const override {
      return static_cast<int>(length) * 10 + (length > 1 ? 5 : 0);
    }
    int lineHeight(TextFont) const override { return 20; }
    int spaceWidth(TextFont) const override { return 10; }
    int placeholderWidth(TextFont, uint8_t, RunKind, const char*, size_t) const override { return 10; }
  };
  Laid laid;
  laid.text = "abcdefghij";
  parseMarkdown(laid.text.c_str(), laid.text.size(), laid.parsed);
  layoutNote(laid.text.c_str(), laid.parsed, params(40), Wider(), laid.layout);
  ASSERT_EQ(laid.layout.lines.size(), 4u);
  EXPECT_EQ(line(laid, 0), "0:abc");
  EXPECT_EQ(line(laid, 3), "0:j");
  for (const LaidPiece& piece : laid.layout.pieces) EXPECT_LE(piece.width, 40);
}

TEST(PimNoteLayout, HeadingsStayWithTheNextLine) {
  Laid laid;
  lay(laid, "a\nb\n# H\nc", 100, 70);  // a, b (40 px), then H (30) fits but c would not
  ASSERT_EQ(laid.layout.pageStarts.size(), 2u);
  EXPECT_EQ(laid.layout.pageStarts[1], 2u);
}

// Every box shown can be tapped: UiAppHost has a limited number of tap areas.
TEST(PimNoteLayout, BoxesPerPageAreCapped) {
  Laid laid;
  lay(laid, "- [ ] a\n- [ ] b\n- [ ] c\n- [ ] d\n- [ ] e", 400, 1000, 0, 2);
  ASSERT_EQ(laid.layout.pageStarts.size(), 3u);
  EXPECT_EQ(laid.layout.pageStarts[1], 2u);
  EXPECT_EQ(laid.layout.pageStarts[2], 4u);
}

TEST(PimNoteLayout, PagesAreLaidOutWhenNeeded) {
  std::string text;
  for (int i = 0; i < 100; ++i) text += "line\n";
  ParsedMarkdown parsed;
  parseMarkdown(text.c_str(), text.size(), parsed);
  NoteLayout layout;
  layoutNoteUntil(text.c_str(), parsed, params(400, 100), FixedMeasure(), 0, layout);  // 5 lines a page
  EXPECT_FALSE(layout.complete);
  EXPECT_LT(layout.lines.size(), 10u);
  EXPECT_EQ(layout.pageStarts.size(), 2u);
  layoutNoteUntil(text.c_str(), parsed, params(400, 100), FixedMeasure(), 3, layout);
  EXPECT_EQ(layout.pageStarts.size(), 5u);
  layoutNoteUntil(text.c_str(), parsed, params(400, 100), FixedMeasure(), UINT32_MAX - 1, layout);
  EXPECT_TRUE(layout.complete);
  EXPECT_EQ(layout.pageStarts.size(), 21u);  // 100 lines and the blank one after the last break

  // Back returns to the page showing the same text.
  EXPECT_EQ(notePageOf(layout, 0), 0u);
  EXPECT_EQ(notePageOf(layout, 5 * 12 + 2), 2u);  // inside line 12, on page 2
  EXPECT_EQ(notePageOf(layout, 10000), 20u);
}

TEST(PimNoteLayout, BadTextStillEnds) {
  Laid laid;
  lay(laid, "a\x80\x80\x80\x80\x80\x80\x80\x80\x80", 30);  // stray continuation bytes
  size_t bytes = 0;
  for (const LaidPiece& piece : laid.layout.pieces) bytes += piece.end - piece.start;
  EXPECT_EQ(bytes, 10u);

  lay(laid, std::string(5000, 'w'), 400);  // 50,000 px wide: more than int16_t holds
  EXPECT_EQ(laid.layout.lines.size(), 125u);
  for (const LaidPiece& piece : laid.layout.pieces) EXPECT_LE(piece.width, 400);
}

// Spec "Tapping text places the caret": a tap on the view finds its source byte.
TEST(PimNoteLayout, TapFindsTheSourceByte) {
  Laid laid;
  lay(laid, "red fence\n\n- **big** gate", 400);
  ASSERT_EQ(laid.layout.lines.size(), 3u);  // the blank line takes a half line
  // "red" at 0-30, "fence" at 40-90: x 14 is nearer the "e" boundary at 10.
  EXPECT_EQ(noteSourceAtX(laid.text.c_str(), laid.parsed, laid.layout, 0, 14, FixedMeasure()), 1u);
  EXPECT_EQ(noteSourceAtX(laid.text.c_str(), laid.parsed, laid.layout, 0, 16, FixedMeasure()), 2u);
  // In the gap between the words: the nearer side.
  EXPECT_EQ(noteSourceAtX(laid.text.c_str(), laid.parsed, laid.layout, 0, 32, FixedMeasure()), 3u);
  EXPECT_EQ(noteSourceAtX(laid.text.c_str(), laid.parsed, laid.layout, 0, 38, FixedMeasure()), 4u);
  // Past the end, and before the start.
  EXPECT_EQ(noteSourceAtX(laid.text.c_str(), laid.parsed, laid.layout, 0, 300, FixedMeasure()), 9u);
  EXPECT_EQ(noteSourceAtX(laid.text.c_str(), laid.parsed, laid.layout, 0, -5, FixedMeasure()), 0u);
  // A list item: the hidden "**" are skipped; "big" starts after the marker.
  const LaidPiece& big = laid.layout.pieces[laid.layout.lines[2].firstPiece];
  EXPECT_EQ(laid.text.substr(big.start, big.end - big.start), "big");
  EXPECT_EQ(noteSourceAtX(laid.text.c_str(), laid.parsed, laid.layout, 2, big.x + 11, FixedMeasure()), big.start + 1);
}

// A tap inside a two-byte character goes to one of its edges.
TEST(PimNoteLayout, TapInsideAUtf8Character) {
  Laid laid;
  lay(laid, "caf\xC3\xA9 au", 400);  // "café": é is two bytes, 20 px here
  EXPECT_EQ(noteSourceAtX(laid.text.c_str(), laid.parsed, laid.layout, 0, 34, FixedMeasure()), 3u);
  EXPECT_EQ(noteSourceAtX(laid.text.c_str(), laid.parsed, laid.layout, 0, 46, FixedMeasure()), 5u);
}
