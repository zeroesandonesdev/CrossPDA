#pragma once

// Plain-text editing for the organiser's note editor (design D11, task 3.5):
// word wrap with line breaks, and mapping between the cursor and the screen.
// Positions are byte offsets into UTF-8 text, always on a character boundary.
#include <PimItem.h>
#include <PimNoteLayout.h>

#include <cstddef>
#include <cstdint>

namespace pim::ui {

// One screen line: text bytes [start, end). `end` stops before a line break,
// which belongs to no line.
struct WrappedLine {
  uint32_t start = 0;
  uint32_t end = 0;
};

// Laid out for the plain-text editor; 7.2's styled editor lays out its own runs.
// Wraps `text` into lines no wider than `width`, breaking after spaces and
// inside a word only when the word alone is too wide. Every paragraph gives at
// least one line, so empty text has one empty line and text ending in a line
// break ends with an empty line for the cursor.
void wrapPlainText(const char* text, size_t length, int width, const TextMeasure& measure, TextFont font,
                   PVector<WrappedLine>& lines);

// The line showing a cursor at `pos`. A cursor where a long line wraps is
// shown at the start of the next line.
size_t lineOfCursor(const PVector<WrappedLine>& lines, size_t pos);

// The cursor position on `line` nearest to `x` (pixels from the line's left),
// always one that shows on that line.
size_t cursorAtX(const char* text, size_t length, const WrappedLine& line, int x, const TextMeasure& measure,
                 TextFont font);

// Pixels from the line's left to a cursor at `pos` on `line`.
int cursorX(const char* text, const WrappedLine& line, size_t pos, const TextMeasure& measure, TextFont font);

// The character boundary before or after `pos`.
size_t previousChar(const char* text, size_t pos);
size_t nextChar(const char* text, size_t length, size_t pos);

}  // namespace pim::ui
