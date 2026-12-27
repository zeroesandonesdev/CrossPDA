#include "PimNoteEdit.h"

#include <cstring>

#include "PimStyledEdit.h"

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

// The bytes of `text` that make a title of at most kTypedTitleMax: the
// last whole word, or whole characters of one long word.
size_t titleCut(const char* text, const size_t length) {
  if (length <= kTypedTitleMax) return length;
  size_t cut = kTypedTitleMax;
  while (cut > 0 && text[cut] != ' ') --cut;
  if (cut == 0) {
    cut = kTypedTitleMax;
    while (cut > 0 && isContinuation(text[cut])) --cut;
  }
  while (cut > 0 && text[cut - 1] == ' ') --cut;
  return cut;
}

}  // namespace

void noteFromEditor(const char* text, const size_t length, PString& title, PString& body) {
  title.clear();
  body.clear();
  StyledLine line;
  MarkdownLineState state;
  uint32_t start = 0;
  bool inCode = false;  // a title from code keeps the whole text, so the block stays closed
  while (start < length) {
    readStyledLine(text, length, start, state, line);
    const char* shown = line.text.data();
    size_t shownLength = line.size();
    trim(shown, shownLength);
    inCode = inCode || line.isCode();
    const bool fence =
        line.isCode() && shownLength >= 3 && (std::strncmp(shown, "```", 3) == 0 || std::strncmp(shown, "~~~", 3) == 0);
    if (shownLength > 0 && !fence) {
      const size_t cut = titleCut(shown, shownLength);
      title.assign(shown, cut);
      if (cut < shownLength || inCode) {
        body.assign(text, length);
      } else if (line.next < length) {
        body.assign(text + line.next, length - line.next);
      }
      return;
    }
    if (line.next <= start) break;
    state = line.after;
    start = line.next;
  }
}

bool noteFromScreen(const char* text, const size_t length, PString& title, PString& body) {
  const char* newline = static_cast<const char*>(std::memchr(text, '\n', length));
  size_t titleLength = newline ? static_cast<size_t>(newline - text) : length;
  const char* titleText = text;
  trim(titleText, titleLength);
  title.assign(titleText, titleLength);
  body.clear();
  if (newline) body.assign(newline + 1, length - static_cast<size_t>(newline + 1 - text));
  bool bodyHasText = false;
  for (const char c : body) {
    if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
      bodyHasText = true;
      break;
    }
  }
  return !title.empty() || bodyHasText;
}

FieldSave typedFieldSave(const PString& stored, const PString& opened, const PString& typed) {
  if (stored == typed) return FieldSave::Same;
  return stored == opened ? FieldSave::Write : FieldSave::ChangedElsewhere;
}

bool titleFromTyping(const char* text, size_t length, PString& title) {
  trim(text, length);
  if (length == 0) return false;
  title.assign(text, length);
  return true;
}

NoteSave saveNoteEdit(PimStore& store, const RecordId& id, const NoteOpened& opened, const char* text,
                      const size_t length, Item& saved) {
  PString title;
  PString body;
  const bool hasText = noteFromScreen(text, length, title, body);
  Item stored;
  const bool exists = store.getItem(id, stored);
  const bool live = exists && !stored.trashedAt;
  if (live && stored.title == opened.title && stored.body == opened.body) {
    // As before 11.2: an emptied note is saved empty.
    stored.title = std::move(title);
    stored.body = std::move(body);
    if (!store.saveItem(stored)) return NoteSave::Failed;
    saved = std::move(stored);
    return NoteSave::Saved;
  }
  if (!hasText) return NoteSave::Empty;  // nothing typed to keep beside it
  // A plain note in the same notebook, with the same private mark: no task,
  // event or contact fields, dates or alarms are copied.
  Item copy;
  copy.roles = kRoleNote;
  copy.isPrivate = exists ? stored.isPrivate : opened.isPrivate;
  copy.notebook = exists ? stored.notebook : opened.notebook;
  copy.title = std::move(title);
  copy.body = std::move(body);
  if (!store.createItem(copy, exists ? &stored : nullptr)) return NoteSave::Failed;
  saved = std::move(copy);
  return live ? NoteSave::KeptBoth : NoteSave::Gone;
}

}  // namespace pim::ui
