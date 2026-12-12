#pragma once

// When organiser screens use a cleaning refresh (spec pim-appearance,
// "Ghosting refresh is a user setting"; design D7). Everything else is a
// fast refresh.
#include <cstdint>

#include "PimFrameLayout.h"
#include "PimSettings.h"

namespace pim::ui {

enum class PanelRefresh : uint8_t { Fast, Clean };

// Strip pushes (one a minute) before the next screen redraw cleans, so an
// idle hour of clock ticks doesn't leave the strip ghosted.
constexpr uint16_t kStripPushesBeforeClean = 60;

// Live pushes (a running stopwatch's digits, once a second) before one is
// a cleaning refresh of the whole screen instead: about every two minutes.
// Counted apart from strip pushes, so they never make the next tap flash.
constexpr uint16_t kLivePushesBeforeClean = 120;

class RefreshPolicy {
 public:
  // A whole-screen redraw. visit: ActivityManager::visit(), which counts
  // every screen push, pop and replace. firstDraw: this screen instance has
  // not drawn before. asked: the screen asked for a full refresh.
  PanelRefresh onScreenRedraw(const AppearanceSettings& settings, AppSlot app, uint32_t visit, bool firstDraw,
                              bool asked);
  // A status strip push.
  void onStripPush();
  // A live area push (PimScreen::liveArea): Clean every
  // kLivePushesBeforeClean pushes, unless full refreshes are only when asked.
  PanelRefresh onLivePush(const AppearanceSettings& settings);

 private:
  PanelRefresh clean();

  bool hasApp = false;  // false until the first organiser screen
  AppSlot lastApp = AppSlot::Today;
  uint32_t lastVisit = 0;  // of the last organiser redraw
  uint16_t screenChanges = 0;
  uint16_t stripPushes = 0;
  uint16_t livePushes = 0;
};

}  // namespace pim::ui
