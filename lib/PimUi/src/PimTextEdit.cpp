#include "PimTextEdit.h"

#include <algorithm>
#include <cstring>

namespace pim::ui {

namespace {

bool isContinuation(const char c) { return (static_cast<uint8_t>(c) & 0xC0) == 0x80; }

int widthOf(const char* text, const size_t from, const size_t to, const TextMeasure& measure, const TextFont font) {
  return to > from ? measure.textWidth(font, 0, text + from, to - from) : 0;
}

// Lines of the paragraph [from, to), which holds no line break.
void wrapParagraph(const char* text, const size_t from, const size_t to, const int width, const TextMeasure& measure,
                   const TextFont font, PVector<WrappedLine>& lines) {
  const int space = measure.spaceWidth(font);
  size_t lineStart = from;
  int lineWidth = 0;
  size_t i = from;
  while (i < to) {
    // A word and the spaces after it; the spaces may hang past the edge.
    size_t wordEnd = i;
    while (wordEnd < to && text[wordEnd] != ' ') ++wordEnd;
    size_t next = wordEnd;
    while (next < to && text[next] == ' ') ++next;
    // A run longer than `width` bytes is wider than the line (no glyph is under
    // a pixel per byte), so only that much is ever measured.
    const size_t measured = std::min(wordEnd, i + static_cast<size_t>(width));
    const int wordWidth = measured < wordEnd ? width + 1 : widthOf(text, i, wordEnd, measure, font);
    if (i > lineStart && lineWidth + wordWidth > width) {
      lines.push_back({static_cast<uint32_t>(lineStart), static_cast<uint32_t>(i)});
      lineStart = i;
      lineWidth = 0;
      continue;
    }
    if (wordWidth > width) {
      // Too wide alone: the longest prefix that fits, at least one character.
      size_t lo = nextChar(text, to, i);
      size_t hi = measured;
      while (hi > lo && hi < to && isContinuation(text[hi])) --hi;
      while (lo < hi) {
        size_t mid = lo + (hi - lo + 1) / 2;
        while (mid < hi && isContinuation(text[mid])) ++mid;
        if (widthOf(text, i, mid, measure, font) <= width) {
          lo = mid;
        } else {
          hi = previousChar(text, mid);
        }
      }
      if (lo < wordEnd) {
        lines.push_back({static_cast<uint32_t>(i), static_cast<uint32_t>(lo)});
        lineStart = i = lo;
        lineWidth = 0;
        continue;
      }
      // A single character wider than the line: it takes the line alone.
    }
    lineWidth += wordWidth + static_cast<int>(next - wordEnd) * space;
    i = next;
  }
  lines.push_back({static_cast<uint32_t>(lineStart), static_cast<uint32_t>(to)});
}

}  // namespace

void wrapPlainText(const char* text, const size_t length, const int width, const TextMeasure& measure,
                   const TextFont font, PVector<WrappedLine>& lines) {
  lines.clear();
  size_t from = 0;
  while (true) {
    const char* found = static_cast<const char*>(memchr(text + from, '\n', length - from));
    const size_t to = found ? static_cast<size_t>(found - text) : length;
    wrapParagraph(text, from, to, std::max(width, 1), measure, font, lines);
    if (!found) return;
    from = to + 1;
  }
}

size_t lineOfCursor(const PVector<WrappedLine>& lines, const size_t pos) {
  const auto after = std::upper_bound(lines.begin(), lines.end(), pos,
                                      [](const size_t p, const WrappedLine& line) { return p < line.start; });
  return after == lines.begin() ? 0 : static_cast<size_t>(after - lines.begin()) - 1;
}

size_t cursorAtX(const char* text, const size_t length, const WrappedLine& line, const int x,
                 const TextMeasure& measure, const TextFont font) {
  // A line that wraps on to the next ends where that one starts, which shows
  // on the next line; stop before its last character instead.
  const bool wraps = line.end < length && text[line.end] != '\n';
  const size_t last = wraps && line.end > line.start ? previousChar(text, line.end) : line.end;
  size_t best = line.start;
  int previous = 0;
  for (size_t p = line.start; p < line.end;) {
    const size_t next = nextChar(text, line.end, p);
    const int width = widthOf(text, line.start, next, measure, font);
    if (x < (previous + width) / 2) return best;  // nearer the left edge of this character
    best = next;
    previous = width;
    p = next;
  }
  return std::min(best, last);
}

int cursorX(const char* text, const WrappedLine& line, const size_t pos, const TextMeasure& measure,
            const TextFont font) {
  return widthOf(text, line.start, std::min<size_t>(std::max<size_t>(pos, line.start), line.end), measure, font);
}

size_t previousChar(const char* text, size_t pos) {
  if (pos == 0) return 0;
  --pos;
  while (pos > 0 && isContinuation(text[pos])) --pos;
  return pos;
}

size_t nextChar(const char* text, const size_t length, size_t pos) {
  if (pos >= length) return length;
  ++pos;
  while (pos < length && isContinuation(text[pos])) ++pos;
  return pos;
}

}  // namespace pim::ui
