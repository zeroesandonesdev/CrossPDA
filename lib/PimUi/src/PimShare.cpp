#include "PimShare.h"

#include <cstring>

#include "PimClipboard.h"
#include "PimNoteEdit.h"
#include "PimStyledEdit.h"

namespace pim::ui {

namespace {

bool isContinuation(const char c) { return (static_cast<uint8_t>(c) & 0xC0) == 0x80; }
bool isBlank(const char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

// The bytes of `text` within `max`: up to the last whole word that fits, or
// whole characters of one long word.
size_t cutAtWord(const char* text, const size_t length, const size_t max) {
  if (length <= max) return length;
  size_t cut = max;
  while (cut > 0 && text[cut] != ' ') --cut;
  if (cut == 0) {
    cut = max;
    while (cut > 0 && isContinuation(text[cut])) --cut;
  }
  while (cut > 0 && text[cut - 1] == ' ') --cut;
  return cut;
}

}  // namespace

bool shareOneLine(const char* text, const size_t length, const size_t max, PString& out) {
  out.clear();
  // The plain text of each line, read past `max` a little so the cut can find a word end.
  const size_t readMax = max + 8;
  PString plain;
  StyledLine line;
  MarkdownLineState state;
  uint32_t start = 0;
  while (start < length && out.size() < readMax) {
    readStyledLine(text, length, start, state, line);
    plain.clear();
    appendPlainLine(text, line, 0, line.size(), false, plain, readMax);
    for (const char c : plain) {
      if (isBlank(c)) {
        if (!out.empty() && out.back() != ' ') out.push_back(' ');
      } else {
        out.push_back(c);
      }
      if (out.size() >= readMax) break;
    }
    if (!out.empty() && out.back() != ' ') out.push_back(' ');  // the line break
    if (line.next <= start) break;
    state = line.after;
    start = line.next;
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  out.resize(cutAtWord(out.data(), out.size(), max));
  return !out.empty();
}

bool shareNote(const char* text, const size_t length, PString& title, PString& body) {
  noteFromEditor(text, length, title, body);
  return !title.empty();
}

bool shareTitle(const char* text, const size_t length, PString& title) {
  return shareOneLine(text, length, kTypedTitleMax, title);
}

bool shareName(const char* text, const size_t length, PString& first, PString& last) {
  first.clear();
  last.clear();
  PString name;
  if (!shareOneLine(text, length, 2 * kShareNameMax + 1, name)) return false;
  const size_t space = name.rfind(' ');
  if (space == PString::npos) {
    first.assign(name.data(), cutAtWord(name.data(), name.size(), kShareNameMax));
    return true;
  }
  first.assign(name.data(), cutAtWord(name.data(), space, kShareNameMax));
  const char* rest = name.data() + space + 1;
  last.assign(rest, cutAtWord(rest, name.size() - space - 1, kShareNameMax));
  return true;
}

bool appendShared(PString& body, const char* text, size_t length, const size_t max) {
  // Without the selection's own blank ends.
  while (length > 0 && isBlank(*text)) {
    ++text;
    --length;
  }
  while (length > 0 && isBlank(text[length - 1])) --length;
  if (length == 0) return false;
  const bool crlf = body.find("\r\n") != PString::npos;
  const char* breakText = crlf ? "\r\n" : "\n";
  const bool needsBreak = !body.empty() && body.back() != '\n';
  const size_t added = (needsBreak ? std::strlen(breakText) : 0) + length;
  if (body.size() + added > max) return false;
  if (needsBreak) body.append(breakText);
  body.append(text, length);
  return true;
}

}  // namespace pim::ui
