#pragma once

// Note titles and new notes from the note editor (design D11, task 7.2).
#include <PimItem.h>
#include <PimStore.h>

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

// The note screen's save (hub-desktop-redesign 11.2). A background sync may
// change the note while its editor is open: then the typed text must not
// replace what came from the other copy.
enum class NoteSave : uint8_t {
  Saved,     // the typed title and body replaced the note's
  KeptBoth,  // the note changed meanwhile: the typed text is a new note beside it
  Gone,      // the note was deleted or trashed meanwhile: the typed text is a new note
  Empty,     // nothing typed and the note changed or went: nothing saved
  Failed,    // a write failed (PimStore::lastError())
};
// What the editor opened with: the note's text, and its private mark and
// notebook for a note that is purged meanwhile.
struct NoteOpened {
  PString title;
  PString body;
  bool isPrivate = false;
  RecordId notebook{};
};
// Saves `text` (noteFromScreen's form) to note `id` if its stored title and
// body are still the opened ones; an emptied note is then saved empty.
// Otherwise the typed text goes to a new plain note with the stored (even
// trashed) note's notebook and private mark, or the opened ones if it is
// purged. `saved` gets the note as written (the new one for KeptBoth and
// Gone).
NoteSave saveNoteEdit(PimStore& store, const RecordId& id, const NoteOpened& opened, const char* text, size_t length,
                      Item& saved);

}  // namespace pim::ui
