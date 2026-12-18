#include "PimReadingMenu.h"

namespace pim::ui {

uint8_t readingMenuItems(const bool hasBookmarks, const bool hasHighlights, const bool hasFrontlight,
                         const bool hasNightMode, ReadingMenuItem (&out)[kReadingMenuMax]) {
  uint8_t count = 0;
  out[count++] = ReadingMenuItem::Index;
  if (hasBookmarks) out[count++] = ReadingMenuItem::Bookmarks;
  if (hasHighlights) out[count++] = ReadingMenuItem::Highlights;
  if (hasNightMode) out[count++] = ReadingMenuItem::NightMode;
  if (hasFrontlight) out[count++] = ReadingMenuItem::FrontLight;
  out[count++] = ReadingMenuItem::Display;
  out[count++] = ReadingMenuItem::Pages;
  return count;
}

uint8_t readingDisplayItems(const bool hasFrontlight, const bool hasNightMode,
                            ReadingDisplayItem (&out)[kReadingDisplayMax]) {
  uint8_t count = 0;
  out[count++] = ReadingDisplayItem::Orientation;
  if (hasFrontlight) out[count++] = ReadingDisplayItem::FrontLight;
  if (hasNightMode) out[count++] = ReadingDisplayItem::NightMode;
  return count;
}

}  // namespace pim::ui
