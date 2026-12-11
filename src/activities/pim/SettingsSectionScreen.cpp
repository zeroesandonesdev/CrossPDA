#if CROSSPDA_PIM

#include "SettingsSectionScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimFrameLayout.h>

#include <algorithm>
#include <cstdio>

#include "PimNavigation.h"

namespace fui = freeink::ui;

namespace {
constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;
}  // namespace

SettingsSectionScreen::SettingsSectionScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                             const SettingsSection section, const ControlsGroup group)
    : PimScreen("PimSettingsSection", renderer, mappedInput, pim::ui::AppSlot::Home),
      section(section < SettingsSection::End ? section : SettingsSection::General),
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
  stale = false;
  const std::vector<SettingInfo>& settings = rows.rows();
  if (settings.size() > kMaxRows && rowsChanged) {
    LOG_ERR("PIM", "Settings: %u rows, %u shown", static_cast<unsigned>(settings.size()),
            static_cast<unsigned>(kMaxRows));
  }
  RenderLock lock;
  snprintf(heading, sizeof(heading), "%s", rows.title());
  shownCount = static_cast<uint8_t>(std::min(settings.size(), kMaxRows));
  for (size_t i = 0; i < shownCount; ++i) {
    const SettingInfo& setting = settings[i];
    shown[i].label = I18N.get(setting.nameId);
    if (SettingsRows::isCheckbox(setting)) {
      snprintf(shown[i].value, kValueSize, "%s", SettingsRows::isChecked(setting) ? tr(STR_STATE_ON) : tr(STR_STATE_OFF));
      continue;
    }
    const std::string text = SettingsRows::settingValueText(setting);
    snprintf(shown[i].value, kValueSize, "%s", text.empty() && setting.type == SettingType::ACTION ? ">" : text.c_str());
  }
  pageCount = static_cast<uint16_t>(std::max(1, (shownCount + rowsPerPage - 1) / rowsPerPage));
  if (page >= pageCount) page = static_cast<uint16_t>(pageCount - 1);
  if (rowsChanged.exchange(false)) rowsDrawn = false;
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
  startActivityForResult(std::move(activity), [this, resultHandler = std::move(resultHandler)](
                                                  const ActivityResult& result) {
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
  self->rows.activate(event.value);
  self->stale = true;
}

#endif  // CROSSPDA_PIM
