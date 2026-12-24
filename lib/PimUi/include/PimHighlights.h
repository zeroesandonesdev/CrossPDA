#pragma once

// Highlights sent from the reader to Notes (spec reader-to-notes, design D18).
#include <PimItem.h>

#include <cstddef>

namespace pim {
class PimStore;
}

namespace pim::ui {

// Where a highlight came from. `path` is the book file: the notes' source
// reference. Runs of spaces and line breaks in the details become one space;
// a book without a title is named by its file name, without folder or extension.
struct HighlightSource {
  const char* path = "";
  const char* book = "";
  const char* author = "";
  const char* chapter = "";
};

// One highlight in a note: each line of the quote as "> line" (Markdown
// markers escaped), then a blank line and the chapter in italics (none if
// the chapter is empty).
void highlightEntry(const char* quote, size_t length, const char* chapter, PString& out);
// The first line of a book's note: "*Book* — Author" (the author left out if unknown).
void bookNoteHeader(const char* book, const char* author, PString& out);
// Adds an entry at the end of a body, after a blank line.
void appendEntry(PString& body, const PString& entry);
// A note for one highlight: the title from the quote's first words, the body
// the entry and then the header line naming the book.
void highlightNote(const char* quote, size_t length, const HighlightSource& source, PString& title, PString& body);

// Writes a highlight to the store: appended to the book's note when
// `perBook` and one is found (a note titled with the book whose source is
// this book file), else in a new note in `notebook` (zero or missing: the
// default notebook). A hidden private note is never written to: a new one is
// made. New notes have source kind Book, from "Title — Author" (shown as
// "From the book %s") and the book file as their reference.
// Returns false if nothing could be saved. `saved`, if given, is set to the
// note written.
bool sendHighlight(PimStore& store, const char* quote, size_t length, const HighlightSource& source, bool perBook,
                   const RecordId& notebook, RecordId* saved = nullptr);
// Share, Note, Add to from a book: appends the entry to `note`'s body, after
// the line naming the book unless `note` is this book's (its source
// reference is the book file). False if there is no text or the body would
// pass `maxBody` bytes; the body is then unchanged.
bool appendHighlight(Item& note, const char* quote, size_t length, const HighlightSource& source, size_t maxBody);
// Where the body's last entry's quote starts (its first "> " line), so the
// editor can show it; PString::npos if the body has none.
size_t lastHighlightStart(const PString& body);

}  // namespace pim::ui
