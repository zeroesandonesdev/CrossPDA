#pragma once

// The record views' pages (pim-apps-ui design D40, 19.5): a view is a list
// of blocks (labelled lines, note lines, linked items, subtask rows) split
// into pages that fit both the height and the screen's tap areas, and plain
// notes wrapped into lines so a long note runs on to the next page.
#include <PimItem.h>

#include <cstddef>
#include <cstdint>
#include <functional>

namespace pim::ui {

struct ViewBlock {
  int16_t height = 0;
  uint8_t taps = 0;  // tap areas the block registers
};

// Like pageStarts(): the first page has `firstHeight` and `firstTaps` tap
// areas already used (the title), later pages `height` and none; a page
// takes at most `maxTaps`. A block that fits neither goes on a page of its
// own. `starts` (room for `count` + 1) gets each page's first block;
// returns the page count (at least 1).
uint16_t pageBlocks(const ViewBlock* blocks, size_t count, int16_t firstHeight, int16_t height, uint8_t firstTaps,
                    uint8_t maxTaps, uint16_t* starts);

// One wrapped line: `length` bytes of the text from `start`.
struct TextLine {
  uint32_t start = 0;
  uint16_t length = 0;
};
// Wraps `text` to `width`: words go whole to the next line, a word wider
// than the line is broken between characters (UTF-8 kept whole), '\n' ends a
// line (an empty line too). Spaces at a line's start are dropped. At most
// `maxLines` lines; `widthOf(start, length)` measures. Returns false if it
// stopped at `maxLines` with text left.
bool wrapLines(const char* text, size_t length, int width, const std::function<int(const char*, size_t)>& widthOf,
               size_t maxLines, PVector<TextLine>& out);

}  // namespace pim::ui
