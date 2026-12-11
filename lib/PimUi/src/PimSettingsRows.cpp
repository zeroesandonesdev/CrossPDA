#include "PimSettingsRows.h"

#include <cassert>
#include <cstdlib>

#include "PimButtons.h"

namespace pim::ui {

namespace {

static_assert(static_cast<uint8_t>(SettingRow::RightHold) - static_cast<uint8_t>(SettingRow::HomeTap) + 1 ==
                  kPimButtonCount * kPressCount,
              "button rows go Home, Left, Right, each tap then hold");

bool isButtonRow(const SettingRow row) { return row >= SettingRow::HomeTap && row <= SettingRow::RightHold; }

PimButton buttonOf(const SettingRow row) {
  return static_cast<PimButton>((static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::HomeTap)) / 2);
}

Press pressOf(const SettingRow row) {
  return static_cast<Press>((static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::HomeTap)) % 2);
}

}  // namespace

size_t settingRows(const SettingsPage page, const PimSettings& settings, SettingRow (&out)[kMaxSettingRows]) {
  size_t count = 0;
  if (page == SettingsPage::Buttons) {
    for (uint8_t row = static_cast<uint8_t>(SettingRow::HomeTap); row <= static_cast<uint8_t>(SettingRow::RightHold);
         ++row) {
      out[count++] = static_cast<SettingRow>(row);
    }
    return count;
  }
  if (page == SettingsPage::Typing) {
    out[count++] = SettingRow::WordList;
    out[count++] = SettingRow::AutoCapitalise;
    out[count++] = SettingRow::DoubleSpaceStop;
    out[count++] = SettingRow::LearnedWords;
    return count;
  }
  out[count++] = SettingRow::HomeScreen;
  out[count++] = SettingRow::Density;
  out[count++] = SettingRow::FullRefresh;
  if (settings.appearance.fullRefresh == FullRefresh::EveryNChanges) out[count++] = SettingRow::RefreshEvery;
  out[count++] = SettingRow::FirstWeekday;
  out[count++] = SettingRow::DateOrder;
  out[count++] = SettingRow::Templates;
  out[count++] = SettingRow::Buttons;
  out[count++] = SettingRow::Typing;
  out[count++] = SettingRow::ReaderSettings;
  assert(count <= kMaxSettingRows);
  return count;
}

uint8_t settingChoiceCount(const SettingRow row) {
  if (isButtonRow(row)) return kButtonActionCount;
  switch (row) {
    case SettingRow::HomeScreen:
    case SettingRow::AutoCapitalise:
    case SettingRow::DoubleSpaceStop:
      return 2;
    case SettingRow::Density:
    case SettingRow::FullRefresh:
    case SettingRow::DateOrder:
      return 3;
    case SettingRow::RefreshEvery:
      return kRefreshEveryChoiceCount;
    case SettingRow::FirstWeekday:
      return 7;
    default:
      return 0;
  }
}

uint8_t settingChoice(const SettingRow row, const PimSettings& settings) {
  const AppearanceSettings& appearance = settings.appearance;
  if (isButtonRow(row)) {
    return static_cast<uint8_t>(buttonAction(settings.navigation, settings.home.home, buttonOf(row), pressOf(row)));
  }
  switch (row) {
    case SettingRow::HomeScreen:
      return static_cast<uint8_t>(settings.home.home);
    case SettingRow::Density:
      return static_cast<uint8_t>(appearance.density);
    case SettingRow::FullRefresh:
      return static_cast<uint8_t>(appearance.fullRefresh);
    case SettingRow::RefreshEvery: {
      uint8_t best = 0;
      for (uint8_t i = 1; i < kRefreshEveryChoiceCount; ++i) {
        if (std::abs(kRefreshEveryChoices[i] - appearance.refreshEveryN) <
            std::abs(kRefreshEveryChoices[best] - appearance.refreshEveryN)) {
          best = i;
        }
      }
      return best;
    }
    case SettingRow::FirstWeekday:
      return static_cast<uint8_t>(static_cast<uint8_t>(appearance.firstWeekday) - 1);
    case SettingRow::DateOrder:
      return static_cast<uint8_t>(appearance.dateOrder);
    case SettingRow::AutoCapitalise:
      return settings.typing.autoCapitalise ? 0 : 1;
    case SettingRow::DoubleSpaceStop:
      return settings.typing.doubleSpaceStop ? 0 : 1;
    default:
      return 0;
  }
}

SettingsArea applySettingChoice(const SettingRow row, const uint8_t index, PimSettings& settings) {
  assert(index < settingChoiceCount(row));
  if (index >= settingChoiceCount(row)) return kAreaAppearance;  // nothing changed; saving is a no-op
  AppearanceSettings& appearance = settings.appearance;
  if (isButtonRow(row)) {
    setButtonAction(settings.navigation, settings.home.home, buttonOf(row), pressOf(row),
                    static_cast<ButtonAction>(index));
    return kAreaNavigation;
  }
  switch (row) {
    case SettingRow::HomeScreen:
      settings.home.home = static_cast<HomeScreen>(index);
      return kAreaHome;
    case SettingRow::AutoCapitalise:
      settings.typing.autoCapitalise = index == 0;
      return kAreaSecurity;
    case SettingRow::DoubleSpaceStop:
      settings.typing.doubleSpaceStop = index == 0;
      return kAreaSecurity;
    case SettingRow::Density:
      appearance.density = static_cast<Density>(index);
      break;
    case SettingRow::FullRefresh:
      appearance.fullRefresh = static_cast<FullRefresh>(index);
      break;
    case SettingRow::RefreshEvery:
      appearance.refreshEveryN = kRefreshEveryChoices[index];
      break;
    case SettingRow::FirstWeekday:
      appearance.firstWeekday = static_cast<Weekday>(index + 1);
      break;
    case SettingRow::DateOrder:
      appearance.dateOrder = static_cast<DateOrder>(index);
      break;
    default:
      break;
  }
  return kAreaAppearance;
}

}  // namespace pim::ui
