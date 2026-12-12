#if CROSSPDA_PIM

#include "LauncherScreen.h"

#include <FreeInkUIIcon.h>
#include <I18n.h>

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
    {StrId::STR_PIM_CALENDAR, &icon_pim_calendar_40},     {StrId::STR_PIM_CONTACTS, &icon_pim_contacts_40},
    {StrId::STR_PIM_TASKS, &icon_pim_tasks_40},           {StrId::STR_PIM_NOTES, &icon_pim_notes_40},
    {StrId::STR_PIM_WEATHER, &icon_pim_weather_40},       {StrId::STR_CLOCK, &icon_pim_clock_40},
    {StrId::STR_PIM_CALCULATOR, &icon_pim_calculator_40}, {StrId::STR_PIM_BOOKS, &icon_pim_books_40},
    {StrId::STR_PIM_TRASH, &icon_pim_trash_40},           {StrId::STR_SETTINGS_TITLE, &icon_pim_settings_40},
    {StrId::STR_PIM_SYNC, &icon_pim_sync_app_40},         {StrId::STR_PIM_FILES, &icon_pim_files_40},
};
static_assert(sizeof(kTiles) / sizeof(kTiles[0]) == pim::ui::kLauncherAppCount, "one tile per launcher app");

pim::ui::FrameRect toFrameRect(const fui::Rect& r) { return {r.x, r.y, r.width, r.height}; }

}  // namespace

LauncherScreen::LauncherScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimScreen("PimLauncher", renderer, mappedInput, AppSlot::Home) {}

const char* LauncherScreen::title() const { return tr(STR_PIM_LAUNCHER); }

bool LauncherScreen::isHomeActivity() const {
  return PIM_SERVICE.settings().home.home == pim::ui::HomeScreen::Launcher;
}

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
      return true;
    default:  // Sync: no partner yet
      return false;
  }
}

void LauncherScreen::onEnterScreen() { app.on(kActionTile, &LauncherScreen::onTileEvent, this); }

void LauncherScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const fui::ThemeTokens& theme = screen.theme();
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.normal.foreground = fui::Paint::solid(fui::Color::Black);
  styles.active.background = fui::Paint::solid(fui::Color::LightGray);  // pressed; the label stays readable
  styles.active.foreground = styles.normal.foreground;
  styles.disabled = styles.normal;  // greyOut() does the greying
  for (uint8_t i = 0; i < pim::ui::kLauncherAppCount; ++i) {
    const auto tile = static_cast<LauncherApp>(i);
    const pim::ui::FrameRect r = pim::ui::launcherTile(toFrameRect(content), i);
    const fui::Rect rect{r.x, r.y, r.width, r.height};
    const bool enabled = tileEnabled(tile);
    fui::ButtonProps button;
    button.icon = fui::bitmapFromIcon(*kTiles[i].icon);
    button.action = kActionTile;
    button.value = static_cast<int16_t>(i);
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
        I18n::getInstance().get(kTiles[i].label), label);
    if (!enabled) greyOut(rect);  // icon and label
  }
}

const char* LauncherScreen::actionLabel(const uint8_t index) const {
  // Short: each action takes a quarter of the bar.
  return index == 0 ? tr(STR_PIM_RESUME_BOOK) : index == 1 ? tr(STR_LIBRARY) : tr(STR_SEARCH);
}

void LauncherScreen::onAction(const uint8_t index) {
  constexpr pim::ui::ButtonAction kActions[] = {pim::ui::ButtonAction::ContinueReading, pim::ui::ButtonAction::Library,
                                                pim::ui::ButtonAction::Search};
  if (index < 3) runButtonAction(kActions[index]);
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
      activityManager.goToBooks();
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
    case LauncherApp::Files:
      activityManager.goToFileBrowser();
      return;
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
