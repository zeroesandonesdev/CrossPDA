#pragma once

// Plain-text note editing with CrossPoint's one-field keyboard, until the
// formatted editor (design D11, task 7.2) replaces it. The keyboard has no
// line break key, so a body is changed by adding lines to it, and only a
// short one-line body is edited in place.
#include <PimItem.h>

#include <cstddef>

namespace pim::ui {

// Longest title made from typed text; longer text also becomes the body.
constexpr size_t kTypedTitleMax = 60;
// Longest text typed at once, and longest body edited in the keyboard: the
// keyboard's field does not scroll, and this fits above the keys.
constexpr size_t kTypedTextMax = 300;
// Longest title typed in Edit > Title.
constexpr size_t kTitleEditMax = 120;

// A new note from typed text: short text is the title alone; longer text
// keeps it all as the body, with a title cut at a word.
void noteFromTyping(const char* text, size_t length, PString& title, PString& body);
// A title typed in Edit > Title, trimmed; false (and `title` unchanged) if
// nothing is left, so a note keeps its title.
bool titleFromTyping(const char* text, size_t length, PString& title);
// Adds `line` as a new line at the end of `body`.
void appendLine(PString& body, const char* line, size_t length);
// Whether the keyboard can show and edit this body without losing anything.
bool bodyEditableInKeyboard(const PString& body);

}  // namespace pim::ui
