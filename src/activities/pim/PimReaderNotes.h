#pragma once

#if CROSSPDA_PIM

#include <memory>
#include <string>

class Activity;
class GfxRenderer;
class MappedInputManager;

// The book's selection popup on organiser builds (spec pim-books, design
// D18, D40): Highlights to Notebook, Copy and Share, without leaving the page.
namespace pim_reader {

// Highlights to Notebook is on: each highlight also goes to a note.
bool highlightsToNotebook();

// False if the store is closed or read-only, or the note could not be saved.
bool sendHighlight(const std::string& path, const std::string& book, const std::string& author,
                   const std::string& chapter, const std::string& text);

// Puts the selected text on the clipboard (design D38), cut to its limit.
void copyHighlight(const std::string& text);

// Share for the selected text, to open over the book; null if the store is
// closed or memory is short.
// The book's details name it in a note made from the text.
std::unique_ptr<Activity> makeShare(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& text,
                                    const std::string& path, const std::string& book, const std::string& author,
                                    const std::string& chapter);

}  // namespace pim_reader

#endif  // CROSSPDA_PIM
