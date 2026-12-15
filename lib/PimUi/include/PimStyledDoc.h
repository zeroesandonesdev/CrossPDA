#pragma once

// The styled editor's text (design D10, D11): the Markdown body, a table of
// its lines, the caret and selection in visible columns, and the editing
// rules behind the keys and the formatting row (owner choices 2026-12-10):
// - Enter in a list item starts the next item; on an empty item it ends the
//   list;
// - Backspace at the start of a list item or heading removes its marker
//   first, then joins the line to the one above;
// - Bulleted list and Checkbox switch the selected lines (or the caret's line) on or off; Heading
//   steps H1, H2, H3, then back to plain text.
// Edits go through PimStyledEdit, so each changes nothing if it can't be
// shown as asked.
#include <PimItem.h>

#include <cstddef>
#include <cstdint>

#include "PimStyledEdit.h"

namespace pim::ui {

// Bodies grow only to this size, under the store's 1 MB entry.
constexpr size_t kStyledBodyMax = 900 * 1024;

struct DocPos {
  uint32_t line = 0;
  uint32_t col = 0;  // in the line's visible text
};
inline bool operator==(const DocPos& a, const DocPos& b) { return a.line == b.line && a.col == b.col; }
inline bool operator<(const DocPos& a, const DocPos& b) {
  return a.line < b.line || (a.line == b.line && a.col < b.col);
}

enum class LineButton : uint8_t { Bullet, Checkbox, Heading };

class StyledDoc {
 public:
  // False, leaving the document as it was, if the text is over
  // kStyledBodyMax or PSRAM can't hold it and its line table.
  bool open(const char* text, size_t length);
  // The caret's line as shown, up to the caret (for suggestions and the
  // typing aids).
  void visibleBeforeCaret(PString& out) const;
  // True if the caret is inside a word (a word character or an apostrophe
  // follows it).
  bool caretInWord() const;
  // Replaces the word being typed (wordStartBefore the caret) with `word` and
  // a space. False if nothing changed.
  bool acceptSuggestion(const char* word, size_t length);
  const PString& text() const { return body; }
  uint32_t lineCount() const { return static_cast<uint32_t>(lines.size()); }
  void readLine(uint32_t index, StyledLine& out) const;

  DocPos caret() const { return caretPos; }
  bool hasSelection() const { return !(caretPos == anchorPos); }
  DocPos selectionStart() const { return anchorPos < caretPos ? anchorPos : caretPos; }
  DocPos selectionEnd() const { return anchorPos < caretPos ? caretPos : anchorPos; }
  uint8_t typingStyle() const { return typing; }
  // The selection as plain text (Copy), as appendPlainLine() gives it: lines
  // joined by line breaks, a line selected from its start with its list
  // marker. Stops at `max` bytes, cut between characters, and then returns false.
  bool selectedText(PString& out, size_t max) const;

  // Moves the caret; `select` keeps the other end of the selection. The
  // typing style becomes the caret's.
  void setCaret(DocPos at, bool select = false);
  // Selects from `anchor` to `caret` (a dragged selection end).
  void setSelection(DocPos anchor, DocPos caret);
  // Selects the word at or touching `at`; with none, places the caret there.
  void selectWord(DocPos at);
  // The visible position of source byte `offset` (a tap on the note view);
  // a byte in a hidden marker goes to the text after it.
  DocPos posAtSource(uint32_t offset) const;
  bool moveLeft();
  bool moveRight();

  // Edits. Each returns false, changing nothing, when it can't be made.
  bool type(const char* text, size_t length);
  bool backspace();
  bool enter();
  // Paste: `text` replaces the selection, as typed with no style; its line
  // breaks start new lines. A line that can't show as plain text there (a
  // fence inside code) is left out, and spaces at a heading's start are
  // trimmed. False, changing nothing, if the body has no room for it.
  bool paste(const char* text, size_t length);
  StyleButton styleButton(uint8_t bit);
  bool lineButton(LineButton button);

  // What the formatting row shows as on.
  bool styleShown(uint8_t bit) const;
  bool lineShown(LineButton button) const;

  // The first line changed since the last call; lineCount() if none.
  uint32_t takeChangedFrom();

 private:
  struct LineInfo {
    uint32_t start = 0;
    MarkdownLineState before;
  };

  void reindexFrom(uint32_t line);
  void changed(uint32_t line);
  bool deleteSelection();
  DocPos clamped(DocPos at) const;

  PString body;
  PVector<LineInfo> lines = PVector<LineInfo>(1);  // never empty
  DocPos caretPos;
  DocPos anchorPos;
  uint8_t typing = 0;
  uint32_t changedFrom = UINT32_MAX;
};

}  // namespace pim::ui
