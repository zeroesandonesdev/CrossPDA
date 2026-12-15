#pragma once

// Copy and paste (design D38, spec pim-text-entry "Copy and paste"): the
// clipboard's size, and the plain text that Copy puts on it.
#include <PimItem.h>

#include <cstddef>
#include <string>

#include "PimContacts.h"
#include "PimStyledEdit.h"

namespace pim::ui {

// The clipboard holds at most this much; longer text is cut between characters.
constexpr size_t kClipboardMax = 64 * 1024;

// Appends `text` to `out`, cut between characters so `out` stays within
// `max` bytes. False if it didn't all fit.
bool appendCut(PString& out, const char* text, size_t length, size_t max);

// Plain text, as the viewer shows it: markers hidden, images and attachments
// as their names, code as written. Appends `line`'s visible bytes [from, to)
// to `out`, after its list marker ("- ", "1. ", "[ ] " or "[x] ", indented two
// spaces a level) if `withMarker`. `body` is what `line` was read from. Stops
// at `max` bytes in all, cut between characters; false once `out` is full.
bool appendPlainLine(const char* body, const StyledLine& line, uint32_t from, uint32_t to, bool withMarker,
                     PString& out, size_t max);

// A whole Markdown body as plain text, each line as appendPlainLine() with
// its marker.
void appendPlainText(const char* body, size_t length, PString& out, size_t max = kClipboardMax);

// "Copy text" for a note, task or event: the title, a blank line, then the
// body as plain text; the title alone if the body is empty.
void itemCopyText(const PString& title, const PString& body, PString& out);

// "Copy text" for a contact: the name, then the subtitle, then a line per
// field as "Label: text" (a continued address line has no label), then the
// notes after a blank line. `labels` has one label per line.
void contactCopyText(const PString& name, const PString& subtitle, const PVector<ContactLine>& lines,
                     const char* const* labels, const PString& notes, PString& out);

// Paste into a one-line field: inserts `clip` into `text` at `cursor` and
// moves `cursor` past it. Line breaks and tabs become spaces (CR LF one
// space), other control characters are dropped, and the paste is cut between
// characters so `text` stays within `maxLength` bytes (0: no field limit,
// only the clipboard's size). A trailing line break adds no space. False if
// nothing went in.
bool pasteSingleLine(std::string& text, size_t& cursor, const char* clip, size_t length, size_t maxLength);

// The bytes of `clip` found in `allowed` (ASCII), in order, for a field
// whose keys type only those: a phone number's digits, "+" and space.
void keepAllowed(const char* clip, size_t length, const char* allowed, PString& out);

// The word at or just before `pos` in one-line `text` (letters, digits, UTF-8
// and an apostrophe inside a word): [start, end). False if there is none.
bool wordAt(const char* text, size_t length, size_t pos, size_t& start, size_t& end);

// Look Up's query from selected text (design D39): spaces and punctuation
// trimmed from both ends, line breaks and tabs as spaces, cut between
// characters at kLookupMax bytes. False if nothing is left.
constexpr size_t kLookupMax = 64;
bool lookupQuery(const char* text, size_t length, std::string& out);

}  // namespace pim::ui
