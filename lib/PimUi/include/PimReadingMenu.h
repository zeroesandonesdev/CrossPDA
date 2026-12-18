#pragma once

// The reading bar's Menu popup in organiser builds (spec pim-books "Reading
// menu", design D40): which entries show, in order.
#include <cstdint>

namespace pim::ui {

enum class ReadingMenuItem : uint8_t { Index, Bookmarks, Highlights, NightMode, FrontLight, Display, Pages };
enum class ReadingDisplayItem : uint8_t { Orientation, FrontLight, NightMode };
enum class ReadingPagesItem : uint8_t { GoToPercent, AutoTurn };

constexpr uint8_t kReadingMenuMax = 7;
constexpr uint8_t kReadingDisplayMax = 3;
constexpr uint8_t kReadingPagesCount = 2;

// Index first. Bookmarks and Highlights only when the book has some, Front
// light only with a frontlight, Night mode unless the slide switch owns it.
// Returns the count written to `out`.
uint8_t readingMenuItems(bool hasBookmarks, bool hasHighlights, bool hasFrontlight, bool hasNightMode,
                         ReadingMenuItem (&out)[kReadingMenuMax]);
uint8_t readingDisplayItems(bool hasFrontlight, bool hasNightMode, ReadingDisplayItem (&out)[kReadingDisplayMax]);

}  // namespace pim::ui
