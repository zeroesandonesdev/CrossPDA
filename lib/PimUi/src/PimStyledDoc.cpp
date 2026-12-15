#include "PimStyledDoc.h"

#include <PimMemory.h>

#include <algorithm>
#include <cstring>

#include "PimClipboard.h"
#include "PimWords.h"

namespace pim::ui {

namespace {

// Room kept under kStyledBodyMax for the markers an edit may write again.
constexpr size_t kMarkerMargin = 16;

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

DocPos StyledDoc::posAtSource(const uint32_t offset) const {
  // The last line starting at or before the offset.
  uint32_t lo = 0;
  uint32_t hi = lineCount();
  while (hi - lo > 1) {
    const uint32_t mid = lo + (hi - lo) / 2;
    if (lines[mid].start <= offset) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  StyledLine line;
  readLine(lo, line);
  for (const StyledPiece& p : line.pieces) {
    if (offset < p.srcStart) return DocPos{lo, p.visStart};
    if (offset < p.srcEnd) {
      // A run shown as written maps byte for byte; a placeholder goes to its start.
      if (p.kind != RunKind::Text && p.visEnd - p.visStart != p.srcEnd - p.srcStart) return DocPos{lo, p.visStart};
      return DocPos{lo, std::min(p.visEnd, p.visStart + (offset - p.srcStart))};
    }
  }
  return DocPos{lo, line.size()};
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
  if (body.size() + length + 1 + kMarkerMargin > kStyledBodyMax) return false;  // checked before the word is selected
  PString replacement(word, length);
  replacement.push_back(' ');
  const DocPos caret = caretPos;
  if (start < caretPos.col) setSelection(DocPos{caretPos.line, start}, caretPos);
  if (type(replacement.data(), replacement.size())) return true;
  if (hasSelection()) setSelection(caret, caret);  // refused: the partial word stays as typed
  return false;
}

bool StyledDoc::type(const char* text, const size_t length) {
  if (length == 0 || body.size() + length + kMarkerMargin > kStyledBodyMax) return false;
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

bool StyledDoc::selectedText(PString& out, const size_t max) const {
  out.clear();
  const DocPos start = selectionStart();
  const DocPos end = selectionEnd();
  StyledLine line;
  for (uint32_t index = start.line; index <= end.line; ++index) {
    if (index > start.line && !appendCut(out, "\n", 1, max)) return false;
    readLine(index, line);
    uint32_t from = 0;
    uint32_t to = 0;
    segmentOf(line, index, start, end, from, to);
    // A line selected from its start keeps its list marker, as Copy in Details
    // does; a selection ending at a line's start takes nothing of it.
    const bool marker = from == 0 && (index < end.line || to > 0);
    if (!appendPlainLine(body.data(), line, from, to, marker, out, max)) return false;
  }
  return true;
}

namespace {

// Plain text from the clipboard, ready to insert: tabs become spaces, other
// control bytes (\r) go.
void cleanPart(const char* text, const size_t length, PString& out) {
  out.clear();
  for (size_t i = 0; i < length; ++i) {
    if (text[i] == '\t') {
      out.push_back(' ');
    } else if (static_cast<uint8_t>(text[i]) >= 0x20) {
      out.push_back(text[i]);
    }
  }
}

// Inserts `part` with no style at `col` of `line`, one line held as a body
// of its own and parsed with `before`. Leading spaces a heading's start can't
// show are trimmed; a part that still can't show (a fence inside code) is
// left out. Returns the visible bytes added; `after` is the line's state after.
uint32_t insertPart(PString& line, const MarkdownLineState& before, const uint32_t col, const PString& part,
                    MarkdownLineState& after) {
  StyledLine styled;
  readStyledLine(line.data(), line.size(), 0, before, styled);
  const uint32_t was = styled.size();
  after = styled.after;
  if (part.empty()) return 0;
  BodyChange change;
  if (!insertText(line, styled, col, part.data(), part.size(), 0, change)) {
    size_t spaces = 0;
    while (spaces < part.size() && part[spaces] == ' ') ++spaces;
    if (spaces == 0 || spaces == part.size() ||
        !insertText(line, styled, col, part.data() + spaces, part.size() - spaces, 0, change)) {
      return 0;
    }
  }
  readStyledLine(line.data(), line.size(), 0, before, styled);
  after = styled.after;
  return styled.size() - was;
}

}  // namespace

// The caret's line is edited on its own and the pasted lines are built one at
// a time, then all of it goes into the body at once, so a paste costs about
// its own size plus one pass over the body.
bool StyledDoc::paste(const char* text, const size_t length) {
  // Room for a backslash before every byte, and for markers.
  if (length == 0 || body.size() + 2 * length + kMarkerMargin > kStyledBodyMax) return false;
  {
    // Checked before the selection goes, so a refusal changes nothing:
    // - the body grows, doubling its block past its capacity while the old is held;
    // - the pasted lines are built apart: up to 2 x length with backslashes,
    //   and the part and line being built up to 2 x length more;
    // - the caret's line is copied and edited apart (the selection's lines bound it);
    // - the line table grows, doubling as open() allows for.
    const DocPos first = selectionStart();
    const DocPos last = selectionEnd();
    const size_t spanEnd = last.line + 1 < lineCount() ? lines[last.line + 1].start : body.size();
    const size_t span = spanEnd - lines[first.line].start;
    const auto breaks = static_cast<size_t>(std::count(text, text + length, '\n'));
    const size_t grown = body.size() + 2 * length + kMarkerMargin;
    const size_t bodyCopy = grown > body.capacity() ? std::max(grown, 2 * body.capacity()) : grown;
    const PsramBuffer probe(bodyCopy + 4 * length + 2 * span + 2 * (lines.size() + breaks + 1) * sizeof(LineInfo) +
                            256);
    if (!probe.ok()) return false;
  }
  const bool deleted = hasSelection();
  if (deleted && !deleteSelection()) return false;
  const uint32_t index = caretPos.line;
  const MarkdownLineState before = lines[index].before;
  StyledLine line;
  readLine(index, line);
  const uint32_t lineStart = line.block.lineStart;
  const uint32_t lineEnd = line.block.lineEnd;
  const char* lineBreak = lineEnd < body.size() && body[lineEnd] == '\r' ? "\r\n" : "\n";
  PString head(body, lineStart, lineEnd - lineStart);  // the caret's line, as a body of its own
  readStyledLine(head.data(), head.size(), 0, before, line);
  PString part;
  MarkdownLineState state;
  DocPos caret = caretPos;

  const char* firstBreak = static_cast<const char*>(std::memchr(text, '\n', length));
  bool split = false;
  PString tail;
  if (firstBreak) {
    // Split at the caret: the first part ends the head, the last starts the tail.
    BodyChange change;
    split = splitLine(head, line, caret.col, "", change);
    if (split) {
      StyledLine first;
      readStyledLine(head.data(), head.size(), 0, before, first);
      tail.assign(head, first.next, PString::npos);
      head.resize(first.block.lineEnd);
      caret.col = first.size();
    }
  }
  if (!split) {
    // One line, or a split the line refused: line breaks become spaces.
    PString joined(text, length);
    std::replace(joined.begin(), joined.end(), '\n', ' ');
    cleanPart(joined.data(), joined.size(), part);
    const uint32_t added = insertPart(head, before, caret.col, part, state);
    if (added == 0 && !deleted) return false;
    caret.col += added;
    body.replace(lineStart, lineEnd - lineStart, head);
  } else {
    cleanPart(text, static_cast<size_t>(firstBreak - text), part);
    caret.col += insertPart(head, before, caret.col, part, state);
    PString out;
    out.reserve(head.size() + 2 * length + tail.size());
    out += head;
    size_t at = static_cast<size_t>(firstBreak - text) + 1;
    PString middle;
    while (true) {
      const auto* found = static_cast<const char*>(std::memchr(text + at, '\n', length - at));
      const size_t end = found ? static_cast<size_t>(found - text) : length;
      cleanPart(text + at, end - at, part);
      ++caret.line;
      if (!found) {  // the last part starts the tail
        MarkdownLineState ignored;
        caret.col = insertPart(tail, state, 0, part, ignored);
        break;
      }
      middle.clear();
      const MarkdownLineState above = state;
      insertPart(middle, above, 0, part, state);
      out += lineBreak;
      out += middle;
      at = end + 1;
    }
    out += lineBreak;
    out += tail;
    body.replace(lineStart, lineEnd - lineStart, out);
  }
  reindexFrom(index);
  changed(index);
  setCaret(caret);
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
