#include "PimClipboard.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "PimMarkdown.h"
#include "PimSettings.h"
#include "PimWords.h"

namespace pim::ui {

bool appendCut(PString& out, const char* text, size_t length, const size_t max) {
  const size_t room = out.size() < max ? max - out.size() : 0;
  const bool fits = length <= room;
  if (!fits) length = utf8Cut(text, length, room);
  out.append(text, length);
  return fits;
}

namespace {

bool appendString(PString& out, const char* text, const size_t max) {
  return appendCut(out, text, std::strlen(text), max);
}

void trimTrailingLines(PString& out) {
  while (!out.empty() && out.back() == '\n') out.pop_back();
}

}  // namespace

bool appendPlainLine(const char* body, const StyledLine& line, const uint32_t from, uint32_t to,
                     const bool withMarker, PString& out, const size_t max) {
  if (withMarker) {
    char marker[24] = "";
    const int indent = 2 * line.block.level;
    switch (line.block.kind) {
      case BlockKind::Bullet:
        snprintf(marker, sizeof(marker), "%*s- ", indent, "");
        break;
      case BlockKind::Numbered:
        snprintf(marker, sizeof(marker), "%*s%u. ", indent, "", static_cast<unsigned>(line.block.number));
        break;
      case BlockKind::Checkbox:
        snprintf(marker, sizeof(marker), "%*s[%c] ", indent, "", line.block.checked ? 'x' : ' ');
        break;
      default:
        break;
    }
    if (!appendString(out, marker, max)) return false;
  }
  to = std::min(to, line.size());
  uint32_t col = std::min(from, to);
  while (col < to) {
    if (line.flags[col] & kCharLink) {  // an image or attachment: its name
      const StyledPiece* piece = nullptr;
      for (const StyledPiece& p : line.pieces) {
        if (col >= p.visStart && col < p.visEnd) piece = &p;
      }
      if (!piece) return true;
      if (!appendCut(out, body + piece->nameStart, piece->nameEnd - piece->nameStart, max)) return false;
      col = piece->visEnd;
      continue;
    }
    uint32_t stop = col;
    while (stop < to && !(line.flags[stop] & kCharLink)) ++stop;
    if (!appendCut(out, line.text.data() + col, stop - col, max)) return false;
    col = stop;
  }
  return true;
}

void appendPlainText(const char* body, const size_t length, PString& out, const size_t max) {
  MarkdownLineState state;
  StyledLine line;
  uint32_t start = 0;
  while (true) {
    readStyledLine(body, length, start, state, line);
    if (!appendPlainLine(body, line, 0, line.size(), true, out, max)) return;
    const bool lineBreak = line.next > start && body[line.next - 1] == '\n';
    if (!lineBreak || !appendString(out, "\n", max)) return;
    state = line.after;
    start = line.next;
  }
}

void itemCopyText(const PString& title, const PString& body, PString& out) {
  out.clear();
  appendCut(out, title.data(), title.size(), kClipboardMax);
  PString plain;
  appendPlainText(body.data(), body.size(), plain);
  trimTrailingLines(plain);
  if (plain.empty()) return;
  appendString(out, "\n\n", kClipboardMax);
  appendCut(out, plain.data(), plain.size(), kClipboardMax);
}

void contactCopyText(const PString& name, const PString& subtitle, const PVector<ContactLine>& lines,
                     const char* const* labels, const PString& notes, PString& out) {
  out.clear();
  appendCut(out, name.data(), name.size(), kClipboardMax);
  if (!subtitle.empty()) {
    appendString(out, "\n", kClipboardMax);
    appendCut(out, subtitle.data(), subtitle.size(), kClipboardMax);
  }
  for (size_t i = 0; i < lines.size(); ++i) {
    appendString(out, "\n", kClipboardMax);
    if (!lines[i].continued && labels[i] && labels[i][0]) {
      appendString(out, labels[i], kClipboardMax);
      appendString(out, ": ", kClipboardMax);
    }
    appendCut(out, lines[i].text.data(), lines[i].text.size(), kClipboardMax);
  }
  PString plain;
  appendPlainText(notes.data(), notes.size(), plain);
  trimTrailingLines(plain);
  if (plain.empty()) return;
  appendString(out, "\n\n", kClipboardMax);
  appendCut(out, plain.data(), plain.size(), kClipboardMax);
}

bool pasteSingleLine(std::string& text, size_t& cursor, const char* clip, const size_t length,
                     const size_t maxLength) {
  const size_t max = maxLength != 0 ? maxLength : kClipboardMax;
  if (cursor > text.size() || text.size() >= max) return false;
  const size_t room = max - text.size();
  // Cleaned up to a few bytes past the room, enough to cut between characters.
  std::string line;
  line.reserve(std::min(length, room + 4));
  size_t i = 0;
  for (; i < length && line.size() < room + 4; ++i) {
    const auto c = static_cast<unsigned char>(clip[i]);
    if (c == '\r' && i + 1 < length && clip[i + 1] == '\n') continue;  // CR LF: the LF makes the space
    if (c == '\r' || c == '\n' || c == '\t') {
      line.push_back(' ');
    } else if (c >= 0x20 && c != 0x7F) {
      line.push_back(static_cast<char>(c));
    }
  }
  // A clip ending in a line break leaves no trailing space.
  if (i == length) {
    while (!line.empty() && line.back() == ' ' && (clip[length - 1] == '\n' || clip[length - 1] == '\r')) line.pop_back();
  }
  const size_t kept = utf8Cut(line.data(), line.size(), room);
  if (kept == 0) return false;
  text.insert(cursor, line.data(), kept);
  cursor += kept;
  return true;
}

void keepAllowed(const char* clip, const size_t length, const char* allowed, PString& out) {
  out.clear();
  for (size_t i = 0; i < length; ++i) {
    if (clip[i] != '\0' && std::strchr(allowed, clip[i]) != nullptr) out.push_back(clip[i]);
  }
}

bool wordAt(const char* text, const size_t length, size_t pos, size_t& start, size_t& end) {
  pos = std::min(pos, length);
  // An apostrophe counts only between word characters ("don't").
  const auto inWord = [&](const size_t i) {
    if (isWordChar(text[i])) return true;
    return text[i] == '\'' && i > 0 && i + 1 < length && isWordChar(text[i - 1]) && isWordChar(text[i + 1]);
  };
  if (!(pos < length && inWord(pos)) && !(pos > 0 && inWord(pos - 1))) return false;
  start = pos;
  while (start > 0 && inWord(start - 1)) --start;
  end = pos;
  while (end < length && inWord(end)) ++end;
  return start < end;
}

bool lookupQuery(const char* text, const size_t length, std::string& out) {
  out.clear();
  // Kept at the ends: word characters only, so quotes, stops and brackets go.
  size_t from = 0;
  while (from < length && !isWordChar(text[from])) ++from;
  size_t to = length;
  while (to > from && !isWordChar(text[to - 1])) --to;
  for (size_t i = from; i < to && out.size() < kLookupMax + 4; ++i) {
    const auto c = static_cast<unsigned char>(text[i]);
    if (c == '\r' || c == '\n' || c == '\t') {
      if (!out.empty() && out.back() != ' ') out.push_back(' ');
    } else if (c >= 0x20 && c != 0x7F) {
      out.push_back(static_cast<char>(c));
    }
  }
  out.resize(utf8Cut(out.data(), out.size(), kLookupMax));
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return !out.empty();
}

}  // namespace pim::ui
