#if CROSSPDA_PIM

#include "LauncherScreen.h"

#include <FreeInkUIIcon.h>
#include <I18n.h>

#include <algorithm>

#include "PimLauncherIcons.h"
#include "PimNavigation.h"
#include "PimService.h"
#include "activities/ActivityManager.h"

namespace fui = freeink::ui;
using pim::ui::AppSlot;
using pim::ui::LauncherApp;

namespace {

constexpr fui::ActionId kActionTile = 16;  // PimScreen::kFirstScreenAction
constexpr int16_t kLabelHeight = 36;

struct TileInfo {
  StrId label;
  const freeink::Icon* icon;
};

// In LauncherApp order.
const TileInfo kTiles[] = {
    {StrId::STR_PIM_CALENDAR, &icon_pim_calendar_40},
    {StrId::STR_PIM_CONTACTS, &icon_pim_contacts_40},
    {StrId::STR_PIM_TASKS, &icon_pim_tasks_40},
    {StrId::STR_PIM_NOTES, &icon_pim_notes_40},
    {StrId::STR_PIM_WEATHER, &icon_pim_weather_40},
    {StrId::STR_CLOCK, &icon_pim_clock_40},
    {StrId::STR_PIM_CALCULATOR, &icon_pim_calculator_40},
    {StrId::STR_PIM_BOOKS, &icon_pim_books_40},
    {StrId::STR_PIM_TRASH, &icon_pim_trash_40},
    {StrId::STR_SETTINGS_TITLE, &icon_pim_settings_40},
    {StrId::STR_PIM_SYNC, &icon_pim_sync_app_40},
    {StrId::STR_PIM_FILES, &icon_pim_files_40},
#if CROSSPDA_NEWS
    {StrId::STR_NEWS_APP, &icon_pim_news_40},
#else
    // A build without News (no env has one) keeps the slot, greyed.
    {StrId::STR_PIM_SYNC, &icon_pim_sync_app_40},
#endif
    {StrId::STR_PIM_PROJECTS, &icon_pim_projects_40},
};
static_assert(sizeof(kTiles) / sizeof(kTiles[0]) == pim::ui::kLauncherAppCount, "one tile per launcher app");

pim::ui::FrameRect toFrameRect(const fui::Rect& r) { return {r.x, r.y, r.width, r.height}; }

}  // namespace

LauncherScreen::LauncherScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const uint8_t page)
    : PimScreen("PimLauncher", renderer, mappedInput, AppSlot::Today), page(page) {}

const char* LauncherScreen::appName(const LauncherApp app) {
  const auto id = static_cast<uint8_t>(app);
  return id < pim::ui::kLauncherAppCount ? I18n::getInstance().get(kTiles[id].label) : "";
}

const char* LauncherScreen::title() const { return tr(STR_PIM_LAUNCHER); }

bool LauncherScreen::tileEnabled(const LauncherApp tile) {
  switch (tile) {
    case LauncherApp::Calendar:
    case LauncherApp::Contacts:
    case LauncherApp::Tasks:
    case LauncherApp::Notes:
    case LauncherApp::Books:
    case LauncherApp::Settings:
    case LauncherApp::Files:
    case LauncherApp::Trash:
    case LauncherApp::Weather:
    case LauncherApp::Clock:
    case LauncherApp::Calculator:
    case LauncherApp::Sync:
    case LauncherApp::Projects:
      return true;
#if CROSSPDA_NEWS
    case LauncherApp::News:
      return true;
#endif
    default:  // News in a build without it
      return false;
  }
}

void LauncherScreen::onEnterScreen() {
  app.on(kActionTile, &LauncherScreen::onTileEvent, this);
  if (page >= pageCount()) {  // apps were hidden since
    RenderLock lock;
    page = static_cast<uint8_t>(pageCount() - 1);
  }
}

uint8_t LauncherScreen::pageCount() const {
  return pim::ui::launcherPageCount(PIM_SERVICE.settings().navigation.launcher.shownCount);
}

void LauncherScreen::turnPage(const int step) {
  const int to = page + step;
  if (step == 0 || to < 0 || to >= pageCount()) return;
  {
    RenderLock lock;
    page = static_cast<uint8_t>(to);
  }
  if (!PIM_SERVICE.history().empty()) {
    pim::ui::ScrollAnchor anchor;
    anchor.time = page;
    PIM_SERVICE.history().setAnchor(anchor);
  }
  app.clearTapFlash();
  requestUpdate();
}

void LauncherScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const fui::ThemeTokens& theme = screen.theme();
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.normal.foreground = fui::Paint::solid(fui::Color::Black);
  styles.active.background = fui::Paint::solid(fui::Color::LightGray);  // pressed; the label stays readable
  styles.active.foreground = styles.normal.foreground;
  styles.disabled = styles.normal;  // greyOut() does the greying
  const pim::ui::LauncherOrder& order = PIM_SERVICE.settings().navigation.launcher;
  const size_t first = pim::ui::launcherPageStart(page);
  const size_t count = pim::ui::launcherPageLength(order.shownCount, page);
  for (uint8_t i = 0; i < count; ++i) {
    const uint8_t id = order.apps[first + i];
    if (id >= pim::ui::kLauncherAppCount) continue;
    const auto tile = static_cast<LauncherApp>(id);
    const pim::ui::FrameRect r = pim::ui::launcherTile(toFrameRect(content), i);
    const fui::Rect rect{r.x, r.y, r.width, r.height};
    const bool enabled = tileEnabled(tile);
    fui::ButtonProps button;
    button.icon = fui::bitmapFromIcon(*kTiles[id].icon);
    button.action = kActionTile;
    button.value = static_cast<int16_t>(id);
    button.enabled = enabled;
    button.styles = styles;
    button.borderEdges = fui::EdgesNone;
    button.minTouchSize = pim::ui::kMinTouchSize;
    button.padding = fui::Insets{8, 4, kLabelHeight, 4};  // icon in the upper part, label below
    screen.button(button, rect);
    fui::TextStyle label;
    label.font = theme.fontBody;
    label.align = fui::TextAlign::Center;
    screen.target().text(
        fui::Rect{static_cast<int16_t>(rect.x + 4), static_cast<int16_t>(rect.bottom() - kLabelHeight - 8),
                  static_cast<int16_t>(rect.width - 8), kLabelHeight},
        I18n::getInstance().get(kTiles[id].label), label);
    if (!enabled) {  // icon and label; never the action bar's rule below the content
      const auto bottom = std::min<int16_t>(rect.bottom(), content.bottom());
      greyOut(fui::Rect{rect.x, rect.y, rect.width, static_cast<int16_t>(bottom - rect.y)});
    }
  }
}

const char* LauncherScreen::actionLabel(const uint8_t index) const {
  // Short: each action takes a quarter of the bar.
  switch (index) {
    case 0:
      return tr(STR_PIM_PREVIOUS);
    case 1:
      return tr(STR_PIM_RESUME_BOOK);
    case 2:
      return tr(STR_SEARCH);
    default:
      return tr(STR_PIM_NEXT);
  }
}

bool LauncherScreen::actionEnabled(const uint8_t index) const {
  if (index == 0) return page > 0;
  if (index == 3) return page + 1 < pageCount();
  return true;
}

void LauncherScreen::onAction(const uint8_t index) {
  switch (index) {
    case 0:
      turnPage(-1);
      return;
    case 1:
      runButtonAction(pim::ui::ButtonAction::ContinueReading);  // the last book, or the Library
      return;
    case 2:
      runButtonAction(pim::ui::ButtonAction::Search);
      return;
    case 3:
      turnPage(1);
      return;
    default:
      return;
  }
}

bool LauncherScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action == pim::ui::ButtonAction::Launcher) {  // Home here: the first page
    turnPage(-page);
    return true;
  }
  if (action != pim::ui::ButtonAction::Previous && action != pim::ui::ButtonAction::Next) return false;
  turnPage(action == pim::ui::ButtonAction::Next ? 1 : -1);
  return true;
}

void LauncherScreen::onTileEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<LauncherScreen*>(user);
  if (event.value < 0 || event.value >= pim::ui::kLauncherAppCount) return;
  const auto tile = static_cast<LauncherApp>(event.value);
  if (!tileEnabled(tile)) return;
  self->app.clearTapFlash();  // every enabled tile leaves this screen
  self->openTile(tile);
}

void LauncherScreen::openTile(const LauncherApp tile) {
  switch (tile) {
    case LauncherApp::Books:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenBooks);
      return;
    case LauncherApp::Settings:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenSettings);
      return;
    case LauncherApp::Trash:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenTrash);
      return;
    case LauncherApp::Weather:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenWeather);
      return;
    case LauncherApp::Clock:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenClock);
      return;
    case LauncherApp::Calculator:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenCalculator);
      return;
    case LauncherApp::Sync:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenSync);
      return;
    case LauncherApp::Projects:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenProjects);
      return;
    case LauncherApp::Files:
      activityManager.goToFileBrowser();
      return;
#if CROSSPDA_NEWS
    case LauncherApp::News:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenNews);
      return;
#endif
    case LauncherApp::Calendar:
      PimNavigation::openApp(renderer, mappedInput, AppSlot::Calendar);
      return;
    case LauncherApp::Contacts:
      PimNavigation::openApp(renderer, mappedInput, AppSlot::Contacts);
      return;
    case LauncherApp::Tasks:
      PimNavigation::openApp(renderer, mappedInput, AppSlot::Tasks);
      return;
    case LauncherApp::Notes:
      PimNavigation::openApp(renderer, mappedInput, AppSlot::Notes);
      return;
    default:
      return;
  }
}

#endif  // CROSSPDA_PIM
