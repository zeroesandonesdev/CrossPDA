#pragma once

// Rows of one line in the styled editor (design D10, D11). Unlike the note
// view's layout, every byte keeps its place, spaces included, so each one
// is a caret position. Words are measured as the editor draws them: one at a
// time in their style, with spaces at the font's space width.
#include <PimItem.h>

#include <cstdint>

#include "PimNoteLayout.h"
#include "PimStyledEdit.h"

namespace pim::ui {

// One screen row: visible columns [start, end) of its line.
struct StyledRow {
  uint32_t start = 0;
  uint32_t end = 0;
};

// How a line is shown, as in the note view: its font, the style a heading
// adds, and the indent before its text (list items leave room for a marker).
struct LineLook {
  TextFont font = TextFont::Body;
  uint8_t style = 0;
  int16_t indent = 0;
};
LineLook lineLook(const StyledLine& line, int width);

// The width of columns [from, to) on one row.
int styledWidth(const char* body, const StyledLine& line, const LineLook& look, uint32_t from, uint32_t to,
                const TextMeasure& measure);

// Wraps the line to `width` (after its indent), breaking after spaces, and
// inside a word only when the word alone is too wide. A link is never
// broken. An empty line has one empty row.
void wrapStyledLine(const char* body, const StyledLine& line, const LineLook& look, int width,
                    const TextMeasure& measure, PVector<StyledRow>& rows);

// The row showing a caret at `col`: at a wrap, the start of the next row.
uint32_t rowOfCol(const PVector<StyledRow>& rows, uint32_t col);

// The caret column on `row` nearest `x` (pixels from the text's left).
uint32_t colAtX(const char* body, const StyledLine& line, const LineLook& look, const PVector<StyledRow>& rows,
                uint32_t row, int x, const TextMeasure& measure);

}  // namespace pim::ui
