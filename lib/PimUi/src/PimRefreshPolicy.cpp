#include "PimRefreshPolicy.h"

namespace pim::ui {

PanelRefresh RefreshPolicy::onScreenRedraw(const AppearanceSettings& settings, const AppSlot app, const uint32_t visit,
                                           const bool firstDraw, const bool asked) {
  const bool newScreen = !hasApp || visit != lastVisit;
  // A newly opened screen of another app is an app switch, and so is one
  // opened after any other screen (a book, CrossPoint's Home): the previous
  // organiser redraw was more than one screen change ago. Returning to a
  // screen (closing the control centre) is not.
  const bool afterOther = !hasApp || visit != lastVisit + 1;
  const bool appSwitch = firstDraw && (afterOther || app != lastApp);
  hasApp = true;
  lastApp = app;
  lastVisit = visit;
  if (newScreen) ++screenChanges;
  if (asked) return clean();

  switch (settings.fullRefresh) {
    case FullRefresh::OnlyWhenAsked:
      return PanelRefresh::Fast;
    case FullRefresh::OnAppSwitch:
      if (appSwitch) return clean();
      break;
    case FullRefresh::EveryNChanges: {
      const uint16_t every = settings.refreshEveryN > 0 ? settings.refreshEveryN : 1;
      if (screenChanges >= every) return clean();
      break;
    }
  }
  return stripPushes >= kStripPushesBeforeClean ? clean() : PanelRefresh::Fast;
}

void RefreshPolicy::onStripPush() {
  if (stripPushes < kStripPushesBeforeClean) ++stripPushes;
}

PanelRefresh RefreshPolicy::onLivePush(const AppearanceSettings& settings) {
  if (settings.fullRefresh == FullRefresh::OnlyWhenAsked) return PanelRefresh::Fast;
  if (++livePushes < kLivePushesBeforeClean) return PanelRefresh::Fast;
  return clean();
}

PanelRefresh RefreshPolicy::clean() {
  screenChanges = 0;
  stripPushes = 0;
  livePushes = 0;
  return PanelRefresh::Clean;
}

}  // namespace pim::ui
