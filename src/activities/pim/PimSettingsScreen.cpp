#if CROSSPDA_PIM

#include "PimSettingsScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimButtons.h>
#include <PimDateFormat.h>

#include <algorithm>
#include <cstdio>
#include <memory>

#include "NotebookPickerScreen.h"
#include "PimNavigation.h"
#include "PimService.h"

namespace fui = freeink::ui;
using pim::ui::SettingRow;

namespace {

constexpr int16_t kRowHeight = pim::ui::kMinTouchSize;
constexpr uint32_t kSampleDate = 20251206;  // Saturday 6 December 2025, as in the spec
constexpr size_t kMaxWordLists = 8;

const char* labelOf(const SettingRow row) {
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
      return tr(STR_PIM_ORGANISER_BUTTONS);
    case SettingRow::Typing:
      return tr(STR_PIM_TYPING);
    case SettingRow::WordList:
      return tr(STR_PIM_WORD_LIST);
    case SettingRow::AutoCapitalise:
      return tr(STR_PIM_AUTO_CAPITALISE);
    case SettingRow::DoubleSpaceStop:
      return tr(STR_PIM_DOUBLE_SPACE_STOP);
    case SettingRow::LearnedWords:
      return tr(STR_PIM_LEARNED_WORDS);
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

// A word list's name: the two English lists by name, others as their file.
const char* wordListLabel(const pim::PString& name) {
  if (name == "en-GB") return tr(STR_PIM_ENGLISH_UK);
  if (name == "en-US") return tr(STR_PIM_ENGLISH_US);
  return name.c_str();
}

// The text of choice `index` of `row`, in `buffer` when it has to be built.
const char* choiceText(const SettingRow row, const uint8_t index, char (&buffer)[PimSettingsScreen::kChoiceTextSize]) {
  if (row >= SettingRow::HomeTap && row <= SettingRow::RightHold) return actionLabel(index);
  switch (row) {
    case SettingRow::AutoCapitalise:
    case SettingRow::DoubleSpaceStop:
      return index == 0 ? tr(STR_STATE_ON) : tr(STR_STATE_OFF);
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

const char* PimSettingsScreen::rowLabel(const SettingRow row) { return labelOf(row); }

const char* PimSettingsScreen::currentChoice(const SettingRow row, char (&buffer)[kChoiceTextSize]) {
  return choiceText(row, pim::ui::settingChoice(row, PIM_SERVICE.settings()), buffer);
}

bool PimSettingsScreen::openPage(GfxRenderer& renderer, MappedInputManager& mappedInput, const SettingRow row) {
  switch (row) {
    case SettingRow::Buttons:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenButtonSettings);
      return true;
    case SettingRow::Typing:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenTypingSettings);
      return true;
    case SettingRow::LearnedWords:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenLearnedWords);
      return true;
    default:
      return false;
  }
}

void PimSettingsScreen::showChoices(PimScreen& screen, const SettingRow row, std::function<void(int)> onChoice) {
  const uint8_t count = pim::ui::settingChoiceCount(row);
  if (count == 0) return;
  // Only Refresh every and Date order build their labels; the popup copies
  // them, so the buffers only live for this call.
  static_assert(3 <= pim::ui::kRefreshEveryChoiceCount, "Date order needs a buffer per choice");
  char buffers[pim::ui::kRefreshEveryChoiceCount][kChoiceTextSize];
  const char* labels[pim::ui::kButtonActionCount];
  for (uint8_t i = 0; i < count; ++i) {
    labels[i] = choiceText(row, i, buffers[i < pim::ui::kRefreshEveryChoiceCount ? i : 0]);
  }
  screen.showOptions(labelOf(row), labels, count, pim::ui::settingChoice(row, PIM_SERVICE.settings()),
                     std::move(onChoice));
}

PimSettingsScreen::PimSettingsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                     const pim::ui::SettingsPage page)
    : PimScreen("PimSettings", renderer, mappedInput, pim::ui::AppSlot::Home), page(page) {}

const char* PimSettingsScreen::title() const {
  switch (page) {
    case pim::ui::SettingsPage::Buttons:
      return tr(STR_PIM_ORGANISER_BUTTONS);
    case pim::ui::SettingsPage::Typing:
      return tr(STR_PIM_TYPING);
    case pim::ui::SettingsPage::Main:
      break;
  }
  return tr(STR_PIM_ORGANISER);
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
  char values[pim::ui::kMaxSettingRows][PimSettingsScreen::kChoiceTextSize];
  for (size_t i = 0; i < count; ++i) {
    items[i].label = labelOf(rows[i]);
    items[i].actionValue = static_cast<int16_t>(rows[i]);
    if (pim::ui::settingChoiceCount(rows[i]) > 0) {
      items[i].value = choiceText(rows[i], pim::ui::settingChoice(rows[i], settings), values[i]);
    } else if (rows[i] == SettingRow::Templates) {
      items[i].value = templatesName.empty() ? tr(STR_NONE_OPT) : templatesName.c_str();
    } else if (rows[i] == SettingRow::WordList) {
      items[i].value = wordListLabel(settings.typing.wordList);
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
  if (openPage(renderer, mappedInput, row)) return;
  if (row == SettingRow::Templates) {
    pickTemplates();
    return;
  }
  if (row == SettingRow::WordList) {
    pickWordList();
    return;
  }
  showChoices(*this, row, [this, row](const int index) {
    saveChoice(row, index);
    requestUpdate();
  });
}

void PimSettingsScreen::saveChoice(const SettingRow row, const int index) {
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
    case pim::ui::kAreaSecurity:
      saved = PIM_SERVICE.setTyping(settings.typing);
      break;
    default:
      saved = PIM_SERVICE.setAppearance(settings.appearance);
      break;
  }
  if (!saved) LOG_ERR("PIM", "Setting not saved");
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

// The lists found in /CrossPDA/words, and the chosen one even if its file is
// gone, so the popup always shows the current choice.
void PimSettingsScreen::pickWordList() {
  if (!PIM_SERVICE.isOpen()) return;
  pim::PVector<pim::PString> found;
  PIM_SERVICE.wordLists(found);
  const pim::PString& current = PIM_SERVICE.settings().typing.wordList;
  if (std::find(found.begin(), found.end(), current) == found.end()) found.insert(found.begin(), current);
  if (found.size() > kMaxWordLists) found.resize(kMaxWordLists);
  const char* labels[kMaxWordLists];
  int chosen = 0;
  for (size_t i = 0; i < found.size(); ++i) {
    labels[i] = wordListLabel(found[i]);
    if (found[i] == current) chosen = static_cast<int>(i);
  }
  auto names = std::make_shared<pim::PVector<pim::PString>>(std::move(found));
  showOptions(tr(STR_PIM_WORD_LIST), labels, static_cast<uint8_t>(names->size()), chosen,
              [this, names](const int index) {
                if (index < 0 || index >= static_cast<int>(names->size())) return;
                pim::ui::TypingSettings typing = PIM_SERVICE.settings().typing;
                typing.wordList = (*names)[index];
                if (!PIM_SERVICE.setTyping(typing)) LOG_ERR("PIM", "Setting not saved");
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
