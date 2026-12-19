#if CROSSPDA_PIM

#include "PimTextRender.h"

#include <BidiUtils.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "components/UITheme.h"
#include "components/themes/BaseTheme.h"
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

int fitWord(const GfxRenderer& renderer, const char* word, const int room, char* out, const size_t size) {
  const int fonts[] = {fontFor(TextFont::Body),
#ifndef OMIT_FONTS
                       NOTOSANS_12_FONT_ID,
#endif
                       UI_10_FONT_ID};
  snprintf(out, size, "%s", word);
  for (const int font : fonts) {
    if (renderer.getTextWidth(font, out) <= room) return font;
  }
  const int font = fonts[sizeof(fonts) / sizeof(fonts[0]) - 1];
  // Whole UTF-8 characters drop from the start.
  const char* tail = word;
  while (*tail) {
    do {
      ++tail;
    } while ((static_cast<uint8_t>(*tail) & 0xC0) == 0x80);
    snprintf(out, size, "\xE2\x80\xA6%s", tail);
    if (renderer.getTextWidth(font, out) <= room) break;
  }
  return font;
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

void drawMarker(const GfxRenderer& renderer, const pim::ui::MarkdownBlock& block, const int textX, const int y,
                const int height) {
  const int fontId = fontFor(TextFont::Body);
  const int markerX = textX - pim::ui::kMarkerWidth;
  switch (block.kind) {
    case pim::ui::BlockKind::Bullet:
      renderer.drawText(fontId, markerX + 8, y, "\xE2\x80\xA2");  // •
      break;
    case pim::ui::BlockKind::Numbered: {
      char number[16];
      snprintf(number, sizeof(number), "%u.", static_cast<unsigned>(block.number));
      const int w = renderer.getTextWidth(fontId, number);
      renderer.drawText(fontId, textX - 8 - w, y, number);
      break;
    }
    case pim::ui::BlockKind::Checkbox: {
      const int size = std::min(22, height - 8);
      const int boxX = markerX + 4;
      const int boxY = y + (height - size) / 2;
      renderer.drawRect(boxX, boxY, size, size, 2, true);
      if (block.checked) {
        renderer.drawLine(boxX + 4, boxY + size / 2, boxX + size / 2 - 1, boxY + size - 5, 3, true);
        renderer.drawLine(boxX + size / 2 - 1, boxY + size - 5, boxX + size - 4, boxY + 4, 3, true);
      }
      break;
    }
    default:
      break;
  }
}

int handleSize() { return std::max(24, UITheme::getInstance().getMetrics().verticalSpacing * 2); }

namespace {
Rect handleRect(const int x, const int lineY, const int lineHeight, const bool start, const Rect& area) {
  const int size = handleSize();
  // A few pixels in from the area's sides, so a handle never touches the panel edge.
  constexpr int kEdge = 4;
  const int leftmost = area.x + kEdge;
  const int right = std::max(leftmost, area.x + area.width - kEdge - size);
  const int bottom = std::max(area.y, area.y + area.height - size);
  return Rect{std::clamp(start ? x - size : x, leftmost, right), std::clamp(lineY + lineHeight, area.y, bottom), size,
              size};
}
}  // namespace

void drawSelectionHandle(const GfxRenderer& renderer, const int x, const int lineY, const int lineHeight,
                         const bool start, const Rect& area) {
  BaseTheme::drawSelectionHandle(renderer, handleRect(x, lineY, lineHeight, start, area), start);
}

bool onSelectionHandle(const int x, const int lineY, const int lineHeight, const bool start, const Rect& area,
                       const int touchX, const int touchY) {
  if (touchX < area.x || touchX >= area.x + area.width || touchY < area.y || touchY >= area.y + area.height)
    return false;  // taps below, on the format row or the keys, stay theirs
  const Rect r = handleRect(x, lineY, lineHeight, start, area);
  return touchX >= r.x - kHandlePad && touchX < r.x + r.width + kHandlePad && touchY >= r.y - kHandlePad &&
         touchY < r.y + r.height + kHandlePad;
}

void markSelection(const GfxRenderer& renderer, const int x, const int y, const int width, const int height) {
  renderer.fillRectDither(x, y, width, height, Color::LightGray, GfxRenderer::DitherMode::PreserveInk);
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
