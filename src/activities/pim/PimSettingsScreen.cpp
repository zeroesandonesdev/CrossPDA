#if CROSSPDA_PIM

#include "PimSettingsScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimButtons.h>
#include <PimDateFormat.h>

#include <cstdio>

#include "NotebookPickerScreen.h"
#include "PimNavigation.h"
#include "PimService.h"
#include "activities/ActivityManager.h"

namespace fui = freeink::ui;
using pim::ui::SettingRow;

namespace {

constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;
constexpr uint32_t kSampleDate = 20251206;  // Saturday 6 December 2025, as in the spec
constexpr size_t kChoiceTextSize = 32;

const char* rowLabel(const SettingRow row) {
  switch (row) {
    case SettingRow::HomeScreen:
      return tr(STR_PIM_HOME_SCREEN);
    case SettingRow::Density:
      return tr(STR_PIM_ROW_SIZE);
    case SettingRow::FullRefresh:
      return tr(STR_PIM_FULL_REFRESH);
    case SettingRow::RefreshEvery:
      return tr(STR_PIM_REFRESH_AFTER);
    case SettingRow::FirstWeekday:
      return tr(STR_PIM_FIRST_DAY);
    case SettingRow::DateOrder:
      return tr(STR_PIM_DATE_ORDER);
    case SettingRow::Templates:
      return tr(STR_PIM_TEMPLATES);
    case SettingRow::Buttons:
      return tr(STR_PIM_BUTTONS);
    case SettingRow::ReaderSettings:
      return tr(STR_PIM_READER_SETTINGS);
    case SettingRow::HomeTap:
      return tr(STR_PIM_HOME_TAP);
    case SettingRow::HomeHold:
      return tr(STR_PIM_HOME_HOLD);
    case SettingRow::LeftTap:
      return tr(STR_PIM_LEFT_TAP);
    case SettingRow::LeftHold:
      return tr(STR_PIM_LEFT_HOLD);
    case SettingRow::RightTap:
      return tr(STR_PIM_RIGHT_TAP);
    case SettingRow::RightHold:
      return tr(STR_PIM_RIGHT_HOLD);
  }
  return "";
}

// Indexed by pim::ui::ButtonAction.
const char* actionLabel(const uint8_t action) {
  switch (static_cast<pim::ui::ButtonAction>(action)) {
    case pim::ui::ButtonAction::None:
      return tr(STR_NONE_OPT);
    case pim::ui::ButtonAction::Today:
      return tr(STR_PIM_TODAY);
    case pim::ui::ButtonAction::Launcher:
      return tr(STR_PIM_LAUNCHER);
    case pim::ui::ButtonAction::Calendar:
      return tr(STR_PIM_CALENDAR);
    case pim::ui::ButtonAction::Contacts:
      return tr(STR_PIM_CONTACTS);
    case pim::ui::ButtonAction::Tasks:
      return tr(STR_PIM_TASKS);
    case pim::ui::ButtonAction::Notes:
      return tr(STR_PIM_NOTES);
    case pim::ui::ButtonAction::QuickNote:
      return tr(STR_PIM_QUICK_NOTE);
    case pim::ui::ButtonAction::ContinueReading:
      return tr(STR_PIM_CONTINUE_READING);
    case pim::ui::ButtonAction::Library:
      return tr(STR_LIBRARY);
    case pim::ui::ButtonAction::Previous:
      return tr(STR_PIM_PREVIOUS);
    case pim::ui::ButtonAction::Next:
      return tr(STR_PIM_NEXT);
    case pim::ui::ButtonAction::JumpToToday:
      return tr(STR_PIM_JUMP_TO_TODAY);
    case pim::ui::ButtonAction::Search:
      return tr(STR_SEARCH);
    case pim::ui::ButtonAction::Sync:
      return tr(STR_PIM_SYNC);
  }
  return "";
}

// The text of choice `index` of `row`, in `buffer` when it has to be built.
const char* choiceLabel(const SettingRow row, const uint8_t index, char (&buffer)[kChoiceTextSize]) {
  if (row >= SettingRow::HomeTap) return actionLabel(index);
  switch (row) {
    case SettingRow::HomeScreen:
      return index == 0 ? tr(STR_PIM_TODAY) : tr(STR_PIM_LAUNCHER);
    case SettingRow::Density: {
      const char* sizes[] = {tr(STR_PIM_SMALL), tr(STR_PIM_MEDIUM), tr(STR_PIM_LARGE)};
      return sizes[index];
    }
    case SettingRow::FullRefresh: {
      const char* modes[] = {tr(STR_PIM_ON_APP_SWITCH), tr(STR_PIM_EVERY_N_CHANGES), tr(STR_PIM_ONLY_WHEN_ASKED)};
      return modes[index];
    }
    case SettingRow::RefreshEvery:
      std::snprintf(buffer, sizeof(buffer), tr(STR_PIM_CHANGES_FORMAT),
                    static_cast<unsigned>(pim::ui::kRefreshEveryChoices[index]));
      return buffer;
    case SettingRow::FirstWeekday:
      return pim::ui::kEnglishDateNames.weekdays[index];  // names stay English (owner decision)
    case SettingRow::DateOrder:
      // A sample date in each order; names stay English (owner decision).
      pim::ui::formatDate(buffer, sizeof(buffer), kSampleDate, pim::ui::DateStyle::Long,
                          static_cast<pim::ui::DateOrder>(index), pim::ui::kEnglishDateNames);
      return buffer;
    default:
      return "";
  }
}

}  // namespace

PimSettingsScreen::PimSettingsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                     const pim::ui::SettingsPage page)
    : PimScreen("PimSettings", renderer, mappedInput, pim::ui::AppSlot::Home), page(page) {}

const char* PimSettingsScreen::title() const {
  return page == pim::ui::SettingsPage::Buttons ? tr(STR_PIM_BUTTONS) : tr(STR_SETTINGS_TITLE);
}

void PimSettingsScreen::onEnterScreen() {
  app.on(kRowAction, &PimSettingsScreen::onRowEvent, this);
  loadTemplatesName();
}

void PimSettingsScreen::buildContent(UiScreen& screen, const fui::Rect /*content*/) {
  const pim::ui::PimSettings& settings = PIM_SERVICE.settings();
  SettingRow rows[pim::ui::kMaxSettingRows];
  const size_t count = pim::ui::settingRows(page, settings, rows);
  fui::ListItem items[pim::ui::kMaxSettingRows];
  char values[pim::ui::kMaxSettingRows][kChoiceTextSize];
  for (size_t i = 0; i < count; ++i) {
    items[i].label = rowLabel(rows[i]);
    items[i].actionValue = static_cast<int16_t>(rows[i]);
    if (pim::ui::settingChoiceCount(rows[i]) > 0) {
      items[i].value = choiceLabel(rows[i], pim::ui::settingChoice(rows[i], settings), values[i]);
    } else if (rows[i] == SettingRow::Templates) {
      items[i].value = templatesName.empty() ? tr(STR_NONE_OPT) : templatesName.c_str();
    } else {
      items[i].value = ">";
    }
  }
  fui::ListProps props;
  props.items = items;
  props.count = static_cast<uint16_t>(count);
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

void PimSettingsScreen::openRow(const SettingRow row) {
  app.clearTapFlash();
  if (row == SettingRow::Buttons) {
    PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenButtonSettings);
    return;
  }
  if (row == SettingRow::ReaderSettings) {
    activityManager.goToSettings();
    return;
  }
  if (row == SettingRow::Templates) {
    pickTemplates();
    return;
  }
  const uint8_t count = pim::ui::settingChoiceCount(row);
  if (count == 0) return;
  // Only Refresh every and Date order build their labels; the popup copies
  // them, so the buffers only live for this call.
  static_assert(3 <= pim::ui::kRefreshEveryChoiceCount, "Date order needs a buffer per choice");
  char buffers[pim::ui::kRefreshEveryChoiceCount][kChoiceTextSize];
  const char* labels[pim::ui::kButtonActionCount];
  for (uint8_t i = 0; i < count; ++i) {
    labels[i] = choiceLabel(row, i, buffers[i < pim::ui::kRefreshEveryChoiceCount ? i : 0]);
  }
  showOptions(rowLabel(row), labels, count, pim::ui::settingChoice(row, PIM_SERVICE.settings()),
              [this, row](const int index) { choose(row, index); });
}

void PimSettingsScreen::choose(const SettingRow row, const int index) {
  if (index < 0 || index >= pim::ui::settingChoiceCount(row)) return;
  pim::ui::PimSettings settings = PIM_SERVICE.settings();
  bool saved = false;
  switch (pim::ui::applySettingChoice(row, static_cast<uint8_t>(index), settings)) {
    case pim::ui::kAreaHome:
      saved = PIM_SERVICE.setHome(settings.home);
      break;
    case pim::ui::kAreaNavigation:
      saved = PIM_SERVICE.setNavigation(settings.navigation);
      break;
    default:
      saved = PIM_SERVICE.setAppearance(settings.appearance);
      break;
  }
  if (!saved) LOG_ERR("PIM", "Setting not saved");
  requestUpdate();
}

void PimSettingsScreen::pickTemplates() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::RecordId current = PIM_SERVICE.settings().items.templatesNotebook;
  // Starts as the current choice, so closing the picker changes nothing.
  auto choice = std::make_shared<pim::RecordId>(current);
  startActivityForResult(
      std::make_unique<NotebookPickerScreen>(renderer, mappedInput, appSlot(), choice, current, true),
      [this, choice](const ActivityResult&) {
        pim::ui::ItemSettings items = PIM_SERVICE.settings().items;
        items.templatesNotebook = *choice;
        if (!PIM_SERVICE.setItems(items)) LOG_ERR("PIM", "Setting not saved");
        loadTemplatesName();
        requestUpdate();
      });
}

void PimSettingsScreen::loadTemplatesName() {
  const pim::Notebook* book =
      PIM_SERVICE.isOpen() ? PIM_SERVICE.store().notebook(PIM_SERVICE.settings().items.templatesNotebook) : nullptr;
  RenderLock lock;
  templatesName = book ? book->name : pim::PString();
}

void PimSettingsScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  static_cast<PimSettingsScreen*>(user)->openRow(static_cast<SettingRow>(event.value));
}

#endif  // CROSSPDA_PIM
