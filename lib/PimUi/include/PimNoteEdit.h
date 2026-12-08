#pragma once

// Plain-text note editing with CrossPoint's keyboard in its line-break mode,
// until the formatted editor (design D11, task 7.2) replaces it. A body up to
// kBodyEditMax is edited whole; a longer one is changed by adding lines.
#include <PimItem.h>

#include <cstddef>

namespace pim::ui {

// Longest title made from typed text; longer text also becomes the body.
constexpr size_t kTypedTitleMax = 60;
// Longest text typed at once for a new note or an added line.
constexpr size_t kTypedTextMax = 300;
// Longest body edited whole in the keyboard. The keyboard re-wraps its text on
// every key, so this bounds the work per key as well as the copy it holds.
constexpr size_t kBodyEditMax = 2000;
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
