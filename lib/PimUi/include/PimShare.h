#pragma once

// Share (design D39, D40; spec pim-text-entry "Share"): the text rules for
// a new item made from shared text, and for adding the text to an item.
#include <PimItem.h>

#include <cstddef>

namespace pim::ui {

// The longest new contact name part made from shared text.
constexpr size_t kShareNameMax = 60;

// Shared text as one line of plain text: Markdown markers hidden, the lines
// joined with single spaces, runs of spaces and tabs as one. Cut at a word
// to at most `max` bytes (a single long word between characters). False if
// nothing is left.
bool shareOneLine(const char* text, size_t length, size_t max, PString& out);

// New note: its first line with text is the title, the rest the body, as a
// note typed in the editor (noteFromEditor). False if there is no text.
bool shareNote(const char* text, size_t length, PString& title, PString& body);

// New task or event: the text as one line, cut to kTypedTitleMax at a word.
bool shareTitle(const char* text, size_t length, PString& title);

// New contact: the text as one line; its last word is the last name and the
// rest the first name ("Sam Jones"; "Sam" alone is a first name). Each is
// cut to kShareNameMax. False if there is no text.
bool shareName(const char* text, size_t length, PString& first, PString& last);

// Add to: the text on a new line at the end of `body` (a note's body, or a
// task's, event's or contact's notes), with CR LF if the body uses it. False
// (and `body` unchanged) if there is no text or the body would pass `max` bytes.
bool appendShared(PString& body, const char* text, size_t length, size_t max);

}  // namespace pim::ui
