#pragma once

// Note titles and new notes from the note editor (design D11, task 7.2).
#include <PimItem.h>

#include <cstddef>

namespace pim::ui {

// Longest title made from a new note's first line; a longer line is cut at a word.
constexpr size_t kTypedTitleMax = 60;
// Longest title typed in Edit > Title.
constexpr size_t kTitleEditMax = 120;

// A new note from the editor: the first line
// with text gives the title, as it shows (no Markdown markers), cut at a
// word if longer than kTypedTitleMax. The lines after it are the body; if
// the title was cut, the body keeps the whole text. Nothing typed gives an
// empty title.
void noteFromEditor(const char* text, size_t length, PString& title, PString& body);
// The note screen's result (design D42): the title, a newline, then the
// body. The title is trimmed; the body is kept as typed. False if neither
// has any text, so no note is made.
bool noteFromScreen(const char* text, size_t length, PString& title, PString& body);
// A title typed in Edit > Title, trimmed; false (and `title` unchanged) if
// nothing is left, so a note keeps its title.
bool titleFromTyping(const char* text, size_t length, PString& title);

}  // namespace pim::ui
