#include "PimLauncher.h"

#include <algorithm>

namespace pim::ui {

FrameRect launcherTile(const FrameRect& content, const uint8_t index) {
  constexpr uint8_t kRows = (kLauncherPageSize + kLauncherColumns - 1) / kLauncherColumns;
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

bool appShown(const LauncherOrder& order, const LauncherApp app) {
  const auto id = static_cast<uint8_t>(app);
  return std::find(order.apps, order.apps + order.shownCount, id) != order.apps + order.shownCount;
}

bool showApp(LauncherOrder& order, const LauncherApp app, const bool shown) {
  const auto id = static_cast<uint8_t>(app);
  if (id >= kLauncherAppCount || appShown(order, app) == shown) return false;
  if (!shown && app == LauncherApp::Settings) return false;
  uint8_t at = 0;
  while (at < kLauncherAppCount && order.apps[at] != id) ++at;
  if (at == kLauncherAppCount) return false;  // `apps` was filled by hand
  if (shown) {
    for (; at > order.shownCount; --at) order.apps[at] = order.apps[at - 1];
    order.apps[order.shownCount++] = id;
  } else {
    for (; at + 1 < kLauncherAppCount; ++at) order.apps[at] = order.apps[at + 1];
    order.apps[kLauncherAppCount - 1] = id;
    --order.shownCount;
    std::sort(order.apps + order.shownCount, order.apps + kLauncherAppCount);
  }
  return true;
}

bool moveApp(LauncherOrder& order, const LauncherApp app, const int direction) {
  for (uint8_t i = 0; i < order.shownCount; ++i) {
    if (order.apps[i] != static_cast<uint8_t>(app)) continue;
    const int step = direction < 0 ? -1 : 1;
    int to = i + step;
    while (to >= 0 && to < order.shownCount && !launcherAppListed(static_cast<LauncherApp>(order.apps[to]))) to += step;
    if (to < 0 || to >= order.shownCount) return false;
    std::swap(order.apps[i], order.apps[to]);
    return true;
  }
  return false;
}

bool sameLauncherOrder(const LauncherOrder& a, const LauncherOrder& b) {
  return a.shownCount == b.shownCount && std::equal(a.apps, a.apps + kLauncherAppCount, b.apps);
}

LauncherOrder launcherOrderFrom(const uint8_t* shown, const size_t shownCount, const uint8_t* hidden,
                                const size_t hiddenCount) {
  LauncherOrder order;
  if (shownCount == 0 && hiddenCount == 0) return order;  // no stored order: the default
  bool placed[kLauncherAppCount] = {};
  uint8_t count = 0;
  for (size_t i = 0; i < shownCount; ++i) {
    const uint8_t id = shown[i];
    if (id >= kLauncherAppCount || placed[id]) continue;
    placed[id] = true;
    order.apps[count++] = id;
  }
  bool hide[kLauncherAppCount] = {};
  for (size_t i = 0; i < hiddenCount; ++i) {
    if (hidden[i] < kLauncherAppCount && !placed[hidden[i]]) hide[hidden[i]] = true;
  }
  hide[static_cast<uint8_t>(LauncherApp::Settings)] = false;
  // New apps join the shown ones, at the end.
  for (uint8_t id = 0; id < kLauncherAppCount; ++id) {
    if (!placed[id] && !hide[id]) {
      placed[id] = true;
      order.apps[count++] = id;
    }
  }
  order.shownCount = count;
  for (uint8_t id = 0; id < kLauncherAppCount; ++id) {
    if (!placed[id]) order.apps[count++] = id;
  }
  return order;
}

uint8_t launcherPageCount(const size_t count, const uint8_t pageSize) {
  if (pageSize == 0 || count == 0) return 1;
  return static_cast<uint8_t>(std::min<size_t>((count + pageSize - 1) / pageSize, 255));
}

size_t launcherPageStart(const uint8_t page, const uint8_t pageSize) { return static_cast<size_t>(page) * pageSize; }

size_t launcherPageLength(const size_t count, const uint8_t page, const uint8_t pageSize) {
  const size_t start = launcherPageStart(page, pageSize);
  return start >= count ? 0 : std::min<size_t>(pageSize, count - start);
}

}  // namespace pim::ui
