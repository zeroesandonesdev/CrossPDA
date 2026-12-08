#if CROSSPDA_PIM

#include "PimTextRender.h"

#include <BidiUtils.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "fontIds.h"

namespace pim_text {

using pim::ui::TextFont;

int fontFor(const TextFont font) {
#ifdef OMIT_FONTS
  (void)font;
  return NOTOSANS_14_FONT_ID;
#else
  switch (font) {
    case TextFont::Heading1:
      return NOTOSANS_18_FONT_ID;
    case TextFont::Heading2:
      return NOTOSANS_16_FONT_ID;
    default:
      return NOTOSANS_14_FONT_ID;  // body and headings 3-6 (bold)
  }
#endif
}

const int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif

EpdFontFamily::Style fontStyle(const uint8_t style) {
  return static_cast<EpdFontFamily::Style>(style & (pim::ui::kStyleBold | pim::ui::kStyleItalic));
}

void formatPlaceholder(char* out, const size_t size, const pim::ui::RunKind kind, const char* name,
                       const size_t length) {
  char shown[96];
  const size_t n = std::min(length, sizeof(shown) - 1);
  std::copy(name, name + n, shown);
  shown[n] = '\0';
  snprintf(out, size, kind == pim::ui::RunKind::Image ? tr(STR_PIM_IMAGE_FORMAT) : tr(STR_PIM_FILE_FORMAT), shown);
}

size_t wholeChars(const char* text, const size_t length, const size_t room) {
  if (length <= room) return length;
  size_t n = room;
  while (n > 0 && (static_cast<uint8_t>(text[n]) & 0xC0) == 0x80) --n;
  return n;
}

void drawRule(const GfxRenderer& renderer, const int left, const int width, const int y) {
  for (int x = left; x < left + width; x += 4) renderer.drawPixel(x, y);
}

int RendererMeasure::textWidth(const TextFont font, const uint8_t style, const char* text, size_t length) const {
  char buffer[128];
  int width = 0;
  while (length > 0) {  // long words in parts: close enough where they are broken anyway
    size_t n = wholeChars(text, length, sizeof(buffer) - 1);
    if (n == 0) n = std::min(length, sizeof(buffer) - 1);
    std::copy(text, text + n, buffer);
    buffer[n] = '\0';
    // The advance, as drawText moves; getTextWidth gives the ink width only.
    width += renderer.getTextAdvanceX(fontFor(font), buffer, fontStyle(style), 0, BidiUtils::BidiBaseDir::AUTO,
                                      GfxRenderer::TextMeasureMode::Rendered);
    text += n;
    length -= n;
  }
  return width;
}

int RendererMeasure::lineHeight(const TextFont font) const { return renderer.getLineHeight(fontFor(font)); }

int RendererMeasure::spaceWidth(const TextFont font) const { return renderer.getSpaceWidth(fontFor(font)); }

int RendererMeasure::placeholderWidth(const TextFont font, const uint8_t style, const pim::ui::RunKind kind,
                                      const char* name, const size_t length) const {
  char text[128];
  formatPlaceholder(text, sizeof(text), kind, name, length);
  return textWidth(font, style, text, strlen(text));
}

}  // namespace pim_text

#endif  // CROSSPDA_PIM
