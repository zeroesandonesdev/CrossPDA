#if CROSSPDA_PIM

#include "StyledTextArea.h"

#include <algorithm>
#include <cstdlib>

#include "PimTextRender.h"

using pim::ui::DocPos;
using pim::ui::StyledRow;

namespace {

bool isSpace(const char c) { return c == ' ' || c == '\t'; }

}  // namespace

void StyledTextArea::setBox(const int boxLeft, const int boxTop, const int boxWidth, const int boxHeight) {
  if (boxLeft == left && boxTop == top && boxWidth == width && boxHeight == height) return;
  left = boxLeft;
  top = boxTop;
  width = boxWidth;
  height = boxHeight;
  shown.clear();  // a new width wraps every line again
  lastCaretY = -1;
}

void StyledTextArea::layOut(const uint32_t line, Shown& out) const {
  const pim_text::RendererMeasure measure(renderer);
  out.line = line;
  text.readLine(line, out.styled);
  out.look = pim::ui::lineLook(out.styled, width);
  pim::ui::wrapStyledLine(text.text().data(), out.styled, out.look, width, measure, out.rows);
  out.rowHeight = std::max(1, measure.lineHeight(out.look.font));
}

// A line's layout: from the screen if it is still valid, else laid out into
// `spare`, which keeps it for the next fill.
const StyledTextArea::Shown& StyledTextArea::laidOut(const uint32_t line) {
  for (const Shown& s : shown) {
    if (s.line == line) return s;
  }
  for (const Shown& s : spare) {
    if (s.line == line) return s;
  }
  spare.emplace_back();
  layOut(line, spare.back());
  return spare.back();
}

void StyledTextArea::scrollToCaret() {
  // An edit may have left the top line with fewer rows.
  topRow = std::min(topRow, static_cast<uint32_t>(laidOut(topLine).rows.size()) - 1);
  const DocPos caret = text.caret();
  uint32_t caretRow = 0;
  int caretHeight = 0;
  {
    const Shown& s = laidOut(caret.line);
    caretRow = pim::ui::rowOfCol(s.rows, caret.col);
    caretHeight = s.rowHeight;
  }
  if (caret.line < topLine || (caret.line == topLine && caretRow < topRow)) {
    topLine = caret.line;
    topRow = caretRow;
    return;
  }
  // Is the caret's row inside the box, counting down from the top row?
  int y = 0;
  for (uint32_t line = topLine; line <= caret.line; ++line) {
    const Shown& s = laidOut(line);
    const uint32_t first = line == topLine ? topRow : 0;
    const uint32_t last = line == caret.line ? caretRow : static_cast<uint32_t>(s.rows.size()) - 1;
    y += static_cast<int>(last + 1 - first) * s.rowHeight;
    if (y > height) break;
  }
  if (y <= height) return;
  // Below: the caret's row becomes the last whole row.
  topLine = caret.line;
  topRow = caretRow;
  int used = caretHeight;
  while (true) {
    if (topRow > 0) {
      const int h = laidOut(topLine).rowHeight;
      if (used + h > height) break;
      --topRow;
      used += h;
      continue;
    }
    if (topLine == 0) break;
    const Shown& above = laidOut(topLine - 1);
    if (used + above.rowHeight > height) break;
    --topLine;
    topRow = static_cast<uint32_t>(above.rows.size()) - 1;
    used += above.rowHeight;
  }
}

void StyledTextArea::fillScreen() {
  pim::PVector<Shown> old = std::move(shown);
  shown.clear();
  int y = top;
  for (uint32_t line = topLine; line < text.lineCount() && y < top + height; ++line) {
    Shown entry;
    auto reuse = [&entry, line](pim::PVector<Shown>& from) {
      for (Shown& s : from) {
        if (s.line == line && s.rowHeight > 0) {
          entry = std::move(s);
          s.rowHeight = 0;  // taken
          return true;
        }
      }
      return false;
    };
    if (!reuse(old) && !reuse(spare)) layOut(line, entry);
    const uint32_t first = line == topLine ? topRow : 0;
    entry.top = y - static_cast<int>(first) * entry.rowHeight;
    y = entry.top + static_cast<int>(entry.rows.size()) * entry.rowHeight;
    shown.push_back(std::move(entry));
  }
  spare.clear();
}

void StyledTextArea::showFrom(const uint32_t line) {
  anchorLine = std::min(line, text.lineCount() - 1);
  anchorCaret = text.caret();
}

int StyledTextArea::refresh() {
  const uint32_t changedFrom = text.takeChangedFrom();
  // Lines from the edit down are stale.
  shown.erase(std::remove_if(shown.begin(), shown.end(), [changedFrom](const Shown& s) { return s.line >= changedFrom; }),
              shown.end());
  topLine = std::min(topLine, text.lineCount() - 1);
  const uint32_t oldTopLine = topLine;
  const uint32_t oldTopRow = topRow;
  const bool wasLaidOut = lastCaretY >= 0;
  if (anchorLine != kNoAnchor && changedFrom >= text.lineCount() && text.caret() == anchorCaret &&
      !text.hasSelection()) {
    topLine = anchorLine;
    topRow = 0;
  } else {
    anchorLine = kNoAnchor;
    scrollToCaret();
  }
  fillScreen();

  int changed = kNothing;
  const bool selection = text.hasSelection();
  if (!wasLaidOut || topLine != oldTopLine || topRow != oldTopRow || selection || hadSelection) {
    changed = top;
  } else {
    for (const Shown& s : shown) {
      if (s.line >= changedFrom) {
        changed = std::max(top, s.top);
        break;
      }
    }
    if (changedFrom < text.lineCount() && changed == kNothing) changed = top;  // edited lines all above?
  }
  int x = 0;
  int y = 0;
  int h = 0;
  const int caretY = placeOf(text.caret(), x, y, h) ? y : top;
  if (lastCaretY >= 0 && (lastCaretY != caretY || lastCaretX != x)) {
    changed = std::min({changed, lastCaretY, caretY});
  }
  lastCaretY = caretY;
  lastCaretX = x;
  hadSelection = selection;
  return changed;
}

bool StyledTextArea::placeOf(const DocPos& pos, int& x, int& y, int& rowHeight) const {
  const pim_text::RendererMeasure measure(renderer);
  for (const Shown& s : shown) {
    if (s.line != pos.line) continue;
    const uint32_t row = pim::ui::rowOfCol(s.rows, pos.col);
    y = s.top + static_cast<int>(row) * s.rowHeight;
    rowHeight = s.rowHeight;
    if (y < top || y + rowHeight > top + height) return false;
    x = left + s.look.indent +
        pim::ui::styledWidth(text.text().data(), s.styled, s.look, s.rows[row].start, pos.col, measure);
    x = std::min(x, left + width - 2);  // spaces may hang past the edge; the caret stays at it
    return true;
  }
  return false;
}

DocPos StyledTextArea::posAt(const int x, const int y) const {
  const pim_text::RendererMeasure measure(renderer);
  const Shown* best = nullptr;
  uint32_t bestRow = 0;
  for (const Shown& s : shown) {
    for (uint32_t row = 0; row < s.rows.size(); ++row) {
      const int rowTop = s.top + static_cast<int>(row) * s.rowHeight;
      if (rowTop < top || rowTop + s.rowHeight > top + height) continue;  // not on screen
      if (!best || y >= rowTop) {
        best = &s;
        bestRow = row;
      }
      if (y < rowTop + s.rowHeight) break;
    }
    if (best && y < s.top + static_cast<int>(s.rows.size()) * s.rowHeight) break;
  }
  if (!best) return text.caret();
  const uint32_t col = pim::ui::colAtX(text.text().data(), best->styled, best->look, best->rows, bestRow,
                                       x - left - best->look.indent, measure);
  return DocPos{best->line, col};
}

int StyledTextArea::emptyRowsBelow(const int y) const {
  if (y >= top + height || text.lineCount() == 0) return 0;
  const pim_text::RendererMeasure measure(renderer);
  const int gap = std::max(1, measure.lineHeight(pim::ui::TextFont::Body));
  int textBottom = top + gap;  // an empty body still has its first line
  if (!shown.empty()) {
    const Shown& s = shown.back();
    if (s.line + 1 != text.lineCount()) return 0;
    textBottom = s.top + static_cast<int>(std::max<size_t>(1, s.rows.size())) * s.rowHeight;
  } else if (text.lineCount() > 1 || !text.text().empty()) {
    return 0;
  }
  // A little slack under the last line, so a tap just below it stays on it.
  if (y < textBottom + gap / 3) return 0;
  return (y - textBottom) / gap + 1;
}

bool StyledTextArea::moveRow(const int delta) {
  const pim_text::RendererMeasure measure(renderer);
  const DocPos caret = text.caret();
  Shown here;
  layOut(caret.line, here);
  const uint32_t row = pim::ui::rowOfCol(here.rows, caret.col);
  const int x = here.look.indent + pim::ui::styledWidth(text.text().data(), here.styled, here.look,
                                                        here.rows[row].start, caret.col, measure);
  const long target = static_cast<long>(row) + delta;
  Shown there;
  uint32_t targetRow = 0;
  if (target >= 0 && target < static_cast<long>(here.rows.size())) {
    there = std::move(here);
    targetRow = static_cast<uint32_t>(target);
  } else if (delta < 0 && caret.line > 0) {
    layOut(caret.line - 1, there);
    targetRow = static_cast<uint32_t>(there.rows.size()) - 1;
  } else if (delta > 0 && caret.line + 1 < text.lineCount()) {
    layOut(caret.line + 1, there);
  } else {
    return false;
  }
  const uint32_t col = pim::ui::colAtX(text.text().data(), there.styled, there.look, there.rows, targetRow,
                                       x - there.look.indent, measure);
  text.setCaret(DocPos{there.line, col});
  return true;
}

bool StyledTextArea::handleAt(const int px, const int py, bool& startEnd) const {
  // Not below the handles' own height, so a tap on the format row stays a tap.
  if (!text.hasSelection()) return false;
  const Rect box{left, top, width, height};
  for (const bool start : {true, false}) {
    int x = 0;
    int y = 0;
    int h = 0;
    if (!placeOf(start ? text.selectionStart() : text.selectionEnd(), x, y, h)) continue;
    if (pim_text::onSelectionHandle(x, y, h, start, box, px, py)) {
      startEnd = start;
      return true;
    }
  }
  return false;
}

void StyledTextArea::drawRow(const Shown& s, const uint32_t row, const int y) const {
  const pim_text::RendererMeasure measure(renderer);
  const pim::ui::StyledLine& line = s.styled;
  const StyledRow& r = s.rows[row];
  const int fontId = pim_text::fontFor(s.look.font);
  const int space = measure.spaceWidth(s.look.font);
  const int underlineY = y + renderer.getFontAscenderSize(fontId) + 2;
  // The selected columns of this line.
  uint32_t selFrom = 0;
  uint32_t selTo = 0;
  if (text.hasSelection()) {
    const DocPos a = text.selectionStart();
    const DocPos b = text.selectionEnd();
    if (s.line >= a.line && s.line <= b.line) {
      selFrom = s.line == a.line ? a.col : 0;
      selTo = s.line == b.line ? b.col : line.size() + 1;  // a selected line break shows as its row's end
    }
  }
  char buffer[160];
  int x = left + s.look.indent;
  for (const pim::ui::StyledPiece& p : line.pieces) {
    const uint32_t a = std::max(r.start, p.visStart);
    const uint32_t b = std::min(r.end, p.visEnd);
    if (a >= b) continue;
    const auto style = static_cast<uint8_t>(p.style | s.look.style);
    if (p.kind != pim::ui::RunKind::Text) {
      const char* name = text.text().data() + p.nameStart;
      pim_text::formatPlaceholder(buffer, sizeof(buffer), p.kind, name, p.nameEnd - p.nameStart);
      const int w = measure.placeholderWidth(s.look.font, style, p.kind, name, p.nameEnd - p.nameStart);
      const bool selected = a >= selFrom && a < selTo;
      if (selected) pim_text::markSelection(renderer, x, y, w, s.rowHeight);
      renderer.drawText(fontId, x, y, buffer, true, pim_text::fontStyle(style));
      x += w;
      continue;
    }
    // Words and spaces, cut where the selection starts or ends.
    uint32_t i = a;
    while (i < b) {
      uint32_t j = i;
      const bool spaces = isSpace(line.text[i]);
      while (j < b && isSpace(line.text[j]) == spaces && (j == i || (j != selFrom && j != selTo))) ++j;
      const bool selected = i >= selFrom && i < selTo;
      int w = 0;
      if (spaces) {
        w = static_cast<int>(j - i) * space;
      } else {
        w = measure.textWidth(s.look.font, style, line.text.data() + i, j - i);
      }
      if (selected) pim_text::markSelection(renderer, x, y, w, s.rowHeight);
      if (!spaces) {
        const size_t n = pim_text::wholeChars(line.text.data() + i, j - i, sizeof(buffer) - 1);
        std::copy(line.text.data() + i, line.text.data() + i + n, buffer);
        buffer[n] = '\0';
        renderer.drawText(fontId, x, y, buffer, true, pim_text::fontStyle(style));
      }
      if (style & pim::ui::kStyleUnderline) renderer.drawLine(x, underlineY, x + w, underlineY, true);
      x += w;
      i = j;
    }
  }
  // A selection running on past the row's end.
  if (selTo > r.end && selFrom <= r.end && row + 1 == s.rows.size()) {
    pim_text::markSelection(renderer, x, y, std::max(4, space), s.rowHeight);
  }
}

void StyledTextArea::draw() const {
  const pim_text::RendererMeasure measure(renderer);
  const int bottom = top + height;
  int ruleY = top - 2;
  for (const Shown& s : shown) {
    for (uint32_t row = 0; row < s.rows.size(); ++row) {
      const int y = s.top + static_cast<int>(row) * s.rowHeight;
      if (y < top || y + s.rowHeight > bottom) continue;
      ruleY = y + s.rowHeight - 2;
      pim_text::drawRule(renderer, left, width, ruleY);
      drawRow(s, row, y);
      if (row == 0) pim_text::drawMarker(renderer, s.styled.block, left + s.look.indent, y, s.rowHeight);
    }
  }
  // Ruled on down the box at the body's spacing, as on lined paper.
  const int gap = std::max(1, measure.lineHeight(pim::ui::TextFont::Body));
  for (ruleY += gap; ruleY < bottom; ruleY += gap) pim_text::drawRule(renderer, left, width, ruleY);

  int x = 0;
  int y = 0;
  int h = 0;
  if (!text.hasSelection()) {
    if (caretShown && placeOf(text.caret(), x, y, h)) renderer.fillRect(x, y + 2, 2, h - 4, true);
    return;
  }
  // Handles under the selection's ends, for dragging.
  const Rect box{left, top, width, height};
  if (placeOf(text.selectionStart(), x, y, h)) pim_text::drawSelectionHandle(renderer, x, y, h, true, box);
  if (placeOf(text.selectionEnd(), x, y, h)) pim_text::drawSelectionHandle(renderer, x, y, h, false, box);
}

#endif  // CROSSPDA_PIM
