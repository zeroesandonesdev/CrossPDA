#if CROSSPDA_PIM

#include "SettingsSectionScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimFrameLayout.h>

#include <algorithm>
#include <cstdio>

#include "PimNavigation.h"
#include "PimSettingsScreen.h"

namespace fui = freeink::ui;

namespace {
constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;
}  // namespace

SettingsSectionScreen::SettingsSectionScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                             const SettingsSection section, const ControlsGroup group)
    : PimScreen("PimSettingsSection", renderer, mappedInput, pim::ui::AppSlot::Home),
      section(section < SettingsSection::End ? section : SettingsSection::General),
      group(group),
      rows(renderer, mappedInput, choicePopup(), *this, this->section, group) {}

void SettingsSectionScreen::onEnterScreen() {
  app.on(kRowAction, &SettingsSectionScreen::onRowEvent, this);
  const pim::ui::PimFrame frame = pim::ui::pimFrame(static_cast<int16_t>(renderer.getScreenWidth()),
                                                    static_cast<int16_t>(renderer.getScreenHeight()));
  rowsPerPage = static_cast<uint8_t>(std::clamp<int>(frame.content.height / kRowHeight, 1, kMaxRowsPerPage));
  rows.onEnter();
  copyRows();
}

void SettingsSectionScreen::copyRows() {
  using pim::ui::SettingRow;
  stale = false;
  const std::vector<SettingInfo>& settings = rows.rows();
  const bool general = section == SettingsSection::General;
  const bool controls = section == SettingsSection::Controls && group == ControlsGroup::Root;
  const auto isAction = [](const SettingInfo& setting, const SettingAction action) {
    return setting.type == SettingType::ACTION && setting.action == action;
  };
  RenderLock lock;
  snprintf(heading, sizeof(heading), "%s", rows.title());
  shownCount = 0;
  // By what they affect (D37): Typing beside Keyboard layouts; Home screen,
  // Date order and First weekday after Clock (before the update rows);
  // Organiser buttons beside Home Button Gestures.
  bool datesAdded = !general;
  bool typingAdded = !general;
  bool buttonsAdded = !controls;
  // The reading strip after Customise Status Bar.
  bool stripAdded = section != SettingsSection::Reader;
  for (size_t i = 0; i < settings.size(); ++i) {
    const SettingInfo& setting = settings[i];
    if (!datesAdded &&
        (isAction(setting, SettingAction::CheckForUpdates) || isAction(setting, SettingAction::SdFirmwareUpdate) ||
         isAction(setting, SettingAction::About))) {
      addOrganiserRow(SettingRow::HomeScreen);
      addOrganiserRow(SettingRow::DateOrder);
      addOrganiserRow(SettingRow::FirstWeekday);
      datesAdded = true;
    }
    addCrossPointRow(i, setting);
    if (!typingAdded && isAction(setting, SettingAction::KeyboardLayouts)) {
      addOrganiserRow(SettingRow::Typing);
      typingAdded = true;
    }
    if (!buttonsAdded && isAction(setting, SettingAction::HomeButton)) {
      addOrganiserRow(SettingRow::Buttons);
      buttonsAdded = true;
    }
    if (!stripAdded && isAction(setting, SettingAction::CustomiseStatusBar)) {
      addOrganiserRow(SettingRow::ReadingStrip);
      stripAdded = true;
    }
  }
  if (!stripAdded) addOrganiserRow(SettingRow::ReadingStrip);
  if (!datesAdded) {
    addOrganiserRow(SettingRow::HomeScreen);
    addOrganiserRow(SettingRow::DateOrder);
    addOrganiserRow(SettingRow::FirstWeekday);
  }
  if (!typingAdded) addOrganiserRow(SettingRow::Typing);
  if (!buttonsAdded) addOrganiserRow(SettingRow::Buttons);
  pageCount = static_cast<uint16_t>(std::max(1, (shownCount + rowsPerPage - 1) / rowsPerPage));
  if (page >= pageCount) page = static_cast<uint16_t>(pageCount - 1);
  if (rowsChanged.exchange(false)) rowsDrawn = false;
}

void SettingsSectionScreen::addCrossPointRow(const size_t index, const SettingInfo& setting) {
  if (shownCount >= kMaxRows) {
    if (rowsChanged) LOG_ERR("PIM", "Settings: row %u not shown", static_cast<unsigned>(index));
    return;
  }
  Row& row = shown[shownCount++];
  row.source = static_cast<int16_t>(index);
  row.label = I18N.get(setting.nameId);
  if (SettingsRows::isCheckbox(setting)) {
    snprintf(row.value, kValueSize, "%s", SettingsRows::isChecked(setting) ? tr(STR_STATE_ON) : tr(STR_STATE_OFF));
    return;
  }
  const std::string text = SettingsRows::settingValueText(setting);
  snprintf(row.value, kValueSize, "%s", text.empty() && setting.type == SettingType::ACTION ? ">" : text.c_str());
}

void SettingsSectionScreen::addOrganiserRow(const pim::ui::SettingRow organiser) {
  if (shownCount >= kMaxRows) {
    if (rowsChanged) LOG_ERR("PIM", "Settings: organiser row %u not shown", static_cast<unsigned>(organiser));
    return;
  }
  Row& row = shown[shownCount++];
  row.source = -1;
  row.organiser = organiser;
  row.label = PimSettingsScreen::rowLabel(organiser);
  char buffer[PimSettingsScreen::kChoiceTextSize];
  // The reading strip row opens a page but shows On or Off.
  const bool showsChoice = pim::ui::settingChoiceCount(organiser) > 0 || organiser == pim::ui::SettingRow::ReadingStrip;
  snprintf(row.value, kValueSize, "%s", showsChoice ? PimSettingsScreen::currentChoice(organiser, buffer) : ">");
}

void SettingsSectionScreen::openOrganiserRow(const pim::ui::SettingRow row) {
  if (PimSettingsScreen::openPage(renderer, mappedInput, row)) return;
  PimSettingsScreen::showChoices(*this, row, [this, row](const int index) {
    PimSettingsScreen::saveChoice(row, index);
    stale = true;
  });
}

void SettingsSectionScreen::loop() {
  PimScreen::loop();
  if (!stale) return;
  copyRows();
  PimScreen::requestUpdate();
}

void SettingsSectionScreen::requestUpdate(bool /*immediate*/) { stale = true; }

void SettingsSectionScreen::buildContent(UiScreen& screen, const fui::Rect /*content*/) {
  rowsDrawn = true;
  const size_t first = static_cast<size_t>(page) * rowsPerPage;
  const size_t end = std::min<size_t>(shownCount, first + rowsPerPage);
  fui::ListItem items[kMaxRowsPerPage];
  for (size_t i = first; i < end; ++i) {
    fui::ListItem& item = items[i - first];
    item.label = shown[i].label;
    item.value = shown[i].value[0] != '\0' ? shown[i].value : nullptr;
    item.actionValue = static_cast<int16_t>(i);  // the whole list's index
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(end - first);
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = screen.theme().bodyText;
  props.valueText = screen.theme().bodyText;
  props.rowHeight = kRowHeight;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::LightGray);
  props.scrollIndicator = false;
  screen.list(props);
}

void SettingsSectionScreen::startSettingsChild(std::unique_ptr<Activity>&& activity,
                                               ActivityResultHandler resultHandler) {
  app.clearTapFlash();
  // The child may change a value shown here; ActivityManager's redraw on
  // return bypasses requestUpdate() above.
  startActivityForResult(std::move(activity),
                         [this, resultHandler = std::move(resultHandler)](const ActivityResult& result) {
                           stale = true;
                           if (resultHandler) resultHandler(result);
                         });
}

void SettingsSectionScreen::openControlsGroup(const ControlsGroup group) {
  app.clearTapFlash();
  PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenSettingsSection,
                            PimNavigation::settingsAnchor(static_cast<uint8_t>(section), static_cast<uint8_t>(group)));
}

const char* SettingsSectionScreen::actionLabel(const uint8_t index) const {
  return index == 0 ? tr(STR_PIM_PREVIOUS) : tr(STR_PIM_NEXT);
}

void SettingsSectionScreen::onAction(const uint8_t index) { turnPage(index == 0 ? -1 : 1); }

bool SettingsSectionScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action == pim::ui::ButtonAction::Previous || action == pim::ui::ButtonAction::Next) {
    turnPage(action == pim::ui::ButtonAction::Next ? 1 : -1);
    return true;
  }
  return false;
}

void SettingsSectionScreen::turnPage(const int delta) {
  const int next = page + delta;
  if (next < 0 || next >= pageCount) return;
  {
    RenderLock lock;
    page = static_cast<uint16_t>(next);
  }
  app.clearTapFlash();
  PimScreen::requestUpdate();
}

void SettingsSectionScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<SettingsSectionScreen*>(user);
  if (!self->rowsDrawn || self->rowsChanged || event.value < 0 || event.value >= self->shownCount) return;
  self->app.clearTapFlash();
  const Row& row = self->shown[event.value];
  if (row.source >= 0) {
    self->rows.activate(row.source);
  } else {
    self->openOrganiserRow(row.organiser);
  }
  self->stale = true;
}

#endif  // CROSSPDA_PIM
