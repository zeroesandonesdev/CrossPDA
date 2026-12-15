#pragma once

// Lays out a parsed note body for the note view (spec pim-text-entry
// "Markdown is shown lightly formatted"): words wrapped to the width, list
// items indented behind their marker, and lines grouped into pages. Pages
// are laid out as they are needed, so opening a long note measures only its
// first page. Measuring goes through TextMeasure, so the screen measures
// with the renderer and PC tests with fixed widths.
#include <cstddef>
#include <cstdint>

#include "PimMarkdown.h"

namespace pim::ui {

// The font a block is shown in; the screen picks the real fonts.
enum class TextFont : uint8_t { Body, Heading1, Heading2, Heading3 };  // Heading3: levels 3-6
TextFont blockFont(const MarkdownBlock& block);

class TextMeasure {
 public:
  virtual ~TextMeasure() = default;
  // `style`: kStyleBold and kStyleItalic bits.
  virtual int textWidth(TextFont font, uint8_t style, const char* text, size_t length) const = 0;
  virtual int lineHeight(TextFont font) const = 0;
  // The gap between words; separate, as some renderers measure a lone space as 0.
  virtual int spaceWidth(TextFont font) const = 0;
  // An Image or Attachment run, shown as a placeholder naming the file.
  virtual int placeholderWidth(TextFont font, uint8_t style, RunKind kind, const char* name, size_t length) const = 0;
};

constexpr int16_t kListIndent = 24;   // per list level
constexpr int16_t kMarkerWidth = 40;  // bullet, number or tick box, before the text

// A piece of one line: visible source bytes in one style. For Image and
// Attachment runs it is the link name, shown as a placeholder.
struct LaidPiece {
  uint32_t start = 0;
  uint32_t end = 0;
  int16_t x = 0;
  int16_t width = 0;
  uint8_t style = 0;
  RunKind kind = RunKind::Text;
};

struct LaidLine {
  uint32_t block = 0;  // index into ParsedMarkdown::blocks
  uint32_t source = 0;  // the first source byte shown on the line
  uint32_t firstPiece = 0;
  uint16_t pieceCount = 0;
  int16_t y = 0;  // top, from the top of its page
  int16_t height = 0;
  int16_t textX = 0;         // where the block's text starts (after any marker)
  bool firstOfBlock = false;  // draws the block's marker
};

struct NoteLayoutParams {
  int16_t width = 0;
  int16_t pageHeight = 0;
  int16_t firstPageTop = 0;  // space the first page keeps above the body (title, source)
  uint8_t maxBoxesPerPage = 0;  // checklist items per page; 0 = no limit
};

struct NoteLayout {
  PVector<LaidLine> lines;
  PVector<LaidPiece> pieces;
  PVector<uint32_t> pageStarts;  // first line of each page begun so far
  bool complete = false;         // every block is laid out and paged

  // Where the next call carries on.
  uint32_t nextBlock = 0;
  uint32_t nextLine = 0;  // first line not yet given a page
  int pageY = 0;
  uint8_t pageBoxes = 0;
};

// Starts again, as after a change to the body or the sizes.
void resetNoteLayout(NoteLayout& layout);
// Lays out until page `page` is finished (the page after it has begun) or
// the body ends. Blank lines take half a line; a heading is kept on the
// page of the line after it; a word wider than the line is broken between
// characters. Leading spaces are not kept.
void layoutNoteUntil(const char* text, const ParsedMarkdown& parsed, const NoteLayoutParams& params,
                     const TextMeasure& measure, uint32_t page, NoteLayout& layout);
// The whole body.
void layoutNote(const char* text, const ParsedMarkdown& parsed, const NoteLayoutParams& params,
                const TextMeasure& measure, NoteLayout& layout);
// The page that shows source byte `offset`, among the pages begun so far.
uint32_t notePageOf(const NoteLayout& layout, uint32_t offset);

// The source byte nearest `x` (from the text's left edge, as LaidPiece::x)
// on laid line `index`: a tap on the note view, so the editor opens there.
uint32_t noteSourceAtX(const char* text, const ParsedMarkdown& parsed, const NoteLayout& layout, uint32_t index,
                       int x, const TextMeasure& measure);

// Ticks or unticks the box at `checkOffset` (MarkdownBlock::checkOffset).
// False if that byte is not a box's ' ', 'x' or 'X'.
bool toggleCheckbox(PString& body, uint32_t checkOffset);

}  // namespace pim::ui
