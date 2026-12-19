#pragma once

#if CROSSPDA_PIM

#include <EpdFontFamily.h>
#include <GfxRenderer.h>
#include <PimMarkdown.h>
#include <PimNoteLayout.h>

#include <cstddef>

#include "components/themes/BaseTheme.h"

// Note text on the screen, shared by the note view and the note editor: the
// font for each kind of text, and measuring with the renderer.
// The status strip and the editor push just the changed band with the SDK's
// experimental displayWindow. Build with CROSSPDA_NO_DISPLAY_WINDOW=1 to
// refresh the whole buffer instead (design D7).
#ifndef CROSSPDA_NO_DISPLAY_WINDOW
#define CROSSPDA_NO_DISPLAY_WINDOW 0
#endif

namespace pim_text {

int fontFor(pim::ui::TextFont font);
// Writes `word` into `out` as it fits `room` px and returns its font: the
// largest of the body font, 12 pt and the 10 pt UI font that holds it whole,
// else the smallest with "…" and the word's end, since the start is what the
// user typed and the end tells similar words apart. `size` must hold "…" too.
int fitWord(const GfxRenderer& renderer, const char* word, int room, char* out, size_t size);
// The note title's font.
extern const int kTitleFont;
EpdFontFamily::Style fontStyle(uint8_t style);
// "[image: receipt.jpg]" (spec pim-text-entry "Attachment placeholders are kept").
void formatPlaceholder(char* out, size_t size, pim::ui::RunKind kind, const char* name, size_t length);
// Bytes of `text` that fit `room`, not cutting a UTF-8 character.
size_t wholeChars(const char* text, size_t length, size_t room);

// A list item's bullet, number or tick box, before its text at `textX`, on
// a line `height` tall at `y`.
void drawMarker(const GfxRenderer& renderer, const pim::ui::MarkdownBlock& block, int textX, int y, int height);
// A selection end's handle, the book's (BaseTheme::drawSelectionHandle;
// owner, 2026-12-18): a drop under the line, left of `x` for the start and
// right of it for the end, kept inside `area` as the book keeps it on the
// screen. A touch on it, or within kHandlePad of it but still inside `area`,
// is on it. The editor and the item views draw the same.
constexpr int kHandleReach = 24;  // how far above the finger a dragged end goes
constexpr int kHandlePad = 12;
int handleSize();
void drawSelectionHandle(const GfxRenderer& renderer, int x, int lineY, int lineHeight, bool start, const Rect& area);
bool onSelectionHandle(int x, int lineY, int lineHeight, bool start, const Rect& area, int touchX, int touchY);
// Selected text marked as in a book: a light grey band that keeps the ink.
void markSelection(const GfxRenderer& renderer, int x, int y, int width, int height);
// A faint dotted rule, as on lined paper (e-ink has no grey that refreshes cleanly).
void drawRule(const GfxRenderer& renderer, int left, int width, int y);

class RendererMeasure final : public pim::ui::TextMeasure {
 public:
  explicit RendererMeasure(const GfxRenderer& renderer) : renderer(renderer) {}
  int textWidth(pim::ui::TextFont font, uint8_t style, const char* text, size_t length) const override;
  int lineHeight(pim::ui::TextFont font) const override;
  int spaceWidth(pim::ui::TextFont font) const override;
  int placeholderWidth(pim::ui::TextFont font, uint8_t style, pim::ui::RunKind kind, const char* name,
                       size_t length) const override;

 private:
  const GfxRenderer& renderer;
};

}  // namespace pim_text

#endif  // CROSSPDA_PIM
