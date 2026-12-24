#pragma once

#if CROSSPDA_PIM

#include <GfxRenderer.h>
#include <PimStyledDoc.h>
#include <PimStyledLayout.h>

#include <cstdint>

// The styled editor's text area (design D10, D11): the body shown formatted,
// with its Markdown markers hidden, on ruled lines, with the caret, the
// selection and its handles. Only the lines on screen are laid out, so a
// long body costs only what is shown. After an edit, lines above the edit
// keep their layout; refresh() tells the editor where the screen changed,
// so it can push just that band.
class StyledTextArea {
 public:
  explicit StyledTextArea(const GfxRenderer& renderer) : renderer(renderer) {}

  pim::ui::StyledDoc& doc() { return text; }
  const pim::ui::StyledDoc& doc() const { return text; }

  // The area's box on screen; a new box lays everything out again.
  void setBox(int left, int top, int width, int height);
  // After the text or caret changed: lays out what changed, keeps the caret
  // shown, and returns the top y of what looks different (the box's top if
  // it scrolled), or kNothing.
  static constexpr int kNothing = INT32_MAX;
  int refresh();
  void draw() const;
  // Hides the caret (a note's title has it); call refresh() after.
  void showCaret(const bool shown) { caretShown = shown; }
  // Shows `line` at the top, even with the caret below the box, until the
  // text or the caret changes; call refresh() after.
  void showFrom(uint32_t line);

  // The text position at a screen point; points outside take the nearest row.
  pim::ui::DocPos posAt(int x, int y) const;
  // The empty ruled lines from the end of the text down to y (counting y's
  // line), when the body's last line is shown above y; 0 otherwise.
  int emptyRowsBelow(int y) const;
  // Moves the caret a row up or down, keeping its x. False at either end.
  bool moveRow(int delta);
  // Whether (x, y) is on a selection end's handle, and which end.
  bool handleAt(int x, int y, bool& startEnd) const;

 private:
  struct Shown {
    uint32_t line = 0;
    pim::ui::StyledLine styled;
    pim::ui::LineLook look;
    pim::PVector<pim::ui::StyledRow> rows;
    int rowHeight = 0;
    int top = 0;  // y of its first row on screen; may be above the box
  };

  const Shown& laidOut(uint32_t line);
  void layOut(uint32_t line, Shown& out) const;
  void scrollToCaret();
  void fillScreen();
  // Where a position shows: its row's top y and x; false if not on screen.
  bool placeOf(const pim::ui::DocPos& pos, int& x, int& y, int& height) const;
  void drawRow(const Shown& shown, uint32_t row, int y) const;

  const GfxRenderer& renderer;
  pim::ui::StyledDoc text;
  int left = 0;
  int top = 0;
  int width = 0;
  int height = 0;
  uint32_t topLine = 0;  // the first line shown, from row topRow
  uint32_t topRow = 0;
  pim::PVector<Shown> shown;  // the lines on screen, top to bottom
  pim::PVector<Shown> spare;  // laid out while scrolling, kept for the next fill
  int lastCaretY = -1;        // -1 before the first layout
  int lastCaretX = 0;
  bool hadSelection = false;
  bool caretShown = true;
  static constexpr uint32_t kNoAnchor = UINT32_MAX;
  uint32_t anchorLine = kNoAnchor;  // showFrom()'s line, while it holds
  pim::ui::DocPos anchorCaret;      // the caret when showFrom() was called
};

#endif  // CROSSPDA_PIM
