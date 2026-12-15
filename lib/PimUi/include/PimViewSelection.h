#pragma once

// Selecting text in the item views (design D40; spec pim-text-entry
// "Selecting text"): the range rules, apart from drawing and measuring.
// A view lists the text it draws as spans, one per line or piece, whose
// bytes follow one another in one string. Spans of one block (the title, one
// line's value, the notes) can be selected together; a selection never
// leaves its block.
#include <PimItem.h>

#include <cstddef>
#include <cstdint>

namespace pim::ui {

struct SelectSpan {
  uint32_t offset = 0;  // its bytes in the joined text
  uint16_t length = 0;
  uint16_t block = 0;
  int16_t x = 0;  // its box on screen
  int16_t y = 0;
  int16_t width = 0;
  int16_t height = 0;
};

// [start, end) in the joined text, within `block`'s spans.
struct ViewSelection {
  bool active = false;
  uint16_t block = 0;
  uint32_t start = 0;
  uint32_t end = 0;
};

// A long press at byte `pos` of span `span`: the word there (as wordAt()),
// or, when `selection` is active in the same block, the selection grown to
// take that word in. False (and no change) if there is no word there.
bool pressWord(const char* text, const SelectSpan* spans, size_t count, size_t span, uint32_t pos,
               ViewSelection& selection);

// Moves one end (`startEnd`: the start) to `to`; the other end stays. The
// ends swap when one is dragged past the other: returns which end is now
// being moved (true: the start). Onto the other end, nothing changes, so the
// selection is never empty. `to` must be in the selection's block.
bool moveSelectionEnd(ViewSelection& selection, bool startEnd, uint32_t to);

// The span of `block` for a point (x, y): on the line holding y (else the
// nearest line above or below), the span holding x, else the nearest one.
// SIZE_MAX if the block has no span.
size_t blockSpanAt(const SelectSpan* spans, size_t count, uint16_t block, int16_t x, int16_t y);

// The selected bytes of `span`, relative to it: false if none.
bool selectedPart(const ViewSelection& selection, const SelectSpan& span, uint16_t& from, uint16_t& to);

// The selected text: the spans' selected parts in order, with a space where
// a new line starts unless the text there already has one.
void selectionText(const char* text, const SelectSpan* spans, size_t count, const ViewSelection& selection,
                   PString& out);

}  // namespace pim::ui
