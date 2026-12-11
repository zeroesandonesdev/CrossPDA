#include "PimStyledDoc.h"

#include <PimMemory.h>

#include <algorithm>
#include <cstring>

#include "PimWords.h"

namespace pim::ui {

namespace {

bool isListKind(const BlockKind kind) {
  return kind == BlockKind::Bullet || kind == BlockKind::Numbered || kind == BlockKind::Checkbox;
}

// The part of line `index` inside the selection [start, end).
void segmentOf(const StyledLine& line, const uint32_t index, const DocPos& start, const DocPos& end, uint32_t& from,
               uint32_t& to) {
  from = index == start.line ? start.col : 0;
  to = index == end.line ? end.col : line.size();
}

}  // namespace

bool StyledDoc::open(const char* text, const size_t length) {
  if (length > kStyledBodyMax) return false;
  size_t count = 1;
  for (const char* p = text; length > 0 && (p = static_cast<const char*>(std::memchr(p, '\n', text + length - p))); ++p)
    ++count;
  {
    // The body, and the line table twice over, as it doubles when it grows.
    const PsramBuffer probe(length + 2 * (count + 1) * sizeof(LineInfo) + 256);
    if (!probe.ok()) return false;
  }
  body.assign(text, length);
  lines.clear();
  lines.reserve(count + 1);
  lines.push_back(LineInfo{});
  reindexFrom(0);
  caretPos = anchorPos = DocPos{};
  typing = 0;
  changedFrom = 0;
  return true;
}

// Lines below an edit move, and a fence edit changes their state, so the
// table is rebuilt from the edited line: a scan for line breaks and fences,
// without parsing the text.
void StyledDoc::reindexFrom(const uint32_t line) {
  const uint32_t from = std::min<uint32_t>(line, static_cast<uint32_t>(lines.size()) - 1);
  lines.resize(from + 1);
  const char* text = body.data();
  const auto size = static_cast<uint32_t>(body.size());
  uint32_t start = lines[from].start;
  MarkdownLineState state = lines[from].before;
  while (true) {
    const void* found = start < size ? std::memchr(text + start, '\n', size - start) : nullptr;
    const uint32_t lineBreak = found ? static_cast<uint32_t>(static_cast<const char*>(found) - text) : size;
    const uint32_t lineEnd = lineBreak > start && text[lineBreak - 1] == '\r' ? lineBreak - 1 : lineBreak;
    advanceLineState(text, start, lineEnd, state);
    if (!found) break;
    start = lineBreak + 1;
    lines.push_back(LineInfo{start, state});
  }
}

void StyledDoc::changed(const uint32_t line) { changedFrom = std::min(changedFrom, line); }

uint32_t StyledDoc::takeChangedFrom() {
  const uint32_t from = std::min(changedFrom, lineCount());
  changedFrom = UINT32_MAX;
  return from;
}

void StyledDoc::readLine(const uint32_t index, StyledLine& out) const {
  const LineInfo& info = lines[std::min<uint32_t>(index, lineCount() - 1)];
  readStyledLine(body.data(), body.size(), info.start, info.before, out);
}

DocPos StyledDoc::clamped(DocPos at) const {
  at.line = std::min(at.line, lineCount() - 1);
  StyledLine line;
  readLine(at.line, line);
  at.col = std::min(at.col, line.size());
  // Never inside a link or a UTF-8 letter.
  if (at.col < line.size() && at.col > 0) {
    const uint32_t before = previousCaret(line, at.col);
    if (nextCaret(line, before) != at.col) at.col = before;
  }
  return at;
}

void StyledDoc::setCaret(const DocPos at, const bool select) {
  caretPos = clamped(at);
  if (!select) anchorPos = caretPos;
  StyledLine line;
  readLine(caretPos.line, line);
  typing = styleAt(line, caretPos.col);
}

void StyledDoc::setSelection(const DocPos anchor, const DocPos caret) {
  setCaret(anchor);
  setCaret(caret, true);
}

void StyledDoc::selectWord(const DocPos at) {
  const DocPos pos = clamped(at);
  StyledLine line;
  readLine(pos.line, line);
  uint32_t start = pos.col;
  uint32_t end = pos.col;
  wordAround(line, pos.col, start, end, /*touching=*/true);  // no word there: an empty selection
  anchorPos = DocPos{pos.line, start};
  caretPos = DocPos{pos.line, end};
  typing = styleAt(line, end);
}

bool StyledDoc::moveLeft() {
  if (hasSelection()) {
    setCaret(selectionStart());
    return true;
  }
  if (caretPos.col > 0) {
    StyledLine line;
    readLine(caretPos.line, line);
    setCaret(DocPos{caretPos.line, previousCaret(line, caretPos.col)});
    return true;
  }
  if (caretPos.line == 0) return false;
  setCaret(DocPos{caretPos.line - 1, UINT32_MAX});
  return true;
}

bool StyledDoc::moveRight() {
  if (hasSelection()) {
    setCaret(selectionEnd());
    return true;
  }
  StyledLine line;
  readLine(caretPos.line, line);
  if (caretPos.col < line.size()) {
    setCaret(DocPos{caretPos.line, nextCaret(line, caretPos.col)});
    return true;
  }
  if (caretPos.line + 1 >= lineCount()) return false;
  setCaret(DocPos{caretPos.line + 1, 0});
  return true;
}

bool StyledDoc::deleteSelection() {
  const DocPos start = selectionStart();
  const DocPos end = selectionEnd();
  StyledLine from;
  StyledLine to;
  readLine(start.line, from);
  readLine(end.line, to);
  BodyChange change;
  if (!deleteText(body, from, start.col, to, end.col, change)) return false;
  reindexFrom(start.line);
  changed(start.line);
  caretPos = anchorPos = start;
  return true;
}

void StyledDoc::visibleBeforeCaret(PString& out) const {
  StyledLine line;
  readLine(caretPos.line, line);
  out.assign(line.text.data(), std::min<size_t>(caretPos.col, line.size()));
}

bool StyledDoc::caretInWord() const {
  StyledLine line;
  readLine(caretPos.line, line);
  return caretPos.col < line.size() && (isWordChar(line.text[caretPos.col]) || line.text[caretPos.col] == '\'');
}

bool StyledDoc::acceptSuggestion(const char* word, const size_t length) {
  if (length == 0 || hasSelection()) return false;
  PString before;
  visibleBeforeCaret(before);
  const auto start = static_cast<uint32_t>(wordStartBefore(before.data(), before.size()));
  if (body.size() + length + 1 > kStyledBodyMax) return false;  // checked before the word is selected
  PString replacement(word, length);
  replacement.push_back(' ');
  const DocPos caret = caretPos;
  if (start < caretPos.col) setSelection(DocPos{caretPos.line, start}, caretPos);
  if (type(replacement.data(), replacement.size())) return true;
  if (hasSelection()) setSelection(caret, caret);  // refused: the partial word stays as typed
  return false;
}

bool StyledDoc::type(const char* text, const size_t length) {
  if (length == 0 || body.size() + length > kStyledBodyMax) return false;
  if (hasSelection() && !deleteSelection()) return false;
  StyledLine line;
  readLine(caretPos.line, line);
  BodyChange change;
  if (!insertText(body, line, caretPos.col, text, length, typing, change)) return false;
  reindexFrom(caretPos.line);
  changed(caretPos.line);
  caretPos.col += static_cast<uint32_t>(length);
  anchorPos = caretPos;
  return true;
}

bool StyledDoc::backspace() {
  if (hasSelection()) return deleteSelection();
  StyledLine line;
  readLine(caretPos.line, line);
  BodyChange change;
  if (caretPos.col > 0) {
    const uint32_t from = previousCaret(line, caretPos.col);
    if (!deleteText(body, line, from, line, caretPos.col, change)) return false;
    reindexFrom(caretPos.line);
    changed(caretPos.line);
    setCaret(DocPos{caretPos.line, from});
    return true;
  }
  // At a list item's or heading's start, the marker goes first.
  if (isListKind(line.block.kind) || line.block.kind == BlockKind::Heading) {
    if (!setLineMarker(body, line, "", change)) return false;
    reindexFrom(caretPos.line);
    changed(caretPos.line);
    setCaret(caretPos);
    return true;
  }
  if (caretPos.line == 0) return false;
  StyledLine above;
  readLine(caretPos.line - 1, above);
  if (!deleteText(body, above, above.size(), line, 0, change)) return false;
  reindexFrom(caretPos.line - 1);
  changed(caretPos.line - 1);
  setCaret(DocPos{caretPos.line - 1, above.size()});
  return true;
}

bool StyledDoc::enter() {
  if (body.size() + 16 > kStyledBodyMax) return false;  // room for the new line's list marker
  if (hasSelection() && !deleteSelection()) return false;
  StyledLine line;
  readLine(caretPos.line, line);
  BodyChange change;
  // Enter on an empty list item ends the list.
  if (isListKind(line.block.kind) && line.size() == 0) {
    if (!setLineMarker(body, line, "", change)) return false;
    reindexFrom(caretPos.line);
    changed(caretPos.line);
    return true;
  }
  PString marker;
  continuationMarker(body.data(), line, marker);
  if (!splitLine(body, line, caretPos.col, marker.c_str(), change)) return false;
  reindexFrom(caretPos.line);
  changed(caretPos.line);
  caretPos = anchorPos = DocPos{caretPos.line + 1, 0};  // the typing style carries on
  return true;
}

StyleButton StyledDoc::styleButton(const uint8_t bit) {
  StyledLine line;
  BodyChange change;
  if (!hasSelection() || selectionStart().line == selectionEnd().line) {
    readLine(caretPos.line, line);
    const DocPos start = selectionStart();
    const DocPos end = selectionEnd();
    const StyleButton result = pressStyleButton(body, line, start.col, end.col, bit, typing, change);
    if (result == StyleButton::Changed) {
      reindexFrom(caretPos.line);
      changed(caretPos.line);
    }
    return result;
  }
  // Over several lines: all of it loses the style if all of it has it;
  // otherwise the parts without it gain it.
  const DocPos start = selectionStart();
  const DocPos end = selectionEnd();
  const bool remove = styleShown(bit);
  bool any = false;
  for (uint32_t i = end.line + 1; i-- > start.line;) {  // last line first: earlier offsets stay valid
    readLine(i, line);
    uint32_t from = 0;
    uint32_t to = 0;
    segmentOf(line, i, start, end, from, to);
    if (from >= to || line.isCode()) continue;
    if (!remove && allHaveStyle(line, from, to, bit)) continue;
    if (toggleStyle(body, line, from, to, bit, change)) any = true;
  }
  if (!any) return StyleButton::Refused;
  reindexFrom(start.line);
  changed(start.line);
  typing = static_cast<uint8_t>(remove ? typing & ~bit : typing | bit);
  return StyleButton::Changed;
}

bool StyledDoc::lineButton(const LineButton button) {
  const uint32_t first = selectionStart().line;
  const uint32_t last = selectionEnd().line;
  StyledLine line;
  readLine(first, line);
  // The first line decides for all.
  BlockKind kind = BlockKind::Paragraph;
  uint8_t level = 0;
  switch (button) {
    case LineButton::Bullet:
      kind = line.block.kind == BlockKind::Bullet ? BlockKind::Paragraph : BlockKind::Bullet;
      break;
    case LineButton::Checkbox:
      kind = line.block.kind == BlockKind::Checkbox ? BlockKind::Paragraph : BlockKind::Checkbox;
      break;
    case LineButton::Heading:
      if (line.block.kind != BlockKind::Heading) {
        kind = BlockKind::Heading;
        level = 1;
      } else if (line.block.level < 3) {
        kind = BlockKind::Heading;
        level = static_cast<uint8_t>(line.block.level + 1);
      }
      break;
  }
  bool any = false;
  PString marker;
  BodyChange change;
  for (uint32_t i = last + 1; i-- > first;) {
    readLine(i, line);
    if (line.isCode()) continue;
    const bool same = line.block.kind == kind && (kind != BlockKind::Heading || line.block.level == level);
    if (same) continue;
    markerFor(body.data(), line, kind, level, marker);
    if (setLineMarker(body, line, marker.c_str(), change)) any = true;
  }
  if (!any) return false;
  reindexFrom(first);
  changed(first);
  caretPos = clamped(caretPos);
  anchorPos = clamped(anchorPos);
  return true;
}

bool StyledDoc::styleShown(const uint8_t bit) const {
  if (!hasSelection()) return (typing & bit) != 0;
  const DocPos start = selectionStart();
  const DocPos end = selectionEnd();
  StyledLine line;
  bool any = false;
  for (uint32_t i = start.line; i <= end.line; ++i) {
    readLine(i, line);
    uint32_t from = 0;
    uint32_t to = 0;
    segmentOf(line, i, start, end, from, to);
    if (from >= to || line.isCode()) continue;  // styles can't be set in code
    bool styleable = false;
    for (uint32_t c = from; c < to && !styleable; ++c) {
      styleable = bit == kStyleUnderline || (line.text[c] != ' ' && line.text[c] != '\t');
    }
    if (!styleable) continue;
    if (!allHaveStyle(line, from, to, bit)) return false;
    any = true;
  }
  return any;
}

bool StyledDoc::lineShown(const LineButton button) const {
  StyledLine line;
  readLine(caretPos.line, line);
  switch (button) {
    case LineButton::Bullet:
      return line.block.kind == BlockKind::Bullet;
    case LineButton::Checkbox:
      return line.block.kind == BlockKind::Checkbox;
    case LineButton::Heading:
      return line.block.kind == BlockKind::Heading;
  }
  return false;
}

}  // namespace pim::ui
