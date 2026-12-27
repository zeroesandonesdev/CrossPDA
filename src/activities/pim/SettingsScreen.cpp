#if CROSSPDA_PIM

#include "SettingsScreen.h"

#include <I18n.h>

#include "PimNavigation.h"
#include "SettingsSectionScreen.h"
#include "activities/settings/SettingsSection.h"

namespace fui = freeink::ui;

namespace {
// The tree of design D40: CrossPoint's sections (by SettingsSection) and the
// organiser's pages, in the owner's order.
struct TopRow {
  SettingsSection section;  // End: an organiser page
  PimNavigation::ScreenKind page;
};
constexpr TopRow kRows[] = {
    {SettingsSection::General, PimNavigation::kScreenSettingsSection},
    {SettingsSection::Display, PimNavigation::kScreenSettingsSection},
    {SettingsSection::Reader, PimNavigation::kScreenSettingsSection},
    {SettingsSection::Controls, PimNavigation::kScreenSettingsSection},
    {SettingsSection::Library, PimNavigation::kScreenSettingsSection},
    {SettingsSection::End, PimNavigation::kScreenOrganiserSettings},
    {SettingsSection::End, PimNavigation::kScreenWeatherSettings},
    {SettingsSection::End, PimNavigation::kScreenSecuritySettings},
    {SettingsSection::End, PimNavigation::kScreenSyncSettings},
    {SettingsSection::Network, PimNavigation::kScreenSettingsSection},
};
constexpr size_t kRowCount = sizeof(kRows) / sizeof(kRows[0]);
static_assert(kRowCount == SETTINGS_SECTION_COUNT + 4, "every section once, then the organiser's four pages");

const char* rowLabel(const TopRow& row) {
  switch (row.page) {
    case PimNavigation::kScreenOrganiserSettings:
      return tr(STR_PIM_ORGANISER);
    case PimNavigation::kScreenWeatherSettings:
      return tr(STR_PIM_WEATHER);
    case PimNavigation::kScreenSecuritySettings:
      return tr(STR_PIM_SECURITY);
    case PimNavigation::kScreenSyncSettings:
      return tr(STR_PIM_SYNC);
    default:
      return SettingsSectionScreen::sectionTitle(row.section);
  }
}
}  // namespace

SettingsScreen::SettingsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimScreen("PimSettingsTop", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* SettingsScreen::title() const { return tr(STR_SETTINGS_TITLE); }

void SettingsScreen::onEnterScreen() { app.on(kRowAction, &SettingsScreen::onRowEvent, this); }

void SettingsScreen::buildContent(UiScreen& screen, const fui::Rect /*content*/) {
  fui::ListItem items[kRowCount];
  for (size_t i = 0; i < kRowCount; ++i) {
    items[i].label = rowLabel(kRows[i]);
    items[i].value = ">";
    items[i].actionValue = static_cast<int16_t>(i);
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(kRowCount);
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = screen.theme().bodyText;
  props.valueText = screen.theme().bodyText;
  props.rowHeight = pim::ui::kMinTouchSize;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.list(props);
}

void SettingsScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<SettingsScreen*>(user);
  if (event.value < 0 || static_cast<size_t>(event.value) >= kRowCount) return;
  self->app.clearTapFlash();
  const TopRow& row = kRows[event.value];
  if (row.section == SettingsSection::End) {
    PimNavigation::openScreen(self->renderer, self->mappedInput, row.page);
    return;
  }
  PimNavigation::openScreen(self->renderer, self->mappedInput, PimNavigation::kScreenSettingsSection,
                            PimNavigation::settingsAnchor(static_cast<uint8_t>(row.section), 0));
}

#endif  // CROSSPDA_PIM
