#include "PimNoteEdit.h"

namespace pim::ui {

namespace {

bool isContinuation(const char c) { return (static_cast<uint8_t>(c) & 0xC0) == 0x80; }

// Trims spaces from both ends.
void trim(const char*& text, size_t& length) {
  while (length > 0 && (*text == ' ' || *text == '\t')) {
    ++text;
    --length;
  }
  while (length > 0 && (text[length - 1] == ' ' || text[length - 1] == '\t')) --length;
}

}  // namespace

void noteFromTyping(const char* text, size_t length, PString& title, PString& body) {
  trim(text, length);
  title.clear();
  body.clear();
  if (length <= kTypedTitleMax) {
    title.assign(text, length);
    return;
  }
  body.assign(text, length);
  size_t cut = kTypedTitleMax;
  while (cut > 0 && text[cut] != ' ') --cut;  // the last whole word
  if (cut == 0) {                             // one long word: cut between characters
    cut = kTypedTitleMax;
    while (cut > 0 && isContinuation(text[cut])) --cut;
  }
  while (cut > 0 && text[cut - 1] == ' ') --cut;
  title.assign(text, cut);
}

bool titleFromTyping(const char* text, size_t length, PString& title) {
  trim(text, length);
  if (length == 0) return false;
  title.assign(text, length);
  return true;
}

void appendLine(PString& body, const char* line, size_t length) {
  trim(line, length);
  if (length == 0) return;
  if (!body.empty() && body.back() != '\n') body.push_back('\n');
  body.append(line, length);
}

bool bodyEditableInKeyboard(const PString& body) {
  // The keyboard shows a carriage return as a glyph; only LF line breaks are kept intact.
  return body.size() <= kBodyEditMax && body.find('\r') == PString::npos;
}

}  // namespace pim::ui
