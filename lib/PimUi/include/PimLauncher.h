#pragma once

// The Launcher's apps and tile grid (spec pim-home "The launcher lists every
// app").
#include <cstdint>

#include "PimFrameLayout.h"

namespace pim::ui {

// In the spec's order, which is also the grid order (rows, left to right).
enum class LauncherApp : uint8_t {
  Calendar,
  Contacts,
  Tasks,
  Notes,
  Weather,
  Clock,
  Calculator,
  Books,
  Trash,
  Settings,
  Sync,
  Files,
};
constexpr uint8_t kLauncherAppCount = 12;
constexpr uint8_t kLauncherColumns = 3;

// Tile `index` of the grid filling `content`. Leftover pixels go to the last
// column and row, so the tiles cover the area without gaps.
FrameRect launcherTile(const FrameRect& content, uint8_t index);

}  // namespace pim::ui
