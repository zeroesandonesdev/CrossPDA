#pragma once

#if CROSSPDA_PIM

#include <string>

// The reader's Send to Notes (spec reader-to-notes, design D18): writes the
// highlight as the organiser's settings say, without leaving the page.
namespace pim_reader {

// False if the store is closed or read-only, or the note could not be saved.
bool sendHighlight(const std::string& path, const std::string& book, const std::string& author,
                   const std::string& chapter, const std::string& text);

// Puts the selected text on the clipboard (design D38), cut to its limit.
void copyHighlight(const std::string& text);

}  // namespace pim_reader

#endif  // CROSSPDA_PIM
