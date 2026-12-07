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

class RefreshPolicy {
 public:
  // A whole-screen redraw. visit: ActivityManager::visit(), which counts
  // every screen push, pop and replace. firstDraw: this screen instance has
  // not drawn before. asked: the screen asked for a full refresh.
  PanelRefresh onScreenRedraw(const AppearanceSettings& settings, AppSlot app, uint32_t visit, bool firstDraw,
                              bool asked);
  // A status strip push.
  void onStripPush();

 private:
  PanelRefresh clean();

  bool hasApp = false;  // false until the first organiser screen
  AppSlot lastApp = AppSlot::Home;
  uint32_t lastVisit = 0;  // of the last organiser redraw
  uint16_t screenChanges = 0;
  uint16_t stripPushes = 0;
};

}  // namespace pim::ui
