#include "PimHighlights.h"

#include <PimStore.h>

#include <cstring>

#include "PimNoteEdit.h"
#include "PimNotebookPicker.h"

namespace pim::ui {

namespace {

// Spaces, tabs, no-break spaces and em spaces (the reader's paragraph indent).
size_t blankAt(const char* text, const size_t length, const size_t i) {
  const auto c = static_cast<uint8_t>(text[i]);
  if (c == ' ' || c == '\t' || c == '\r') return 1;
  if (c == 0xC2 && i + 1 < length && static_cast<uint8_t>(text[i + 1]) == 0xA0) return 2;
  if (c == 0xE2 && i + 2 < length && static_cast<uint8_t>(text[i + 1]) == 0x80 &&
      static_cast<uint8_t>(text[i + 2]) == 0x83) {
    return 3;
  }
  return 0;
}

// Text with the inline Markdown markers escaped, so a '*' in a book stays a
// '*' (all of them are in isMarkdownEscapable, so the viewer drops the '\\').
void appendEscaped(PString& out, const char* text, const size_t length) {
  for (size_t i = 0; i < length; ++i) {
    const char c = text[i];
    switch (c) {
      case '\\':
      case '*':
      case '_':
      case '`':
      case '<':
      case '[':
      case '!':
      case '~':
        out.push_back('\\');
        break;
      default:
        break;
    }
    out.push_back(c);
  }
}

// A quote line: also escapes what would start a heading, list or nested
// quote ("# ", "- ", "+ ", "> ", "1. ").
void appendQuoteLine(PString& out, const char* text, const size_t length) {
  size_t digits = 0;
  while (digits < length && text[digits] >= '0' && text[digits] <= '9') ++digits;
  if (digits > 0 && digits < length && (text[digits] == '.' || text[digits] == ')')) {
    out.append(text, digits);
    out.push_back('\\');
    appendEscaped(out, text + digits, length - digits);
    return;
  }
  if (length > 0 && (text[0] == '#' || text[0] == '-' || text[0] == '+' || text[0] == '>')) out.push_back('\\');
  appendEscaped(out, text, length);
}

// Book details with runs of spaces, tabs and line breaks made one space, trimmed.
PString cleanDetail(const char* text) {
  PString out;
  if (text == nullptr) return out;
  bool space = false;
  for (; *text != '\0'; ++text) {
    const char c = *text;
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      space = !out.empty();
      continue;
    }
    if (space) out.push_back(' ');
    space = false;
    out.push_back(c);
  }
  return out;
}

// The book's name: its title, or the file name without folder and extension.
PString bookName(const HighlightSource& source) {
  PString name = cleanDetail(source.book);
  if (!name.empty() || source.path == nullptr) return name;
  const char* file = std::strrchr(source.path, '/');
  file = file ? file + 1 : source.path;
  const char* dot = std::strrchr(file, '.');
  name.assign(file, dot && dot != file ? static_cast<size_t>(dot - file) : std::strlen(file));
  return cleanDetail(name.c_str());
}

// The quote's lines with their ends trimmed and empty lines left out.
template <typename Visit>
void forEachQuoteLine(const char* text, const size_t length, Visit visit) {
  size_t start = 0;
  while (start < length) {
    size_t end = start;
    while (end < length && text[end] != '\n') ++end;
    size_t first = start;
    for (size_t n; first < end && (n = blankAt(text, end, first)) > 0;) first += n;
    size_t last = end;
    while (last > first && (text[last - 1] == ' ' || text[last - 1] == '\t' || text[last - 1] == '\r')) --last;
    if (last > first) visit(text + first, last - first);
    start = end + 1;
  }
}

// The newest note for this book: titled with the book, sourced from its file.
// Hidden private notes are skipped, so they are never written to.
bool findBookNote(PimStore& store, const PString& name, const char* path, Item& out) {
  PVector<RecordId> candidates;
  store.forEachItem([&](const ItemSummary& s) {
    if (s.has(kRoleNote) && s.title == name) candidates.push_back(s.id);
  });
  bool found = false;
  int64_t newest = 0;
  for (const RecordId& id : candidates) {
    Item item;
    if (!store.getItem(id, item)) continue;
    if (item.sourceKind != static_cast<uint8_t>(SourceKind::Book) || item.sourceReference != path) continue;
    if (found && item.changed <= newest) continue;
    newest = item.changed;
    out = std::move(item);
    found = true;
  }
  return found;
}

}  // namespace

void highlightEntry(const char* quote, const size_t length, const char* chapter, PString& out) {
  out.clear();
  forEachQuoteLine(quote, length, [&](const char* line, const size_t lineLength) {
    if (!out.empty()) out.push_back('\n');
    out += "> ";
    appendQuoteLine(out, line, lineLength);
  });
  const PString name = cleanDetail(chapter);
  if (name.empty()) return;
  // A blank line first, or Markdown elsewhere reads the chapter as part of the quote.
  if (!out.empty()) out += "\n\n";
  out.push_back('*');
  appendEscaped(out, name.data(), name.size());
  out.push_back('*');
}

void bookNoteHeader(const char* book, const char* author, PString& out) {
  out.clear();
  const PString name = cleanDetail(book);
  out.push_back('*');
  appendEscaped(out, name.data(), name.size());
  out.push_back('*');
  const PString by = cleanDetail(author);
  if (by.empty()) return;
  out += " \xE2\x80\x94 ";  // em dash
  appendEscaped(out, by.data(), by.size());
}

void appendEntry(PString& body, const PString& entry) {
  while (!body.empty() && (body.back() == '\n' || body.back() == ' ')) body.pop_back();
  if (!body.empty()) body += "\n\n";
  body += entry;
}

void highlightNote(const char* quote, const size_t length, const HighlightSource& source, PString& title,
                   PString& body) {
  // The title from the first line with text, as the note editor makes it.
  PString firstLine;
  forEachQuoteLine(quote, length, [&](const char* line, const size_t lineLength) {
    if (firstLine.empty()) firstLine.assign(line, lineLength);
  });
  PString rest;
  noteFromEditor(firstLine.data(), firstLine.size(), title, rest);
  highlightEntry(quote, length, source.chapter, body);
  PString header;
  bookNoteHeader(bookName(source).c_str(), source.author, header);
  appendEntry(body, header);
}

bool sendHighlight(PimStore& store, const char* quote, const size_t length, const HighlightSource& source,
                   const bool perBook, const RecordId& notebook, RecordId* saved) {
  if (!store.writable()) return false;
  PString entry;
  highlightEntry(quote, length, source.chapter, entry);
  if (entry.compare(0, 2, "> ") != 0) return false;  // no text, only the chapter
  const PString name = bookName(source);
  const char* path = source.path ? source.path : "";
  if (perBook) {
    Item note;
    if (findBookNote(store, name, path, note)) {
      appendEntry(note.body, entry);
      if (!store.saveItem(note)) return false;
      if (saved) *saved = note.id;
      return true;
    }
  }
  Item note;
  note.roles = kRoleNote;
  note.notebook = newItemNotebook(notebook, store);
  note.sourceKind = static_cast<uint8_t>(SourceKind::Book);
  // Shown as "From the book %s": the title, and the author if known.
  note.sourceFrom = name;
  const PString author = cleanDetail(source.author);
  if (!author.empty()) {
    note.sourceFrom += " \xE2\x80\x94 ";
    note.sourceFrom += author;
  }
  note.sourceReference = path;
  if (perBook) {
    note.title = name;
    bookNoteHeader(name.c_str(), source.author, note.body);
    appendEntry(note.body, entry);
  } else {
    highlightNote(quote, length, source, note.title, note.body);
  }
  if (!store.createItem(note)) return false;
  if (saved) *saved = note.id;
  return true;
}

bool appendHighlight(Item& note, const char* quote, const size_t length, const HighlightSource& source,
                     const size_t maxBody) {
  PString entry;
  highlightEntry(quote, length, source.chapter, entry);
  if (entry.compare(0, 2, "> ") != 0) return false;  // no text, only the chapter
  const char* path = source.path ? source.path : "";
  PString body = note.body;
  if (path[0] == '\0' || note.sourceReference != path) {
    PString header;
    bookNoteHeader(bookName(source).c_str(), source.author, header);
    appendEntry(body, header);
    body += "\n\n";
    body += entry;
  } else {
    appendEntry(body, entry);
  }
  if (body.size() > maxBody) return false;
  note.body.swap(body);
  return true;
}

size_t lastHighlightStart(const PString& body) {
  // Entries are separated by blank lines; a quote's own lines are not.
  const size_t at = body.rfind("\n\n> ");
  if (at != PString::npos) return at + 2;
  return body.compare(0, 2, "> ") == 0 ? 0 : PString::npos;
}

}  // namespace pim::ui
