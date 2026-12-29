#pragma once

// The Launcher's apps, their pages and tile grid (spec pim-home "The
// Launcher's pages of apps").
#include <cstddef>
#include <cstdint>

#include "PimFrameLayout.h"

namespace pim::ui {

// Never renumber: area 4 stores these ids (docs/pim-record-format.md).
// LauncherOrder holds the default order.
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
  News,
  Projects,  // after Notes in the default order (pim-projects D11)
};
constexpr uint8_t kLauncherAppCount = 14;
constexpr uint8_t kLauncherColumns = 3;
constexpr uint8_t kLauncherPageSize = 12;  // apps on a page: 3 columns, 4 rows (design D40)

// Sync is left off Settings > Launcher, so it can't be hidden or moved
// there; moves skip it, so it keeps its place.
constexpr bool launcherAppListed(const LauncherApp app) { return app != LauncherApp::Sync; }

// The apps the user put on the Launcher, in their order (the first
// shownCount), then the hidden ones in id order. Change it only through
// showApp() and moveApp().
struct LauncherOrder {
  // Projects after Notes (owner, 2026-12-28), so Files and News are on page two.
  uint8_t apps[kLauncherAppCount] = {0, 1, 2, 3, 13, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  uint8_t shownCount = kLauncherAppCount;
};

bool appShown(const LauncherOrder& order, LauncherApp app);
// Puts `app` after the last shown app, or hides it; false (and no change) if
// it already is so, or for hiding Settings: the Launcher is the way back to it.
bool showApp(LauncherOrder& order, LauncherApp app, bool shown);
// Moves a shown app one place earlier (-1) or later (+1); false at an end.
bool moveApp(LauncherOrder& order, LauncherApp app, int direction);
bool sameLauncherOrder(const LauncherOrder& a, const LauncherOrder& b);
// From stored lists: `shown` in order, then `hidden`. Unknown ids and repeats
// are dropped; apps in neither list (new in this firmware) are put after
// the shown ones in id order, so they appear on the last page. Two empty
// lists are no stored order: the default.
LauncherOrder launcherOrderFrom(const uint8_t* shown, size_t shownCount, const uint8_t* hidden, size_t hiddenCount);

// How many pages `count` apps fill, `pageSize` to a page; at least one.
uint8_t launcherPageCount(size_t count, uint8_t pageSize = kLauncherPageSize);
// The first app of `page` and how many apps it holds (0 past the last page).
size_t launcherPageStart(uint8_t page, uint8_t pageSize = kLauncherPageSize);
size_t launcherPageLength(size_t count, uint8_t page, uint8_t pageSize = kLauncherPageSize);

// Tile `index` of the grid filling `content`. Leftover pixels go to the last
// column and row, so the tiles cover the area without gaps.
FrameRect launcherTile(const FrameRect& content, uint8_t index);

}  // namespace pim::ui
