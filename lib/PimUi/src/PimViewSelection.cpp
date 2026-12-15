#include "PimViewSelection.h"

#include <algorithm>
#include <cstdlib>

#include "PimClipboard.h"

namespace pim::ui {

bool pressWord(const char* text, const SelectSpan* spans, const size_t count, const size_t span, const uint32_t pos,
               ViewSelection& selection) {
  if (span >= count) return false;
  const SelectSpan& at = spans[span];
  size_t start = 0;
  size_t end = 0;
  if (!wordAt(text + at.offset, at.length, pos, start, end)) return false;
  const uint32_t from = at.offset + static_cast<uint32_t>(start);
  const uint32_t to = at.offset + static_cast<uint32_t>(end);
  if (selection.active && selection.block == at.block) {
    selection.start = std::min(selection.start, from);
    selection.end = std::max(selection.end, to);
    return true;
  }
  selection.active = true;
  selection.block = at.block;
  selection.start = from;
  selection.end = to;
  return true;
}

bool moveSelectionEnd(ViewSelection& selection, const bool startEnd, const uint32_t to) {
  const uint32_t fixed = startEnd ? selection.end : selection.start;
  if (to == fixed) return startEnd;
  selection.start = std::min(fixed, to);
  selection.end = std::max(fixed, to);
  return to < fixed;
}

size_t blockSpanAt(const SelectSpan* spans, const size_t count, const uint16_t block, const int16_t x,
                   const int16_t y) {
  // Nearest line first, then nearest along it.
  const auto gap = [](const int at, const int from, const int size) {
    if (at < from) return from - at;
    return at >= from + size ? at - (from + size) + 1 : 0;
  };
  size_t best = SIZE_MAX;
  int bestDown = 0;
  int bestAcross = 0;
  for (size_t i = 0; i < count; ++i) {
    const SelectSpan& span = spans[i];
    if (span.block != block) continue;
    const int down = gap(y, span.y, span.height);
    const int across = gap(x, span.x, span.width);
    if (best == SIZE_MAX || down < bestDown || (down == bestDown && across < bestAcross)) {
      best = i;
      bestDown = down;
      bestAcross = across;
    }
  }
  return best;
}

bool selectedPart(const ViewSelection& selection, const SelectSpan& span, uint16_t& from, uint16_t& to) {
  if (!selection.active || span.block != selection.block) return false;
  const uint32_t begin = std::max(selection.start, span.offset);
  const uint32_t finish = std::min(selection.end, span.offset + span.length);
  if (begin >= finish) return false;
  from = static_cast<uint16_t>(begin - span.offset);
  to = static_cast<uint16_t>(finish - span.offset);
  return true;
}

void selectionText(const char* text, const SelectSpan* spans, const size_t count, const ViewSelection& selection,
                   PString& out) {
  out.clear();
  bool any = false;
  int16_t lastY = 0;
  for (size_t i = 0; i < count; ++i) {
    uint16_t from = 0;
    uint16_t to = 0;
    if (!selectedPart(selection, spans[i], from, to)) continue;
    const char* part = text + spans[i].offset + from;
    if (any && spans[i].y != lastY && !out.empty() && out.back() != ' ' && part[0] != ' ') out.push_back(' ');
    out.append(part, to - from);
    any = true;
    lastY = spans[i].y;
  }
}

}  // namespace pim::ui
