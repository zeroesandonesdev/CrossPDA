#if CROSSPDA_PIM

#include "SettingsSectionScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimFrameLayout.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "PimNavigation.h"
#include "PimSettingsScreen.h"
#include "SettingsList.h"

namespace fui = freeink::ui;

namespace {
constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;

// CrossPoint rows whose choices are the owner's lists (design D40).
enum Limited : uint8_t { kNotLimited, kShortPower, kDoublePower, kNextGesture, kPreviousGesture };
using CPS = CrossPointSettings;
// Stored values, in the owner's order.
constexpr uint8_t kPowerValues[] = {CPS::PWR_FRONTLIGHT, CPS::SLEEP,       CPS::PAGE_TURN,
                                    CPS::FORCE_REFRESH,  CPS::PWR_CONFIRM, CPS::IGNORE};
constexpr uint8_t kGestureValues[] = {CPS::TAP_ONLY, CPS::SWIPE_ONLY, CPS::TAP_AND_SWIPE,
                                      CPS::PAGE_TURN_GESTURE_DISABLED};
constexpr size_t kMaxLimited = sizeof(kPowerValues);

uint8_t limitedOf(const SettingInfo& setting) {
  if (setting.key == nullptr) return kNotLimited;
  if (std::strcmp(setting.key, "shortPwrBtn") == 0) return kShortPower;
  if (std::strcmp(setting.key, "doublePwrBtn") == 0) return kDoublePower;
  if (std::strcmp(setting.key, "pageTurnGesture") == 0) return kNextGesture;
  if (std::strcmp(setting.key, "previousPageGesture") == 0) return kPreviousGesture;
  return kNotLimited;
}

bool isPower(const uint8_t limited) { return limited == kShortPower || limited == kDoublePower; }

uint8_t& storedValue(const uint8_t limited) {
  switch (limited) {
    case kShortPower:
      return SETTINGS.shortPwrBtn;
    case kDoublePower:
      return SETTINGS.doublePwrBtn;
    case kNextGesture:
      return SETTINGS.pageTurnGesture;
    default:
      return SETTINGS.previousPageGesture;
  }
}

const char* limitedLabel(const uint8_t limited, const uint8_t value) {
  if (isPower(limited)) {
    switch (value) {
      case CPS::PWR_FRONTLIGHT:
        return tr(STR_PIM_TOGGLE_FRONTLIGHT);
      case CPS::SLEEP:
        return tr(STR_SLEEP);
      case CPS::PAGE_TURN:
        return tr(STR_PIM_NEXT_PAGE);
      case CPS::FORCE_REFRESH:
        return tr(STR_PIM_REFRESH_SCREEN);
      case CPS::PWR_CONFIRM:
        return tr(STR_CONFIRM);
      case CPS::IGNORE:
        return tr(STR_NONE_OPT);
      default:
        return nullptr;
    }
  }
  switch (value) {
    case CPS::TAP_ONLY:
      return tr(STR_PIM_TAP);
    case CPS::SWIPE_ONLY:
      return tr(STR_PIM_SWIPE);
    case CPS::TAP_AND_SWIPE:
      return tr(STR_PIM_TAP_OR_SWIPE);
    case CPS::PAGE_TURN_GESTURE_DISABLED:
      return tr(STR_NONE_OPT);
    default:
      return nullptr;
  }
}

// The owner's values this board offers, in order.
size_t limitedValues(const uint8_t limited, uint8_t (&out)[kMaxLimited]) {
  if (!isPower(limited)) {
    for (size_t i = 0; i < sizeof(kGestureValues); ++i) out[i] = kGestureValues[i];
    return sizeof(kGestureValues);
  }
  const std::vector<ShortPowerButtonOption> options =
      limited == kShortPower ? shortPowerButtonOptions() : doublePowerButtonOptions();
  size_t count = 0;
  for (const uint8_t value : kPowerValues) {
    for (const ShortPowerButtonOption& option : options) {
      if (option.value == value) {
        out[count++] = value;
        break;
      }
    }
  }
  return count;
}
}  // namespace

const char* SettingsSectionScreen::sectionTitle(const SettingsSection section) {
  if (section == SettingsSection::Display) return tr(STR_PIM_DEVICE_DISPLAY);
  return I18N.get(SETTINGS_SECTION_TITLES[static_cast<size_t>(
      section < SettingsSection::End ? section : SettingsSection::General)]);
}

SettingsSectionScreen::SettingsSectionScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                             const SettingsSection section, const ControlsGroup group)
    : PimScreen("PimSettingsSection", renderer, mappedInput, pim::ui::AppSlot::Today),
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
  const char* title = rows.title();
  if (group == ControlsGroup::Root) title = sectionTitle(section);
  if (group == ControlsGroup::Touch) title = tr(STR_PIM_SCREEN_GESTURES);
  snprintf(heading, sizeof(heading), "%s", title);
  shownCount = 0;
  // By what they affect (D37): Typing beside Keyboard layouts;
  // Date order and First weekday after Clock (before the update rows);
  // Organiser buttons beside Home Button Gestures.
  bool datesAdded = !general;
  bool typingAdded = !general;
  bool buttonsAdded = !controls;
  // The status bar position after Customise Status Bar.
  bool barAdded = section != SettingsSection::Reader;
  for (size_t i = 0; i < settings.size(); ++i) {
    const SettingInfo& setting = settings[i];
    if (!datesAdded &&
        (isAction(setting, SettingAction::CheckForUpdates) || isAction(setting, SettingAction::SdFirmwareUpdate) ||
         isAction(setting, SettingAction::About))) {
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
    if (!barAdded && isAction(setting, SettingAction::CustomiseStatusBar)) {
      addOrganiserRow(SettingRow::ReadingBarPosition);
      barAdded = true;
    }
  }
  if (!barAdded) addOrganiserRow(SettingRow::ReadingBarPosition);
  if (!datesAdded) {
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
  row.limited = limitedOf(setting);
  if (setting.type == SettingType::ACTION && setting.action == SettingAction::ControlsTouch) {
    row.label = tr(STR_PIM_SCREEN_GESTURES);
  }
  if (row.limited != kNotLimited) {
    // A value from CrossPoint's longer list keeps CrossPoint's name.
    const char* label = limitedLabel(row.limited, storedValue(row.limited));
    if (label != nullptr) {
      snprintf(row.value, kValueSize, "%s", label);
      return;
    }
  }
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
  row.limited = kNotLimited;
  row.organiser = organiser;
  row.label = PimSettingsScreen::rowLabel(organiser);
  char buffer[PimSettingsScreen::kChoiceTextSize];
  snprintf(row.value, kValueSize, "%s",
           pim::ui::settingChoiceCount(organiser) > 0 ? PimSettingsScreen::currentChoice(organiser, buffer) : ">");
}

void SettingsSectionScreen::openOrganiserRow(const pim::ui::SettingRow row) {
  if (PimSettingsScreen::openPage(renderer, mappedInput, row)) return;
  PimSettingsScreen::showChoices(*this, row, [this, row](const int index) {
    PimSettingsScreen::saveChoice(row, index);
    stale = true;
  });
}

void SettingsSectionScreen::openLimitedRow(const SettingInfo& setting, const uint8_t limited) {
  uint8_t values[kMaxLimited];
  const size_t count = limitedValues(limited, values);
  const char* labels[kMaxLimited];
  int current = -1;
  for (size_t i = 0; i < count; ++i) {
    labels[i] = limitedLabel(limited, values[i]);
    if (values[i] == storedValue(limited)) current = static_cast<int>(i);
  }
  std::array<uint8_t, kMaxLimited> chosen{};
  std::copy(values, values + count, chosen.begin());
  showOptions(I18N.get(setting.nameId), labels, static_cast<uint8_t>(count), current < 0 ? 0 : current,
              [this, limited, chosen, count](const int index) {
                if (index < 0 || static_cast<size_t>(index) >= count) return;
                storedValue(limited) = chosen[index];
                SETTINGS.saveToFile();
                rows.rebuildSettings();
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
  if (activity) activity->useOrganiserLook();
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
  if (row.source >= 0 && row.limited != kNotLimited) {
    self->openLimitedRow(self->rows.rows()[row.source], row.limited);
  } else if (row.source >= 0) {
    self->rows.activate(row.source);
  } else {
    self->openOrganiserRow(row.organiser);
  }
  self->stale = true;
}

#endif  // CROSSPDA_PIM
