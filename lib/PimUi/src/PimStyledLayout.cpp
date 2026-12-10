#include "PimStyledLayout.h"

#include <algorithm>

#include "PimTextEdit.h"

namespace pim::ui {

namespace {

bool isSpace(const char c) { return c == ' ' || c == '\t'; }

const StyledPiece* pieceAt(const StyledLine& line, const uint32_t col) {
  for (const StyledPiece& p : line.pieces) {
    if (col >= p.visStart && col < p.visEnd) return &p;
  }
  return nullptr;
}

bool isLink(const StyledLine& line, const uint32_t col) { return (line.flags[col] & kCharLink) != 0; }

// The end of the token at `i`: a whole link, or a word up to a space or link.
uint32_t tokenEnd(const StyledLine& line, const uint32_t i) {
  if (isLink(line, i)) {
    const StyledPiece* p = pieceAt(line, i);
    return p ? p->visEnd : i + 1;
  }
  uint32_t end = i;
  while (end < line.size() && !isSpace(line.text[end]) && !isLink(line, end)) ++end;
  return end;
}

}  // namespace

LineLook lineLook(const StyledLine& line, const int width) {
  LineLook look;
  const MarkdownBlock& block = line.block;
  if (line.isCode()) return look;
  look.font = blockFont(block);
  look.style = block.kind == BlockKind::Heading ? kStyleBold : 0;
  const bool listItem =
      block.kind == BlockKind::Bullet || block.kind == BlockKind::Numbered || block.kind == BlockKind::Checkbox;
  if (listItem) look.indent = static_cast<int16_t>(std::min(block.level * kListIndent + kMarkerWidth, width / 2));
  return look;
}

int styledWidth(const char* body, const StyledLine& line, const LineLook& look, const uint32_t from,
                const uint32_t to, const TextMeasure& measure) {
  int width = 0;
  const int space = measure.spaceWidth(look.font);
  for (const StyledPiece& p : line.pieces) {
    const uint32_t a = std::max(from, p.visStart);
    const uint32_t b = std::min(to, p.visEnd);
    if (a >= b) continue;
    const auto style = static_cast<uint8_t>(p.style | look.style);
    if (p.kind != RunKind::Text) {
      width += measure.placeholderWidth(look.font, style, p.kind, body + p.nameStart, p.nameEnd - p.nameStart);
      continue;
    }
    uint32_t i = a;
    while (i < b) {
      if (isSpace(line.text[i])) {
        width += space;
        ++i;
        continue;
      }
      uint32_t end = i;
      while (end < b && !isSpace(line.text[end])) ++end;
      width += measure.textWidth(look.font, style, line.text.data() + i, end - i);
      i = end;
    }
  }
  return width;
}

void wrapStyledLine(const char* body, const StyledLine& line, const LineLook& look, const int width,
                    const TextMeasure& measure, PVector<StyledRow>& rows) {
  rows.clear();
  const int avail = std::max(1, width - look.indent);
  const uint32_t n = line.size();
  uint32_t rowStart = 0;
  int rowWidth = 0;
  uint32_t i = 0;
  while (i < n) {
    // A token and the spaces after it; the spaces may hang past the edge.
    const uint32_t wordEnd = isSpace(line.text[i]) ? i : tokenEnd(line, i);
    uint32_t next = wordEnd;
    while (next < n && isSpace(line.text[next])) ++next;
    // A word of more bytes than pixels is wider than the row (no glyph is
    // under a pixel per byte), so it is not measured whole.
    const bool huge = wordEnd - i > static_cast<uint32_t>(avail) && !isLink(line, i);
    const int wordWidth = huge ? avail + 1 : styledWidth(body, line, look, i, wordEnd, measure);
    if (i > rowStart && rowWidth + wordWidth > avail) {
      rows.push_back({rowStart, i});
      rowStart = i;
      rowWidth = 0;
      continue;
    }
    if (wordWidth > avail && !isLink(line, i)) {
      // Too wide alone: the longest prefix that fits, at least one character.
      const char* text = line.text.data();
      uint32_t lo = static_cast<uint32_t>(nextChar(text, wordEnd, i));
      uint32_t hi = std::min<uint32_t>(wordEnd, i + static_cast<uint32_t>(avail));
      while (hi > lo && (static_cast<uint8_t>(text[hi]) & 0xC0) == 0x80) --hi;
      while (lo < hi) {
        uint32_t mid = lo + (hi - lo + 1) / 2;
        while (mid < hi && (static_cast<uint8_t>(text[mid]) & 0xC0) == 0x80) ++mid;
        if (styledWidth(body, line, look, i, mid, measure) <= avail) {
          lo = mid;
        } else {
          hi = static_cast<uint32_t>(previousChar(text, mid));
        }
      }
      if (lo < wordEnd) {
        rows.push_back({i, lo});
        rowStart = i = lo;
        rowWidth = 0;
        continue;
      }
      // A single character wider than the row: it takes the row alone.
    }
    rowWidth += wordWidth + static_cast<int>(next - wordEnd) * measure.spaceWidth(look.font);
    i = next;
  }
  rows.push_back({rowStart, n});
}

uint32_t rowOfCol(const PVector<StyledRow>& rows, const uint32_t col) {
  const auto after = std::upper_bound(rows.begin(), rows.end(), col,
                                      [](const uint32_t c, const StyledRow& row) { return c < row.start; });
  return after == rows.begin() ? 0 : static_cast<uint32_t>(after - rows.begin()) - 1;
}

uint32_t colAtX(const char* body, const StyledLine& line, const LineLook& look, const PVector<StyledRow>& rows,
                const uint32_t row, const int x, const TextMeasure& measure) {
  const StyledRow& r = rows[row];
  // A row that wraps ends where the next starts, which shows on the next
  // row; stop before its last character instead.
  const bool wraps = row + 1 < rows.size();
  const uint32_t last = wraps && r.end > r.start ? previousCaret(line, r.end) : r.end;
  uint32_t best = r.start;
  int previous = 0;
  for (uint32_t c = r.start; c < last;) {
    const uint32_t next = nextCaret(line, c);
    const int width = styledWidth(body, line, look, r.start, next, measure);
    if (x < (previous + width) / 2) return best;  // nearer the left edge of this character
    best = next;
    previous = width;
    c = next;
  }
  return std::min(best, last);
}

}  // namespace pim::ui
