#include "PimMarkdown.h"

namespace pim::ui {

namespace {

bool isSpace(const char c) { return c == ' ' || c == '\t'; }

bool isWordChar(const char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
         (static_cast<unsigned char>(c) >= 0x80);  // part of a UTF-8 letter
}

bool startsWith(const char* text, const uint32_t at, const uint32_t end, const char* prefix) {
  uint32_t i = at;
  for (; *prefix != '\0'; ++prefix, ++i) {
    if (i >= end || text[i] != *prefix) return false;
  }
  return true;
}

uint32_t find(const char* text, uint32_t from, const uint32_t end, const char* needle) {
  for (; from < end; ++from) {
    if (startsWith(text, from, end, needle)) return from;
  }
  return end;
}

uint32_t markerRunLength(const char* text, const uint32_t at, const uint32_t end) {
  uint32_t i = at;
  while (i < end && text[i] == text[at]) ++i;
  return i - at;
}

void addText(PVector<MarkdownRun>& runs, const uint32_t start, const uint32_t end, const uint8_t style) {
  if (start >= end) return;
  MarkdownRun run;
  run.start = start;
  run.end = end;
  run.style = style;
  runs.push_back(run);
}

// A link "[name](target)" starting at the '['. Sets `close` to the ')'.
bool parseLink(const char* text, const uint32_t open, const uint32_t end, uint32_t& nameEnd, uint32_t& targetStart,
               uint32_t& close) {
  for (nameEnd = open + 1; nameEnd < end && text[nameEnd] != ']'; ++nameEnd) {
    if (text[nameEnd] == '[') return false;
  }
  if (nameEnd + 1 >= end || text[nameEnd + 1] != '(') return false;
  targetStart = nameEnd + 2;
  for (close = targetStart; close < end && text[close] != ')'; ++close) {
    if (isSpace(text[close]) || text[close] == '(' || text[close] == '[') return false;
  }
  return close < end && close > targetStart;
}

// Whether the byte at `at` follows an odd number of backslashes, so shows as text.
bool escaped(const char* text, const uint32_t lineStart, const uint32_t at) {
  uint32_t backslashes = 0;
  while (at - backslashes > lineStart && text[at - backslashes - 1] == '\\') ++backslashes;
  return (backslashes & 1) != 0;
}

// The closing run of exactly `count` `marker` characters, or `end`. An
// escaped marker (\*) is text, so it cannot close.
uint32_t findCloser(const char* text, const uint32_t lineStart, uint32_t from, const uint32_t end, const char marker,
                    const uint32_t count) {
  while (from < end) {
    if (text[from] != marker) {
      ++from;
      continue;
    }
    if (escaped(text, lineStart, from)) {
      ++from;
      continue;
    }
    const uint32_t length = markerRunLength(text, from, end);
    const bool flanked =
        !isSpace(text[from - 1]) && (marker != '_' || from + length >= end || !isWordChar(text[from + length]));
    if (length == count && flanked) return from;
    from += length;
  }
  return end;
}

// Nesting beyond this is shown as text. Real notes nest two or three deep;
// the cap bounds stack use whatever the input.
constexpr int kMaxInlineDepth = 8;

void parseInline(const char* text, const uint32_t start, const uint32_t end, const uint8_t style, const int depth,
                 PVector<MarkdownRun>& runs) {
  if (depth >= kMaxInlineDepth) {
    addText(runs, start, end, style);
    return;
  }
  // Where a closer search already failed. A later search can only fail too,
  // as matching depends on nearby bytes only, so each line is scanned in
  // linear time even with many unclosed markers.
  uint32_t noCloserFrom[2][4] = {{end, end, end, end}, {end, end, end, end}};  // ['*' or '_'][count]
  uint32_t noUnderlineCloseFrom = end;
  uint32_t textStart = start;
  uint32_t i = start;
  while (i < end) {
    const char c = text[i];
    // A backslash hides itself and makes the next character plain text.
    if (c == '\\' && i + 1 < end && isMarkdownEscapable(text[i + 1])) {
      addText(runs, textStart, i, style);
      textStart = i + 1;
      i += 2;
      continue;
    }
    // Attachment links: ![name](target), or [name](:/id) as Joplin writes them.
    if (c == '[' || (c == '!' && i + 1 < end && text[i + 1] == '[')) {
      const bool image = c == '!';
      const uint32_t open = image ? i + 1 : i;
      uint32_t nameEnd = 0;
      uint32_t targetStart = 0;
      uint32_t close = 0;
      if (parseLink(text, open, end, nameEnd, targetStart, close) &&
          (image || startsWith(text, targetStart, close, ":/"))) {
        addText(runs, textStart, i, style);
        MarkdownRun run;
        run.kind = image ? RunKind::Image : RunKind::Attachment;
        run.start = i;
        run.end = close + 1;
        const bool named = nameEnd > open + 1;
        run.nameStart = named ? open + 1 : targetStart;
        run.nameEnd = named ? nameEnd : close;
        run.style = style;
        runs.push_back(run);
        i = textStart = close + 1;
        continue;
      }
    }
    if (i + 3 < noUnderlineCloseFrom && startsWith(text, i, end, "<u>")) {
      uint32_t close = find(text, i + 3, end, "</u>");
      while (close < end && escaped(text, start, close)) close = find(text, close + 1, end, "</u>");
      if (close >= end) noUnderlineCloseFrom = i + 3;
      if (close < end && close > i + 3) {
        addText(runs, textStart, i, style);
        parseInline(text, i + 3, close, style | kStyleUnderline, depth + 1, runs);
        i = textStart = close + 4;
        continue;
      }
    }
    if (c == '*' || c == '_') {
      const uint32_t count = markerRunLength(text, i, end);
      const bool opens = count <= 3 && i + count < end && !isSpace(text[i + count]) &&
                         (c != '_' || i == start || !isWordChar(text[i - 1]));
      uint32_t close = end;
      if (opens) {
        uint32_t& failedFrom = noCloserFrom[c == '_'][count];
        const uint32_t searchFrom = i + count + 1;
        if (searchFrom < failedFrom) {
          close = findCloser(text, start, searchFrom, end, c, count);
          if (close >= end) failedFrom = searchFrom;
        }
      }
      if (close < end) {
        const uint8_t added = count == 1   ? kStyleItalic
                              : count == 2 ? kStyleBold
                                           : static_cast<uint8_t>(kStyleBold | kStyleItalic);
        addText(runs, textStart, i, style);
        parseInline(text, i + count, close, style | added, depth + 1, runs);
        i = textStart = close + count;
        continue;
      }
      i += count;  // not a marker: the whole run stays text
      continue;
    }
    ++i;
  }
  addText(runs, textStart, end, style);
}

uint32_t skipSpaces(const char* text, uint32_t at, const uint32_t end) {
  while (at < end && isSpace(text[at])) ++at;
  return at;
}

bool isFenceLine(const char* text, const uint32_t lineStart, const uint32_t end) {
  const uint32_t fenceAt = skipSpaces(text, lineStart, end);
  return fenceAt - lineStart <= 3 && (startsWith(text, fenceAt, end, "```") || startsWith(text, fenceAt, end, "~~~"));
}

}  // namespace

void advanceLineState(const char* text, const uint32_t lineStart, const uint32_t lineEnd, MarkdownLineState& state) {
  if (isFenceLine(text, lineStart, lineEnd)) state.inFence = !state.inFence;
}

bool isMarkdownEscapable(const char c) {
  switch (c) {
    case '\\':
    case '*':
    case '_':
    case '[':
    case ']':
    case '(':
    case ')':
    case '<':
    case '>':
    case '#':
    case '!':
    case '`':
    case '-':
    case '+':
    case '.':
    case '~':
      return true;
    default:
      return false;
  }
}

MarkdownBlock parseMarkdownLine(const char* text, const uint32_t lineStart, const uint32_t lineEnd,
                                MarkdownLineState& state, PVector<MarkdownRun>& runs) {
  MarkdownBlock block;
  block.lineStart = lineStart;
  block.lineEnd = lineEnd;
  block.contentStart = lineStart;
  const uint32_t end = lineEnd;

  // Fenced code (``` or ~~~, up to 3 spaces in) and the lines inside it are plain text.
  const bool fence = isFenceLine(text, lineStart, end);
  if (fence || state.inFence) {
    if (fence) state.inFence = !state.inFence;
    block.kind = BlockKind::Code;
    block.firstRun = static_cast<uint32_t>(runs.size());
    addText(runs, lineStart, end, 0);
    block.runCount = static_cast<uint32_t>(runs.size()) - block.firstRun;
    return block;
  }

  const uint32_t hashes = lineStart < end && text[lineStart] == '#' ? markerRunLength(text, lineStart, end) : 0;
  uint32_t indent = 0;
  uint32_t at = lineStart;
  for (; at < end && isSpace(text[at]); ++at) indent += text[at] == '\t' ? 4 : 1;

  if (hashes >= 1 && hashes <= 6 && (lineStart + hashes == end || isSpace(text[lineStart + hashes]))) {
    block.kind = BlockKind::Heading;
    block.level = static_cast<uint8_t>(hashes);
    block.contentStart = skipSpaces(text, lineStart + hashes, end);
  } else if (at + 1 < end && (text[at] == '-' || text[at] == '*' || text[at] == '+') && text[at + 1] == ' ') {
    const uint32_t box = at + 2;
    const bool checkbox = box + 2 < end && text[box] == '[' &&
                          (text[box + 1] == ' ' || text[box + 1] == 'x' || text[box + 1] == 'X') &&
                          text[box + 2] == ']' && (box + 3 == end || text[box + 3] == ' ');
    block.level = static_cast<uint8_t>(indent / 2 > 255 ? 255 : indent / 2);
    if (checkbox) {
      block.kind = BlockKind::Checkbox;
      block.checked = text[box + 1] != ' ';
      block.checkOffset = box + 1;
      block.contentStart = box + 3 < end ? box + 4 : end;
    } else {
      block.kind = BlockKind::Bullet;
      block.contentStart = box;
    }
  } else {
    uint32_t digits = at;
    uint32_t number = 0;
    while (digits < end && digits - at < 9 && text[digits] >= '0' && text[digits] <= '9') {
      number = number * 10 + static_cast<uint32_t>(text[digits] - '0');
      ++digits;
    }
    if (digits > at && digits + 1 < end && (text[digits] == '.' || text[digits] == ')') && text[digits + 1] == ' ') {
      block.kind = BlockKind::Numbered;
      block.number = number;
      block.level = static_cast<uint8_t>(indent / 2 > 255 ? 255 : indent / 2);
      block.contentStart = digits + 2;
    }
  }

  block.firstRun = static_cast<uint32_t>(runs.size());
  parseInline(text, block.contentStart, end, 0, 0, runs);
  block.runCount = static_cast<uint32_t>(runs.size()) - block.firstRun;
  return block;
}

void parseMarkdown(const char* text, const size_t length, ParsedMarkdown& out) {
  out.blocks.clear();
  out.runs.clear();
  size_t lines = 1;
  for (size_t i = 0; i < length; ++i) lines += text[i] == '\n';
  out.blocks.reserve(lines);  // one allocation, not repeated doubling
  MarkdownLineState state;
  uint32_t lineStart = 0;
  const auto size = static_cast<uint32_t>(length);
  while (true) {
    uint32_t lineBreak = lineStart;
    while (lineBreak < size && text[lineBreak] != '\n') ++lineBreak;
    const uint32_t lineEnd = lineBreak > lineStart && text[lineBreak - 1] == '\r' ? lineBreak - 1 : lineBreak;
    out.blocks.push_back(parseMarkdownLine(text, lineStart, lineEnd, state, out.runs));
    if (lineBreak >= size) break;
    lineStart = lineBreak + 1;
  }
}

}  // namespace pim::ui
