#include "PimLauncher.h"

namespace pim::ui {

FrameRect launcherTile(const FrameRect& content, const uint8_t index) {
  constexpr uint8_t kRows = (kLauncherAppCount + kLauncherColumns - 1) / kLauncherColumns;
  const uint8_t column = index % kLauncherColumns;
  const uint8_t row = index / kLauncherColumns;
  const int16_t width = static_cast<int16_t>(content.width / kLauncherColumns);
  const int16_t height = static_cast<int16_t>(content.height / kRows);
  FrameRect tile;
  tile.x = static_cast<int16_t>(content.x + column * width);
  tile.y = static_cast<int16_t>(content.y + row * height);
  tile.width = column + 1 == kLauncherColumns ? static_cast<int16_t>(content.x + content.width - tile.x) : width;
  tile.height = row + 1 == kRows ? static_cast<int16_t>(content.y + content.height - tile.y) : height;
  return tile;
}

}  // namespace pim::ui
