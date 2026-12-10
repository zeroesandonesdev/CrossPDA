#pragma once

// Editing a Markdown body with its markers hidden (design D10, spec
// pim-text-entry "Bodies are formatted while editing"). The styled editor
// shows each line's visible text and edits it through these functions,
// which change the Markdown so the line shows exactly what was asked:
// - Plain typing changes only the typed bytes.
// - When an edit must move or add markers (such as a new style, typing or
//   deleting at a run's edge, or splitting a run), that one line's markers
//   are written again in one form (**bold**, *italic*, <u>underline</u>).
//   The visible text is unchanged, and links and existing backslashes are
//   kept byte for byte; a backslash may be added before a Markdown
//   character if the line can't be written otherwise.
// - Typed Markdown characters show as typed: a backslash is stored before
//   typed characters when they would otherwise format.
// Every edit is checked by parsing the new line. An edit that can't be
// shown as asked changes nothing and returns false.
#include <PimItem.h>

#include <cstddef>
#include <cstdint>

#include "PimMarkdown.h"

namespace pim::ui {

// Flags per visible byte.
constexpr uint8_t kCharEscaped = 1;  // shown after a hidden backslash
constexpr uint8_t kCharLink = 2;     // part of an image or attachment link

// A run as the editor shows it: visible bytes [visStart, visEnd) from
// source bytes [srcStart, srcEnd). An Image or Attachment shows its whole
// link source, which the editor draws as a placeholder; the caret never
// stops inside it.
struct StyledPiece {
  uint32_t visStart = 0;
  uint32_t visEnd = 0;
  uint32_t srcStart = 0;
  uint32_t srcEnd = 0;
  uint32_t nameStart = 0;  // Image and Attachment: the source of the name to show
  uint32_t nameEnd = 0;
  uint8_t style = 0;
  RunKind kind = RunKind::Text;
};

// One line of a body as the editor shows it. Columns are byte offsets into
// `text`. Code lines show their source as it is. It takes about 3 bytes per
// visible byte, so read it for the line being edited, not for every line.
struct StyledLine {
  MarkdownBlock block;  // the line's source offsets, kind and marker
  MarkdownLineState before;
  MarkdownLineState after;  // passed to the next line
  uint32_t next = 0;        // start of the next line; the body's length after the last
  PString text;
  PVector<uint8_t> styles;  // per byte of `text`
  PVector<uint8_t> flags;   // per byte of `text`: kChar bits
  PVector<StyledPiece> pieces;

  uint32_t size() const { return static_cast<uint32_t>(text.size()); }
  bool isCode() const { return block.kind == BlockKind::Code; }
};

// Reads the line starting at `lineStart`, as parsed with `before`.
void readStyledLine(const char* body, size_t length, uint32_t lineStart, const MarkdownLineState& before,
                    StyledLine& out);

// The source an edit changed: [start, start + removed) became `added` bytes.
struct BodyChange {
  uint32_t start = 0;
  uint32_t removed = 0;
  uint32_t added = 0;
  // A fence was opened or closed, so the lines below show differently and
  // must be read again.
  bool belowChanged = false;
};

// The style typed text takes at `col`: the byte before's, or at the line's
// start the byte after's.
uint8_t styleAt(const StyledLine& line, uint32_t col);
// The word the caret is inside (word bytes on both sides of `col`), as
// [start, end). False at a word's edge or between words; with `touching`, a
// word ending or starting at `col` counts too.
bool wordAround(const StyledLine& line, uint32_t col, uint32_t& start, uint32_t& end, bool touching = false);
// Whether every byte in [start, end) that shows `bit` has it; false if none
// does. Spaces show underline but not bold or italic.
bool allHaveStyle(const StyledLine& line, uint32_t start, uint32_t end, uint8_t bit);
// Caret steps, passing a link in one step.
uint32_t nextCaret(const StyledLine& line, uint32_t col);
uint32_t previousCaret(const StyledLine& line, uint32_t col);

// The edits. Each line passed must have been read from `body` as it is now.
// Each returns false, changing nothing, if the edit can't be shown as asked
// or PSRAM is short.
// Typed `text` in `style` at `col`; no line breaks.
bool insertText(PString& body, const StyledLine& line, uint32_t col, const char* text, size_t length, uint8_t style,
                BodyChange& change);
// Deletes from (`from`, fromCol) to (`to`, toCol); `to` may be a later line,
// whose rest then joins `from` in its kind. Deleting fence text is allowed,
// so check `change.belowChanged`.
bool deleteText(PString& body, const StyledLine& from, uint32_t fromCol, const StyledLine& to, uint32_t toCol,
                BodyChange& change);
// Breaks the line at `col`; the new line starts with `newPrefix` (a list
// marker, or "").
bool splitLine(PString& body, const StyledLine& line, uint32_t col, const char* newPrefix, BodyChange& change);
// Adds `bit` to [start, end), or removes it if every byte there that shows
// it has it (see allHaveStyle).
bool toggleStyle(PString& body, const StyledLine& line, uint32_t start, uint32_t end, uint8_t bit, BodyChange& change);
enum class StyleButton : uint8_t {
  Changed,  // the selection or word changed
  Pending,  // only `typingStyle` changed
  Refused,  // nothing changed
};
// A Bold, Italic or Underline button: toggles `bit` on the selection
// [selStart, selEnd), else on the word around the caret at selStart; else
// switches `bit` in `typingStyle`, the style of the text typed next. After a
// change `typingStyle` follows the word.
StyleButton pressStyleButton(PString& body, const StyledLine& line, uint32_t selStart, uint32_t selEnd, uint8_t bit,
                             uint8_t& typingStyle, BodyChange& change);

// --- Line kinds (the formatting row's list and heading buttons, and Enter) ---

// The marker that makes `line` a `kind` line: "- ", "- [ ] ", "# " to
// "### " (`level` 1-3), or "" for any other kind. A list line's indent is kept.
void markerFor(const char* body, const StyledLine& line, BlockKind kind, uint8_t level, PString& out);
// The marker Enter starts the next line with: a list item's next item (an
// unticked box; the number plus one), else "".
void continuationMarker(const char* body, const StyledLine& line, PString& out);
// Gives the line `marker` in place of its own, keeping its text. False for
// code lines, or if the text can't show the same after it.
bool setLineMarker(PString& body, const StyledLine& line, const char* marker, BodyChange& change);

}  // namespace pim::ui
