#pragma once

// The word strip of an email field (spec pim-text-entry "Email addresses are
// suggested piece by piece"): "@" after the first part, nothing just after
// "@", then endings such as ".co.uk", ".com" and ".mail" once a "." follows
// the "@", narrowed by what is typed after that "." (either case). A fixed
// list, most common first; no heap.
#include <cstddef>

namespace pim::ui {

// Suggestions for `text`, the address before the caret: up to `max` of them
// in `out` (pointers to fixed text). `from` is where an accepted suggestion
// goes: the text from there to the caret is replaced by it. Returns the
// count.
size_t suggestEmail(const char* text, size_t length, const char** out, size_t max, size_t& from);

}  // namespace pim::ui
