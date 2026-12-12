#if CROSSPDA_PIM

#include "SettingsScreen.h"

#include <I18n.h>

#include "PimNavigation.h"
#include "activities/settings/SettingsSection.h"

namespace fui = freeink::ui;

namespace {
constexpr size_t kRowCount = SETTINGS_SECTION_COUNT + 1;  // the sections, then Organiser
}  // namespace

SettingsScreen::SettingsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimScreen("PimSettingsTop", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* SettingsScreen::title() const { return tr(STR_SETTINGS_TITLE); }

void SettingsScreen::onEnterScreen() { app.on(kRowAction, &SettingsScreen::onRowEvent, this); }

void SettingsScreen::buildContent(UiScreen& screen, const fui::Rect /*content*/) {
  fui::ListItem items[kRowCount];
  for (size_t i = 0; i < kRowCount; ++i) {
    items[i].label = i < SETTINGS_SECTION_COUNT ? I18N.get(SETTINGS_SECTION_TITLES[i]) : tr(STR_PIM_ORGANISER);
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
  if (static_cast<size_t>(event.value) == SETTINGS_SECTION_COUNT) {
    PimNavigation::openScreen(self->renderer, self->mappedInput, PimNavigation::kScreenOrganiserSettings);
    return;
  }
  PimNavigation::openScreen(self->renderer, self->mappedInput, PimNavigation::kScreenSettingsSection,
                            PimNavigation::settingsAnchor(static_cast<uint8_t>(event.value), 0));
}

#endif  // CROSSPDA_PIM
