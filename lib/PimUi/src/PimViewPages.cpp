#include "PimViewPages.h"

namespace pim::ui {

uint16_t pageBlocks(const ViewBlock* blocks, const size_t count, const int16_t firstHeight, const int16_t height,
                    const uint8_t firstTaps, const uint8_t maxTaps, uint16_t* starts) {
  uint16_t pages = 1;
  starts[0] = 0;
  int room = firstHeight;
  int taps = maxTaps - firstTaps;
  for (size_t i = 0; i < count; ++i) {
    // A new page, unless this block is the page's first.
    if ((blocks[i].height > room || blocks[i].taps > taps) && starts[pages - 1] != i) {
      starts[pages++] = static_cast<uint16_t>(i);
      room = height;
      taps = maxTaps;
    }
    room -= blocks[i].height;
    taps -= blocks[i].taps;
  }
  return pages;
}

namespace {

bool isBreak(const char c) { return c == '\n' || c == '\r'; }

// Past the line break at `p` ("\r\n" is one), if there is one.
size_t skipBreak(const char* text, const size_t length, size_t p) {
  if (p >= length) return p;
  if (text[p] == '\n') return p + 1;
  if (text[p] != '\r') return p;
  ++p;
  return p < length && text[p] == '\n' ? p + 1 : p;
}

}  // namespace

bool wrapLines(const char* text, const size_t length, const int width,
               const std::function<int(const char*, size_t)>& widthOf, const size_t maxLines, PVector<TextLine>& out) {
  out.clear();
  size_t p = 0;
  const auto push = [&](const size_t start, const size_t len) {
    TextLine line;
    line.start = static_cast<uint32_t>(start);
    line.length = static_cast<uint16_t>(len);
    out.push_back(line);
  };
  while (p < length) {
    while (p < length && text[p] == ' ') ++p;
    if (p >= length) break;
    if (out.size() >= maxLines) return false;
    if (isBreak(text[p])) {
      push(p, 0);
      p = skipBreak(text, length, p);
      continue;
    }
    const size_t start = p;
    size_t fit = 0;  // bytes of whole words that fit
    size_t scan = p;
    while (true) {
      size_t wordEnd = scan;
      while (wordEnd < length && text[wordEnd] != ' ' && !isBreak(text[wordEnd])) ++wordEnd;
      if (wordEnd - start > UINT16_MAX || widthOf(text + start, wordEnd - start) > width) break;
      fit = wordEnd - start;
      if (wordEnd >= length || isBreak(text[wordEnd])) break;
      scan = wordEnd;
      while (scan < length && text[scan] == ' ') ++scan;
      if (scan >= length || isBreak(text[scan])) break;
    }
    if (fit == 0) {
      // One word wider than the line: as many whole characters as fit, at least one.
      size_t len = 0;
      while (start + len < length && text[start + len] != ' ' && !isBreak(text[start + len])) {
        size_t next = len + 1;
        while (start + next < length && (static_cast<unsigned char>(text[start + next]) & 0xC0) == 0x80) ++next;
        if (len > 0 && widthOf(text + start, next) > width) break;
        len = next;
      }
      fit = len;
    }
    push(start, fit);
    p = start + fit;
    while (p < length && text[p] == ' ') ++p;
    p = skipBreak(text, length, p);
  }
  return true;
}

}  // namespace pim::ui
