#include "PimStyledEdit.h"

#include <PimMemory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "PimTextEdit.h"

namespace pim::ui {

namespace {

constexpr uint8_t kCharTyped = 0x80;  // internal: typed in this edit
constexpr uint8_t kBoldItalic = kStyleBold | kStyleItalic;

bool isSpace(const char c) { return c == ' ' || c == '\t'; }

bool isWordByte(const char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
         static_cast<unsigned char>(c) >= 0x80;  // part of a UTF-8 letter
}

// A byte that shows bold or italic: spaces don't, links and text do.
bool showsStyle(const StyledLine& line, const uint32_t i, const uint8_t bit) {
  return bit == kStyleUnderline || !isSpace(line.text[i]) || (line.flags[i] & kCharLink);
}

// What a line should show: visible bytes with their styles and flags.
struct Chars {
  PString bytes;
  PVector<uint8_t> styles;
  PVector<uint8_t> flags;

  void reserve(const size_t n) {
    bytes.reserve(n);
    styles.reserve(n);
    flags.reserve(n);
  }
  void add(const StyledLine& line, const uint32_t from, const uint32_t to) {
    bytes.append(line.text, from, to - from);
    styles.insert(styles.end(), line.styles.begin() + from, line.styles.begin() + to);
    flags.insert(flags.end(), line.flags.begin() + from, line.flags.begin() + to);
  }
  void addTyped(const char* text, const size_t length, const uint8_t style) {
    bytes.append(text, length);
    styles.insert(styles.end(), length, style);
    flags.insert(flags.end(), length, kCharTyped);
  }
  uint32_t size() const { return static_cast<uint32_t>(bytes.size()); }
};

// A heading can't show spaces before its text (the parser skips them).
// False if any dropped space was typed: it could not show as typed.
bool dropHeadingSpaces(Chars& want, const MarkdownBlock& shape) {
  if (shape.kind != BlockKind::Heading) return true;
  uint32_t n = 0;
  bool typed = false;
  while (n < want.size() && isSpace(want.bytes[n]) && !(want.flags[n] & kCharLink)) {
    typed = typed || (want.flags[n] & kCharTyped);
    ++n;
  }
  want.bytes.erase(0, n);
  want.styles.erase(want.styles.begin(), want.styles.begin() + n);
  want.flags.erase(want.flags.begin(), want.flags.begin() + n);
  return !typed;
}

bool sameShape(const MarkdownBlock& a, const MarkdownBlock& b) {
  return a.kind == b.kind && a.level == b.level && a.checked == b.checked &&
         (a.kind != BlockKind::Numbered || a.number == b.number);
}

// Bold and italic don't show on spaces, so they aren't compared there.
bool sameText(const StyledLine& got, const Chars& want) {
  if (got.text != want.bytes) return false;
  for (uint32_t i = 0; i < want.size(); ++i) {
    if ((got.flags[i] & kCharLink) != (want.flags[i] & kCharLink)) return false;
    const bool space = isSpace(want.bytes[i]) && !(want.flags[i] & kCharLink);
    const uint8_t mask = space ? static_cast<uint8_t>(~kBoldItalic) : 0xFF;
    if ((got.styles[i] ^ want.styles[i]) & mask) return false;
  }
  return true;
}

// What a candidate line must parse to.
struct Target {
  MarkdownBlock shape;
  bool anyShape = false;  // code split: each half may parse as any kind
  MarkdownLineState before;
  const MarkdownLineState* after = nullptr;  // the state lines below expect, when it must be kept
  const Chars* want = nullptr;
};

// Parses candidates; one per edit, so retries reuse its memory.
struct Checker {
  StyledLine got;
  PVector<MarkdownRun> runs;
};

void readLine(const char* body, size_t length, uint32_t lineStart, const MarkdownLineState& before, StyledLine& out,
              PVector<MarkdownRun>& runs);

// Whether `line` (one line, no break) shows `target`; `checker.got` keeps
// the parse.
bool shows(const char* line, const size_t length, const Target& target, Checker& checker) {
  StyledLine& got = checker.got;
  readLine(line, length, 0, target.before, got, checker.runs);
  if (!target.anyShape) {
    if (!sameShape(got.block, target.shape)) return false;
    // The marker is copied from the source, so the content must start after
    // it; a heading or checkbox may take spaces after it too.
    const uint32_t prefix = target.shape.contentStart - target.shape.lineStart;
    if (got.block.contentStart < prefix) return false;
    for (uint32_t i = prefix; i < got.block.contentStart; ++i) {
      const bool spaced = target.shape.kind == BlockKind::Heading || target.shape.kind == BlockKind::Checkbox;
      if (!spaced || !isSpace(line[i])) return false;
    }
  }
  if (target.after && got.after.inFence != target.after->inFence) return false;
  return sameText(got, *target.want);
}

// --- Writing a line's content again ---

// Marker forms tried in turn: italic '*' or '_', bold "**" or "__". The
// first that parses back as asked is kept; '_' helps where '*' markers
// would touch and merge.
constexpr int kVariants = 4;
const char* italicMark(const int variant) { return (variant & 1) ? "_" : "*"; }
const char* boldMark(const int variant) { return (variant & 2) ? "__" : "**"; }

// How much is escaped: 0 only what was escaped before; 1 also typed
// characters that could format; 2 every such character.
constexpr int kTiers = 3;

// Characters that can format anywhere in a line.
bool formats(const char c) { return c == '*' || c == '_' || c == '<' || c == '[' || c == '\\'; }

// Where a paragraph's content starts, and the end of any digits there.
struct LineStart {
  uint32_t firstNonSpace = 0;
  uint32_t digitsEnd = 0;
};

LineStart lineStartOf(const Chars& chars) {
  LineStart s;
  while (s.firstNonSpace < chars.size() && isSpace(chars.bytes[s.firstNonSpace])) ++s.firstNonSpace;
  s.digitsEnd = s.firstNonSpace;
  while (s.digitsEnd < chars.size() && chars.bytes[s.digitsEnd] >= '0' && chars.bytes[s.digitsEnd] <= '9') {
    ++s.digitsEnd;
  }
  return s;
}

// Whether byte `i` needs a backslash to show as text.
bool needsEscape(const Chars& chars, const uint32_t i, const int tier, const bool paragraph, const LineStart& start) {
  const uint8_t flags = chars.flags[i];
  if (flags & kCharLink) return false;
  if (flags & kCharEscaped) return true;
  if (tier == 0 || (tier == 1 && !(flags & kCharTyped))) return false;
  const char c = chars.bytes[i];
  if (formats(c)) return true;
  if (!paragraph) return false;
  // A paragraph must not start like a heading, list item, numbered item or fence.
  if (i == start.firstNonSpace) return c == '#' || c == '-' || c == '+' || c == '`' || c == '~';
  return (c == '.' || c == ')') && i == start.digitsEnd && start.digitsEnd > start.firstNonSpace;
}

void appendOpen(PString& out, const uint8_t style, const int variant) {
  if (style & kStyleUnderline) out += "<u>";
  if (style & kStyleItalic) out += italicMark(variant);
  if (style & kStyleBold) out += boldMark(variant);
}

void appendClose(PString& out, const uint8_t style, const int variant) {
  if (style & kStyleBold) out += boldMark(variant);
  if (style & kStyleItalic) out += italicMark(variant);
  if (style & kStyleUnderline) out += "</u>";
}

// Bold and italic on spaces follow the text both sides, so a space between
// two bold words is inside the markers and one at a bold word's edge is
// outside (a marker can't close after a space).
void spaceStyles(const Chars& chars, PVector<uint8_t>& styles) {
  styles = chars.styles;
  const uint32_t n = chars.size();
  uint32_t i = 0;
  while (i < n) {
    if (!isSpace(chars.bytes[i]) || (chars.flags[i] & kCharLink)) {
      ++i;
      continue;
    }
    uint32_t end = i;
    while (end < n && isSpace(chars.bytes[end]) && !(chars.flags[end] & kCharLink)) ++end;
    const uint8_t left = i > 0 ? styles[i - 1] : 0;
    const uint8_t right = end < n ? chars.styles[end] : 0;
    const uint8_t kept = left & right & kBoldItalic;
    for (uint32_t s = i; s < end; ++s) styles[s] = static_cast<uint8_t>((styles[s] & ~kBoldItalic) | kept);
    i = end;
  }
}

void appendContent(PString& out, const Chars& chars, const PVector<uint8_t>& styles, const int variant, const int tier,
                   const bool paragraph) {
  const LineStart start = lineStartOf(chars);
  uint32_t i = 0;
  while (i < chars.size()) {
    const uint8_t style = styles[i];
    appendOpen(out, style, variant);
    for (; i < chars.size() && styles[i] == style; ++i) {
      if (needsEscape(chars, i, tier, paragraph, start)) out += '\\';
      out += chars.bytes[i];
    }
    appendClose(out, style, variant);
  }
}

// The line's marker ("# ", "- [ ] "), with the space a heading or checkbox
// needs before content. `prefixSource` holds the marker at `shape`'s offsets.
void appendPrefix(PString& out, const char* prefixSource, const MarkdownBlock& shape, const bool hasContent) {
  out.append(prefixSource + shape.lineStart, shape.contentStart - shape.lineStart);
  const bool needsSpace = shape.kind == BlockKind::Heading || shape.kind == BlockKind::Checkbox;
  if (needsSpace && hasContent && (out.empty() || out.back() != ' ')) out += ' ';
}

// Writes the whole line for `target` in each marker form and escape tier
// until one parses back as asked.
bool writeLine(const char* prefixSource, const Target& target, PString& out, Checker& checker) {
  const bool paragraph = target.shape.kind == BlockKind::Paragraph;
  PVector<uint8_t> styles;
  spaceStyles(*target.want, styles);
  for (int tier = 0; tier < kTiers; ++tier) {
    for (int variant = 0; variant < kVariants; ++variant) {
      out.clear();
      appendPrefix(out, prefixSource, target.shape, target.want->size() > 0);
      appendContent(out, *target.want, styles, variant, tier, paragraph);
      if (shows(out.data(), out.size(), target, checker)) return true;
    }
  }
  return false;
}

void replace(PString& body, const uint32_t start, const uint32_t end, const PString& with, BodyChange& change) {
  body.replace(start, end - start, with);
  change.start = start;
  change.removed = end - start;
  change.added = static_cast<uint32_t>(with.size());
}

// Whether PSRAM has room for an edit that makes a `lineLength` line: its
// checks need several copies of the line, and a body that grows may be
// copied. Without this check a failed allocation would abort the firmware.
bool roomFor(const size_t bodyCopy, const size_t lineLength) {
  const PsramBuffer probe(bodyCopy + 12 * lineLength + 256);
  return probe.ok();
}

// The same, for a body growing to `grown` bytes: past its capacity the string
// allocates double while the old block is still held.
bool roomFor(const PString& body, const size_t grown, const size_t lineLength) {
  const size_t bodyCopy = grown > body.capacity() ? std::max(grown, 2 * body.capacity()) : grown;
  const PsramBuffer probe(bodyCopy + 12 * lineLength + 256);
  return probe.ok();
}

// The source offset of visible byte `col`, including the backslash that
// hides before it.
uint32_t sourceOf(const StyledLine& line, const uint32_t col) {
  if (line.isCode()) return line.block.lineStart + col;
  for (const StyledPiece& p : line.pieces) {
    if (col >= p.visStart && col < p.visEnd) {
      const uint32_t at = p.srcStart + (col - p.visStart);
      return (col == p.visStart && (line.flags[col] & kCharEscaped)) ? at - 1 : at;
    }
  }
  return line.block.lineEnd;
}

// The source offset just after visible byte `col - 1`.
uint32_t sourceAfter(const StyledLine& line, const uint32_t col) {
  if (line.isCode()) return line.block.lineStart + col;
  if (col == 0) return line.block.contentStart;
  for (const StyledPiece& p : line.pieces) {
    if (col > p.visStart && col <= p.visEnd) return p.srcStart + (col - p.visStart);
  }
  return line.block.lineEnd;
}

// Where text typed at `col` in `style` can go without moving markers.
bool insertSite(const StyledLine& line, const uint32_t col, const uint8_t style, uint32_t& at) {
  if (line.isCode()) {
    at = line.block.lineStart + col;
    return true;
  }
  if (line.pieces.empty()) {
    at = line.block.contentStart;
    return style == 0;
  }
  const StyledPiece* left = nullptr;
  const StyledPiece* right = nullptr;
  for (const StyledPiece& p : line.pieces) {
    if (col > p.visStart && col < p.visEnd) {
      if (p.kind != RunKind::Text || p.style != style) return false;
      at = p.srcStart + (col - p.visStart);
      return true;
    }
    if (p.visEnd == col) left = &p;
    if (p.visStart == col) right = &p;
  }
  if (left && left->style == style) {
    at = left->srcEnd;
    return true;
  }
  if (right && right->style == style) {
    at = right->srcStart - ((line.flags[col] & kCharEscaped) ? 1 : 0);
    return true;
  }
  return false;
}

// The text piece holding all of [start, end), if one does.
const StyledPiece* textPieceHolding(const StyledLine& line, const uint32_t start, const uint32_t end) {
  for (const StyledPiece& p : line.pieces) {
    if (p.kind == RunKind::Text && start >= p.visStart && end <= p.visEnd) return &p;
  }
  return nullptr;
}

// The whole line with `with` in place of source [from, to).
void spliced(const PString& body, const StyledLine& line, const uint32_t from, const uint32_t to, const char* with,
             const size_t withLength, PString& out) {
  out.assign(body, line.block.lineStart, from - line.block.lineStart);
  out.append(with, withLength);
  out.append(body, to, line.block.lineEnd - to);
}

Target targetFor(const StyledLine& line, const Chars& want, const MarkdownLineState* after) {
  Target t;
  t.shape = line.block;
  t.before = line.before;
  t.after = after;
  t.want = &want;
  return t;
}

void readLine(const char* body, const size_t length, const uint32_t lineStart, const MarkdownLineState& before,
              StyledLine& out, PVector<MarkdownRun>& runs) {
  const auto size = static_cast<uint32_t>(length);
  uint32_t lineBreak = lineStart;
  while (lineBreak < size && body[lineBreak] != '\n') ++lineBreak;
  const uint32_t lineEnd = lineBreak > lineStart && body[lineBreak - 1] == '\r' ? lineBreak - 1 : lineBreak;
  out.before = before;
  out.after = before;
  out.next = lineBreak < size ? lineBreak + 1 : size;
  out.text.clear();
  out.styles.clear();
  out.flags.clear();
  out.pieces.clear();
  runs.clear();
  out.block = parseMarkdownLine(body, lineStart, lineEnd, out.after, runs);
  const uint32_t visible = lineEnd - out.block.contentStart;  // at most
  out.text.reserve(visible);
  out.styles.reserve(visible);
  out.flags.reserve(visible);
  out.pieces.reserve(runs.size());
  uint32_t previousEnd = out.block.contentStart;
  for (const MarkdownRun& run : runs) {
    StyledPiece piece;
    piece.visStart = out.size();
    piece.srcStart = run.start;
    piece.srcEnd = run.end;
    piece.nameStart = run.nameStart;
    piece.nameEnd = run.nameEnd;
    piece.style = run.style;
    piece.kind = run.kind;
    out.text.append(body + run.start, run.end - run.start);
    piece.visEnd = out.size();
    const bool link = run.kind != RunKind::Text;
    out.styles.insert(out.styles.end(), run.end - run.start, run.style);
    out.flags.insert(out.flags.end(), run.end - run.start, link ? kCharLink : 0);
    // A run starting just after a hidden backslash shows an escaped character.
    if (!link && !out.isCode() && run.start > previousEnd && body[run.start - 1] == '\\' &&
        isMarkdownEscapable(body[run.start])) {
      out.flags[piece.visStart] |= kCharEscaped;
    }
    previousEnd = run.end;
    out.pieces.push_back(piece);
  }
}

}  // namespace

void readStyledLine(const char* body, const size_t length, const uint32_t lineStart, const MarkdownLineState& before,
                    StyledLine& out) {
  PVector<MarkdownRun> runs;
  readLine(body, length, lineStart, before, out, runs);
}

uint8_t styleAt(const StyledLine& line, const uint32_t col) {
  if (line.text.empty()) return 0;
  if (col > 0) return line.styles[col - 1];
  return line.styles[0];
}

bool wordAround(const StyledLine& line, const uint32_t col, uint32_t& start, uint32_t& end, const bool touching) {
  const auto word = [&line](const uint32_t i) {
    if (line.flags[i] & kCharLink) return false;
    if (isWordByte(line.text[i])) return true;
    // An apostrophe inside a word ("don't") is part of it.
    return line.text[i] == '\'' && i > 0 && i + 1 < line.size() && isWordByte(line.text[i - 1]) &&
           isWordByte(line.text[i + 1]);
  };
  const bool before = col > 0 && col <= line.size() && word(col - 1);
  const bool after = col < line.size() && word(col);
  if (touching ? !(before || after) : !(before && after)) return false;
  start = col;
  while (start > 0 && word(start - 1)) --start;
  end = col;
  while (end < line.size() && word(end)) ++end;
  return true;
}

bool allHaveStyle(const StyledLine& line, const uint32_t start, const uint32_t end, const uint8_t bit) {
  bool any = false;
  for (uint32_t i = start; i < end && i < line.size(); ++i) {
    if (!showsStyle(line, i, bit)) continue;
    if (!(line.styles[i] & bit)) return false;
    any = true;
  }
  return any;
}

uint32_t nextCaret(const StyledLine& line, const uint32_t col) {
  if (col >= line.size()) return line.size();
  if (line.flags[col] & kCharLink) {
    for (const StyledPiece& p : line.pieces) {
      if (col >= p.visStart && col < p.visEnd) return p.visEnd;
    }
  }
  return static_cast<uint32_t>(nextChar(line.text.data(), line.size(), col));
}

uint32_t previousCaret(const StyledLine& line, const uint32_t col) {
  if (col == 0) return 0;
  if (line.flags[col - 1] & kCharLink) {
    for (const StyledPiece& p : line.pieces) {
      if (col > p.visStart && col <= p.visEnd) return p.visStart;
    }
  }
  return static_cast<uint32_t>(previousChar(line.text.data(), col));
}

bool insertText(PString& body, const StyledLine& line, const uint32_t col, const char* text, const size_t length,
                const uint8_t style, BodyChange& change) {
  change = BodyChange{};
  if (length == 0 || col > line.size() || std::memchr(text, '\n', length) || std::memchr(text, '\r', length)) {
    return false;
  }
  const uint32_t lineLength = line.block.lineEnd - line.block.lineStart;
  if (!roomFor(body, body.size() + length, lineLength + length)) return false;
  const uint8_t typedStyle = line.isCode() ? 0 : style;
  Chars want;
  want.reserve(line.size() + length);
  want.add(line, 0, col);
  want.addTyped(text, length, typedStyle);
  want.add(line, col, line.size());
  if (!dropHeadingSpaces(want, line.block)) return false;
  const Target target = targetFor(line, want, &line.after);
  Checker checker;
  PString candidate;
  candidate.reserve(lineLength + 2 * length);

  uint32_t at = 0;
  if (insertSite(line, col, typedStyle, at)) {
    spliced(body, line, at, at, text, length, candidate);
    if (shows(candidate.data(), candidate.size(), target, checker)) {
      replace(body, line.block.lineStart, line.block.lineEnd, candidate, change);
      return true;
    }
    if (line.isCode()) return false;  // code shows backslashes, so can't escape
    // The same place, with a backslash before typed characters that format.
    PString escaped;
    for (size_t i = 0; i < length; ++i) {
      if (formats(text[i])) escaped += '\\';
      escaped += text[i];
    }
    spliced(body, line, at, at, escaped.data(), escaped.size(), candidate);
    if (shows(candidate.data(), candidate.size(), target, checker)) {
      replace(body, line.block.lineStart, line.block.lineEnd, candidate, change);
      return true;
    }
  }
  if (line.isCode() || !writeLine(body.data(), target, candidate, checker)) return false;
  replace(body, line.block.lineStart, line.block.lineEnd, candidate, change);
  return true;
}

bool deleteText(PString& body, const StyledLine& from, const uint32_t fromCol, const StyledLine& to,
                const uint32_t toCol, BodyChange& change) {
  change = BodyChange{};
  const bool sameLine = from.block.lineStart == to.block.lineStart;
  if (fromCol > from.size() || toCol > to.size() || (sameLine && fromCol >= toCol) ||
      to.block.lineStart < from.block.lineStart) {
    return false;
  }
  // The body only shrinks; the checks copy the joined line.
  if (!roomFor(0, (from.block.lineEnd - from.block.lineStart) + (to.block.lineEnd - to.block.lineStart))) {
    return false;
  }
  Chars want;
  want.reserve(fromCol + to.size() - toCol);
  want.add(from, 0, fromCol);
  want.add(to, toCol, to.size());
  dropHeadingSpaces(want, from.block);
  // The fence state may change (owner's choice): fence lines are visible
  // text, so deleting one changes the lines below as in any Markdown editor.
  const Target target = targetFor(from, want, nullptr);
  Checker checker;

  const uint32_t start = fromCol == from.size() ? from.block.lineEnd : sourceOf(from, fromCol);
  const uint32_t end = sourceAfter(to, toCol);
  PString candidate;
  candidate.assign(body, from.block.lineStart, start - from.block.lineStart);
  candidate.append(body, end, to.block.lineEnd - end);
  bool ok = shows(candidate.data(), candidate.size(), target, checker);
  if (!ok && !from.isCode()) ok = writeLine(body.data(), target, candidate, checker);
  if (!ok) return false;
  change.belowChanged = checker.got.after.inFence != to.after.inFence;
  replace(body, from.block.lineStart, to.block.lineEnd, candidate, change);
  return true;
}

bool splitLine(PString& body, const StyledLine& line, const uint32_t col, const char* newPrefix, BodyChange& change) {
  change = BodyChange{};
  const size_t prefixLength = std::strlen(newPrefix);
  if (col > line.size() || std::memchr(newPrefix, '\n', prefixLength) || std::memchr(newPrefix, '\r', prefixLength) ||
      (line.isCode() && prefixLength > 0)) {
    return false;
  }
  const uint32_t lineLength = line.block.lineEnd - line.block.lineStart;
  if (!roomFor(body, body.size() + prefixLength + 2, lineLength + prefixLength)) return false;
  const bool crlf = line.block.lineEnd < body.size() && body[line.block.lineEnd] == '\r';

  Chars first;
  first.add(line, 0, col);
  dropHeadingSpaces(first, line.block);
  Chars second;
  second.add(line, col, line.size());
  // The new line's shape is what its prefix parses to.
  PString prefixLine(newPrefix);
  prefixLine += 'x';
  MarkdownLineState state = line.before;
  PVector<MarkdownRun> runs;
  MarkdownBlock newShape = parseMarkdownLine(prefixLine.data(), 0, prefixLine.size(), state, runs);
  newShape.contentStart = std::min<uint32_t>(newShape.contentStart, prefixLength);
  dropHeadingSpaces(second, newShape);

  // Code splits anywhere; each half shows its bytes as they are, in
  // whatever kind it parses to (Enter after a closing fence makes a
  // paragraph). As with typing, the fence state below must not change.
  Target firstTarget = targetFor(line, first, nullptr);
  Target secondTarget;
  secondTarget.shape = newShape;
  secondTarget.want = &second;
  secondTarget.after = &line.after;
  firstTarget.anyShape = secondTarget.anyShape = line.isCode();
  Checker checker;

  // Breaking between bytes keeps the source when no marker spans the break.
  const uint32_t at = col == line.size() ? line.block.lineEnd : sourceOf(line, col);
  PString a;
  a.assign(body, line.block.lineStart, at - line.block.lineStart);
  PString b(newPrefix);
  b.append(body, at, line.block.lineEnd - at);
  bool ok = shows(a.data(), a.size(), firstTarget, checker);
  if (ok) {
    secondTarget.before = checker.got.after;
    ok = shows(b.data(), b.size(), secondTarget, checker);
  }
  // Otherwise each half is written again; the new prefix is the source of
  // the second half's marker.
  if (!ok && !line.isCode() && writeLine(body.data(), firstTarget, a, checker)) {
    secondTarget.before = checker.got.after;
    ok = writeLine(newPrefix, secondTarget, b, checker);
  }
  if (!ok) return false;
  PString joined;
  joined.reserve(a.size() + b.size() + 2);
  joined = a;
  joined += crlf ? "\r\n" : "\n";
  joined += b;
  replace(body, line.block.lineStart, line.block.lineEnd, joined, change);
  return true;
}

bool toggleStyle(PString& body, const StyledLine& line, const uint32_t start, const uint32_t end, const uint8_t bit,
                 BodyChange& change) {
  change = BodyChange{};
  if (line.isCode() || start >= end || end > line.size()) return false;
  bool any = false;
  for (uint32_t i = start; i < end && !any; ++i) any = showsStyle(line, i, bit);
  if (!any) return false;
  const uint32_t lineLength = line.block.lineEnd - line.block.lineStart;
  if (!roomFor(body, body.size() + 32, lineLength)) return false;
  const bool remove = allHaveStyle(line, start, end, bit);
  Chars want;
  want.reserve(line.size());
  want.add(line, 0, line.size());
  for (uint32_t i = start; i < end; ++i) {
    want.styles[i] = static_cast<uint8_t>(remove ? want.styles[i] & ~bit : want.styles[i] | bit);
  }
  const Target target = targetFor(line, want, &line.after);
  Checker checker;
  PString candidate;
  candidate.reserve(lineLength + 16);

  // Adding a style inside one piece: markers around the range only.
  const StyledPiece* piece = remove ? nullptr : textPieceHolding(line, start, end);
  if (piece) {
    const uint32_t from = sourceOf(line, start);
    const uint32_t to = sourceAfter(line, end);
    for (int variant = 0; variant < kVariants; ++variant) {
      candidate.assign(body, line.block.lineStart, from - line.block.lineStart);
      appendOpen(candidate, bit, variant);
      candidate.append(body, from, to - from);
      appendClose(candidate, bit, variant);
      candidate.append(body, to, line.block.lineEnd - to);
      if (shows(candidate.data(), candidate.size(), target, checker)) {
        replace(body, line.block.lineStart, line.block.lineEnd, candidate, change);
        return true;
      }
    }
  }
  if (!writeLine(body.data(), target, candidate, checker)) return false;
  replace(body, line.block.lineStart, line.block.lineEnd, candidate, change);
  return true;
}

StyleButton pressStyleButton(PString& body, const StyledLine& line, const uint32_t selStart, const uint32_t selEnd,
                             const uint8_t bit, uint8_t& typingStyle, BodyChange& change) {
  change = BodyChange{};
  uint32_t start = selStart;
  uint32_t end = selEnd;
  if (start == end && !wordAround(line, selStart, start, end)) {
    typingStyle ^= bit;
    return StyleButton::Pending;
  }
  const bool remove = allHaveStyle(line, start, end, bit);
  if (!toggleStyle(body, line, start, end, bit, change)) return StyleButton::Refused;
  typingStyle = static_cast<uint8_t>(remove ? typingStyle & ~bit : typingStyle | bit);
  return StyleButton::Changed;
}

namespace {

bool isListKind(const BlockKind kind) {
  return kind == BlockKind::Bullet || kind == BlockKind::Numbered || kind == BlockKind::Checkbox;
}

// A list line's indent: its source before the marker.
void appendIndent(const char* body, const StyledLine& line, PString& out) {
  if (!isListKind(line.block.kind)) return;
  for (uint32_t i = line.block.lineStart; i < line.block.lineEnd && isSpace(body[i]); ++i) out += body[i];
}

}  // namespace

void markerFor(const char* body, const StyledLine& line, const BlockKind kind, const uint8_t level, PString& out) {
  out.clear();
  switch (kind) {
    case BlockKind::Bullet:
      appendIndent(body, line, out);
      out += "- ";
      break;
    case BlockKind::Checkbox:
      appendIndent(body, line, out);
      out += "- [ ] ";
      break;
    case BlockKind::Heading:
      out.append(std::clamp<uint8_t>(level, 1, 3), '#');
      out += ' ';
      break;
    default:
      break;
  }
}

void continuationMarker(const char* body, const StyledLine& line, PString& out) {
  out.clear();
  const MarkdownBlock& block = line.block;
  if (!isListKind(block.kind)) return;
  appendIndent(body, line, out);
  const uint32_t at = block.lineStart + static_cast<uint32_t>(out.size());  // the marker itself
  if (block.kind == BlockKind::Numbered) {
    uint32_t digits = at;
    while (digits < block.lineEnd && body[digits] >= '0' && body[digits] <= '9') ++digits;
    char number[16];
    snprintf(number, sizeof(number), "%lu", static_cast<unsigned long>(block.number) + 1);
    out += number;
    out += body[digits];  // '.' or ')'
    out += ' ';
    return;
  }
  out += body[at];  // '-', '*' or '+'
  out += block.kind == BlockKind::Checkbox ? " [ ] " : " ";
}

bool setLineMarker(PString& body, const StyledLine& line, const char* marker, BodyChange& change) {
  change = BodyChange{};
  if (line.isCode()) return false;
  const size_t markerLength = std::strlen(marker);
  if (std::memchr(marker, '\n', markerLength) || std::memchr(marker, '\r', markerLength)) return false;
  const uint32_t lineLength = line.block.lineEnd - line.block.lineStart;
  if (!roomFor(body, body.size() + markerLength, lineLength + markerLength)) return false;
  // The new kind: what the marker parses to.
  PString markerLine(marker);
  markerLine += 'x';
  MarkdownLineState state = line.before;
  PVector<MarkdownRun> runs;
  MarkdownBlock shape = parseMarkdownLine(markerLine.data(), 0, markerLine.size(), state, runs);
  shape.contentStart = std::min<uint32_t>(shape.contentStart, markerLength);
  Chars want;
  want.reserve(line.size());
  want.add(line, 0, line.size());
  dropHeadingSpaces(want, shape);
  Target target;
  target.shape = shape;
  target.before = line.before;
  target.after = &line.after;
  target.want = &want;
  Checker checker;

  PString candidate(marker);
  candidate.append(body, line.block.contentStart, line.block.lineEnd - line.block.contentStart);
  if (!shows(candidate.data(), candidate.size(), target, checker) && !writeLine(marker, target, candidate, checker)) {
    return false;
  }
  replace(body, line.block.lineStart, line.block.lineEnd, candidate, change);
  return true;
}

}  // namespace pim::ui
