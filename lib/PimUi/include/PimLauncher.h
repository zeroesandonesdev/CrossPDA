#pragma once

// The Launcher's apps, their pages and tile grid (spec pim-home "The
// Launcher's pages of apps").
#include <cstddef>
#include <cstdint>

#include "PimFrameLayout.h"

namespace pim::ui {

// In the spec's order, the default order (rows, left to right). Never
// renumber: area 4 stores these ids (docs/pim-record-format.md).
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
};
constexpr uint8_t kLauncherAppCount = 13;
constexpr uint8_t kLauncherColumns = 3;
constexpr uint8_t kLauncherPageSize = 12;  // apps on a page: 3 columns, 4 rows (design D40)

// Sync has no partner yet: it shows greyed on the Launcher but is left off
// Settings > Launcher, whose twelve rows fill the screen (the organiser's
// lists don't scroll). Moves skip it, so it keeps its place. List it again
// once hub sync is built.
constexpr bool launcherAppListed(const LauncherApp app) { return app != LauncherApp::Sync; }

// The apps the user put on the Launcher, in their order (the first
// shownCount), then the hidden ones in id order. Change it only through
// showApp() and moveApp().
struct LauncherOrder {
  // Sync shows greyed until it is built; News is alone on page two
  // (owner, 2026-12-24).
  uint8_t apps[kLauncherAppCount] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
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
// are dropped; an app in neither list (new in this firmware) is put after
// the shown ones, so it appears on the last page.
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
