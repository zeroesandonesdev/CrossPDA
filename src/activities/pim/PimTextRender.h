#pragma once

#if CROSSPDA_PIM

#include <EpdFontFamily.h>
#include <GfxRenderer.h>
#include <PimMarkdown.h>
#include <PimNoteLayout.h>

#include <cstddef>

// Note text on the screen, shared by the note view and the note editor: the
// font for each kind of text, and measuring with the renderer.
namespace pim_text {

int fontFor(pim::ui::TextFont font);
// The note title's font.
extern const int kTitleFont;
EpdFontFamily::Style fontStyle(uint8_t style);
// "[image: receipt.jpg]" (spec pim-text-entry "Attachment placeholders are kept").
void formatPlaceholder(char* out, size_t size, pim::ui::RunKind kind, const char* name, size_t length);
// Bytes of `text` that fit `room`, not cutting a UTF-8 character.
size_t wholeChars(const char* text, size_t length, size_t room);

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
