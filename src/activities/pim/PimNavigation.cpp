#if CROSSPDA_PIM

#include "PimNavigation.h"

#include <Logging.h>
#include <PimHistory.h>

#include "LauncherScreen.h"
#include "PimService.h"
#include "PimSettingsScreen.h"
#include "activities/ActivityManager.h"

namespace {

pim::ui::HistoryEntry homeEntry() {
  pim::ui::HistoryEntry entry;
  entry.screen = PimNavigation::kScreenLauncher;  // also for Today, until it exists (task 8.2)
  entry.app = pim::ui::AppSlot::Home;
  return entry;
}

std::unique_ptr<PimScreen> makeScreen(const pim::ui::HistoryEntry& entry, GfxRenderer& renderer,
                                      MappedInputManager& mappedInput) {
  switch (entry.screen) {
    case PimNavigation::kScreenSettings:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::Main);
    case PimNavigation::kScreenButtonSettings:
      return std::make_unique<PimSettingsScreen>(renderer, mappedInput, pim::ui::SettingsPage::Buttons);
    case PimNavigation::kScreenLauncher:
      break;
    default:
      LOG_ERR("PIM", "Unknown screen kind %u", static_cast<unsigned>(entry.screen));
      break;
  }
  return std::make_unique<LauncherScreen>(renderer, mappedInput);
}

}  // namespace

bool PimNavigation::appBuilt(const pim::ui::AppSlot app) { return app == pim::ui::AppSlot::Home; }

std::unique_ptr<Activity> PimNavigation::homeScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                    const bool clean) {
  const pim::ui::HistoryEntry home = homeEntry();
  PIM_SERVICE.history().resetTo(home, nullptr);
  std::unique_ptr<PimScreen> screen = makeScreen(home, renderer, mappedInput);
  if (clean) screen->cleanFirstDraw();
  return screen;
}

bool PimNavigation::openApp(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::ui::AppSlot app) {
  if (app == pim::ui::AppSlot::Home) {
    activityManager.replaceActivity(homeScreen(renderer, mappedInput));
    return true;
  }
  return false;  // no app is built yet; groups 2-5 add their lists here
}

void PimNavigation::openScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const ScreenKind screen) {
  pim::ui::HistoryEntry entry;
  entry.screen = screen;
  entry.app = pim::ui::AppSlot::Home;
  PIM_SERVICE.history().push(entry);
  activityManager.replaceActivity(makeScreen(entry, renderer, mappedInput));
}

bool PimNavigation::back(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  if (!history.pop()) return false;
  activityManager.replaceActivity(makeScreen(history.top(), renderer, mappedInput));
  return true;
}

#endif  // CROSSPDA_PIM
