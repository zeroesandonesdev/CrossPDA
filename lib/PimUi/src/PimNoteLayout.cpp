#include "PimNoteLayout.h"

#include <algorithm>
#include <climits>

namespace pim::ui {

namespace {

bool isSpace(const char c) { return c == ' ' || c == '\t'; }
bool isContinuation(const char c) { return (static_cast<uint8_t>(c) & 0xC0) == 0x80; }

// Bytes in the UTF-8 character starting at `p` (1 for a stray byte).
uint32_t charLength(const char* text, const uint32_t p, const uint32_t end) {
  const auto lead = static_cast<uint8_t>(text[p]);
  uint32_t n = 1;
  if (lead >= 0xF0) {
    n = 4;
  } else if (lead >= 0xE0) {
    n = 3;
  } else if (lead >= 0xC0) {
    n = 2;
  }
  return std::min(n, end - p);
}

int16_t clampWidth(const int width) { return static_cast<int16_t>(std::clamp(width, 0, int{INT16_MAX})); }

struct Segment {
  uint32_t start;
  uint32_t end;
  int width;
  uint8_t style;
  RunKind kind;
};

// Fills one block's lines, word by word.
class BlockWriter {
 public:
  BlockWriter(const char* text, const TextMeasure& measure, NoteLayout& out, PVector<Segment>& word,
              const uint32_t block, const uint32_t lineStart, const TextFont font, const int16_t indent,
              const int avail)
      : text(text), measure(measure), out(out), word(word), block(block), font(font), indent(indent), avail(avail) {
    space = measure.spaceWidth(font);
    word.clear();
    newLine(true, lineStart);
  }

  void addText(const uint32_t start, const uint32_t end, const uint8_t style) {
    uint32_t p = start;
    while (p < end) {
      if (isSpace(text[p])) {
        endWord();
        ++p;
        continue;
      }
      uint32_t q = p;
      while (q < end && !isSpace(text[q])) ++q;
      addSegment({p, q, width(style, p, q), style, RunKind::Text});
      p = q;
    }
  }

  void addLink(const MarkdownRun& run) {
    const int w = measure.placeholderWidth(font, run.style, run.kind, text + run.nameStart, run.nameEnd - run.nameStart);
    addSegment({run.nameStart, run.nameEnd, w, run.style, run.kind});
  }

  void endWord() {
    if (word.empty()) return;
    int gap = hasText ? space : 0;
    if (hasText && x + gap + wordWidth > avail) {
      newLine(false, word.front().start);
      gap = 0;
    }
    x += gap;
    if (x + wordWidth <= avail) {
      for (const Segment& s : word) place(s.start, s.end, s.width, s.style, s.kind);
    } else {
      for (const Segment& s : word) placeBroken(s);
    }
    word.clear();
    wordWidth = 0;
  }

 private:
  int width(const uint8_t style, const uint32_t start, const uint32_t end) const {
    return measure.textWidth(font, style, text + start, end - start);
  }

  void addSegment(const Segment& segment) {
    word.push_back(segment);
    wordWidth += segment.width;
  }

  void newLine(const bool first, const uint32_t source) {
    LaidLine line;
    line.block = block;
    line.source = source;
    line.firstPiece = static_cast<uint32_t>(out.pieces.size());
    line.height = clampWidth(measure.lineHeight(font));
    line.textX = indent;
    line.firstOfBlock = first;
    out.lines.push_back(line);
    x = 0;
    hasText = false;
  }

  void place(const uint32_t start, const uint32_t end, const int w, const uint8_t style, const RunKind kind) {
    LaidPiece piece;
    piece.start = start;
    piece.end = end;
    piece.x = clampWidth(indent + x);
    piece.width = clampWidth(w);
    piece.style = style;
    piece.kind = kind;
    LaidLine& line = out.lines.back();
    if (line.pieceCount == 0) line.source = start;
    out.pieces.push_back(piece);
    ++line.pieceCount;
    x += w;
    hasText = true;
  }

  // A word wider than a line: split between characters. Characters are
  // measured one at a time, then each part whole, as kerning can widen it.
  void placeBroken(const Segment& s) {
    if (s.kind != RunKind::Text) {
      if (x > 0 && x + s.width > avail) newLine(false, s.start);
      place(s.start, s.end, s.width, s.style, s.kind);
      return;
    }
    uint32_t p = s.start;
    while (p < s.end) {
      const uint32_t firstChar = p + charLength(text, p, s.end);
      uint32_t q = p;
      int used = 0;
      while (q < s.end) {
        const uint32_t n = charLength(text, q, s.end);
        const int w = measure.textWidth(font, s.style, text + q, n);
        if (x + used + w > avail && !(q == p && x == 0)) break;  // one character always fits a new line
        q += n;
        used += w;
      }
      if (q == p) {  // nothing fits after what the line holds
        newLine(false, p);
        continue;
      }
      int part = width(s.style, p, q);
      while (x + part > avail && q > firstChar) {
        do {
          --q;
        } while (q > firstChar && isContinuation(text[q]));
        part = width(s.style, p, q);
      }
      place(p, q, part, s.style, s.kind);
      p = q;
      if (p < s.end) newLine(false, p);
    }
  }

  const char* text;
  const TextMeasure& measure;
  NoteLayout& out;
  PVector<Segment>& word;
  uint32_t block;
  TextFont font;
  int16_t indent;
  int avail;
  int space = 0;
  int x = 0;  // from the indent
  bool hasText = false;
  int wordWidth = 0;
};

void layoutBlock(const char* text, const ParsedMarkdown& parsed, const NoteLayoutParams& params,
                 const TextMeasure& measure, const uint32_t b, PVector<Segment>& word, NoteLayout& out) {
  const MarkdownBlock& block = parsed.blocks[b];
  const bool listItem =
      block.kind == BlockKind::Bullet || block.kind == BlockKind::Numbered || block.kind == BlockKind::Checkbox;
  int indent = listItem ? block.level * kListIndent + kMarkerWidth : 0;
  indent = std::min(indent, params.width / 2);
  const TextFont font = blockFont(block);
  const uint8_t blockStyle = block.kind == BlockKind::Heading ? kStyleBold : 0;
  BlockWriter writer(text, measure, out, word, b, block.lineStart, font, static_cast<int16_t>(indent),
                     std::max(1, params.width - indent));
  for (uint32_t r = block.firstRun; r < block.firstRun + block.runCount; ++r) {
    const MarkdownRun& run = parsed.runs[r];
    if (run.kind == RunKind::Text) {
      writer.addText(run.start, run.end, static_cast<uint8_t>(run.style | blockStyle));
    } else {
      writer.addLink(run);
    }
  }
  writer.endWord();
  LaidLine& last = out.lines.back();
  if (block.kind == BlockKind::Paragraph && block.runCount == 0) last.height = static_cast<int16_t>(last.height / 2);
}

// Gives pages to the lines laid out so far. A line waits for the one after
// it until the body ends, so a heading can move with it.
void paginate(const ParsedMarkdown& parsed, const NoteLayoutParams& params, NoteLayout& out) {
  const uint32_t count = static_cast<uint32_t>(out.lines.size());
  for (uint32_t& i = out.nextLine; i < count; ++i) {
    LaidLine& line = out.lines[i];
    const bool last = i + 1 == count;
    if (last && !out.complete) return;
    const MarkdownBlock& block = parsed.blocks[line.block];
    // A heading starts a new page rather than end one alone.
    const bool heading = block.kind == BlockKind::Heading && !last;
    const int needed = line.height + (heading ? out.lines[i + 1].height : 0);
    const bool box = line.firstOfBlock && block.kind == BlockKind::Checkbox;
    const bool full = out.pageY + needed > params.pageHeight ||
                      (box && params.maxBoxesPerPage > 0 && out.pageBoxes >= params.maxBoxesPerPage);
    if (full && i != out.pageStarts.back()) {
      out.pageStarts.push_back(i);
      out.pageY = 0;
      out.pageBoxes = 0;
    }
    line.y = static_cast<int16_t>(std::min(out.pageY, int{INT16_MAX}));
    out.pageY += line.height;
    if (box) ++out.pageBoxes;
  }
}

}  // namespace

TextFont blockFont(const MarkdownBlock& block) {
  if (block.kind != BlockKind::Heading) return TextFont::Body;
  if (block.level <= 1) return TextFont::Heading1;
  return block.level == 2 ? TextFont::Heading2 : TextFont::Heading3;
}

void resetNoteLayout(NoteLayout& layout) {
  layout.lines.clear();
  layout.pieces.clear();
  layout.pageStarts.clear();
  layout.complete = false;
  layout.nextBlock = 0;
  layout.nextLine = 0;
  layout.pageY = 0;
  layout.pageBoxes = 0;
}

void layoutNoteUntil(const char* text, const ParsedMarkdown& parsed, const NoteLayoutParams& params,
                     const TextMeasure& measure, const uint32_t page, NoteLayout& out) {
  if (out.pageStarts.empty()) {
    out.pageStarts.push_back(0);
    out.pageY = params.firstPageTop;
  }
  PVector<Segment> word;
  const uint32_t blocks = static_cast<uint32_t>(parsed.blocks.size());
  while (!out.complete && out.pageStarts.size() <= static_cast<size_t>(page) + 1) {
    if (out.nextBlock < blocks) layoutBlock(text, parsed, params, measure, out.nextBlock++, word, out);
    if (out.nextBlock >= blocks) out.complete = true;
    paginate(parsed, params, out);
  }
}

void layoutNote(const char* text, const ParsedMarkdown& parsed, const NoteLayoutParams& params,
                const TextMeasure& measure, NoteLayout& layout) {
  resetNoteLayout(layout);
  layoutNoteUntil(text, parsed, params, measure, UINT32_MAX - 1, layout);
}

uint32_t notePageOf(const NoteLayout& layout, const uint32_t offset) {
  uint32_t page = 0;
  for (uint32_t p = 1; p < layout.pageStarts.size(); ++p) {
    if (layout.lines[layout.pageStarts[p]].source > offset) break;
    page = p;
  }
  return page;
}

uint32_t noteSourceAtX(const char* text, const ParsedMarkdown& parsed, const NoteLayout& layout, const uint32_t index,
                       const int x, const TextMeasure& measure) {
  const LaidLine& line = layout.lines[index];
  if (line.pieceCount == 0) return line.source;
  const TextFont font = blockFont(parsed.blocks[line.block]);
  const uint32_t last = line.firstPiece + line.pieceCount - 1;
  for (uint32_t i = line.firstPiece; i <= last; ++i) {
    const LaidPiece& p = layout.pieces[i];
    if (x < p.x) {  // in the gap before it: the nearer side
      if (i == line.firstPiece) return p.start;
      const LaidPiece& before = layout.pieces[i - 1];
      return x - (before.x + before.width) < p.x - x ? before.end : p.start;
    }
    if (x >= p.x + p.width) continue;
    if (p.kind != RunKind::Text) return x - p.x < p.width / 2 ? p.start : p.end;
    // Character by character, to the nearer edge.
    uint32_t q = p.start;
    int left = 0;
    while (q < p.end) {
      const uint32_t next = q + charLength(text, q, p.end);
      const int right = measure.textWidth(font, p.style, text + p.start, next - p.start);
      if (x - p.x < right) return (x - p.x) - left < right - (x - p.x) ? q : next;
      left = right;
      q = next;
    }
    return p.end;
  }
  return layout.pieces[last].end;
}

bool toggleCheckbox(PString& body, const uint32_t checkOffset) {
  if (checkOffset == 0 || checkOffset + 1 >= body.size()) return false;
  if (body[checkOffset - 1] != '[' || body[checkOffset + 1] != ']') return false;
  char& box = body[checkOffset];
  if (box == ' ') {
    box = 'x';
  } else if (box == 'x' || box == 'X') {
    box = ' ';
  } else {
    return false;
  }
  return true;
}

}  // namespace pim::ui
