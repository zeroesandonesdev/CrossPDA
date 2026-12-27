#include "PimSettingsRows.h"

#include <algorithm>
#include <cassert>
#include <cstdlib>

#include "PimButtons.h"

namespace pim::ui {

namespace {

static_assert(static_cast<uint8_t>(SettingRow::RightHold) - static_cast<uint8_t>(SettingRow::HomeTap) + 1 ==
                  kPimButtonCount * kPressCount,
              "button rows go Home, Left, Right, each tap then hold");

// The Agenda view's On/Off switches, or null.
bool* filterOf(const SettingRow row, TimelineSettings& timeline) {
  switch (row) {
    case SettingRow::ShowNotes:
      return &timeline.notes;
    case SettingRow::ShowBirthdays:
      return &timeline.birthdays;
    case SettingRow::ShowWeather:
      return &timeline.weatherHeaders;
    default:
      return nullptr;
  }
}

const bool* filterOf(const SettingRow row, const TimelineSettings& timeline) {
  return filterOf(row, const_cast<TimelineSettings&>(timeline));  // only read through
}

uint8_t buttonChoiceIndex(const SettingRow row, const NavigationSettings& navigation) {
  ButtonAction choices[kMaxButtonChoices];
  const size_t count = buttonChoices(buttonOfRow(row), pressOfRow(row), choices);
  const ButtonAction now = buttonAction(navigation, buttonOfRow(row), pressOfRow(row));
  for (size_t i = 0; i < count; ++i) {
    if (choices[i] == now) return static_cast<uint8_t>(i);
  }
  return 0;
}

// The index of the list value nearest `value`.
template <typename T, size_t N>
uint8_t nearestChoice(const T (&choices)[N], const int value) {
  uint8_t best = 0;
  for (uint8_t i = 1; i < N; ++i) {
    if (std::abs(choices[i] - value) < std::abs(choices[best] - value)) best = i;
  }
  return best;
}

}  // namespace

bool isButtonRow(const SettingRow row) {
  return (row >= SettingRow::HomeTap && row <= SettingRow::RightHold) || row == SettingRow::HomeDouble;
}

PimButton buttonOfRow(const SettingRow row) {
  if (row == SettingRow::HomeDouble) return PimButton::Home;
  return static_cast<PimButton>((static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::HomeTap)) / 2);
}

Press pressOfRow(const SettingRow row) {
  if (row == SettingRow::HomeDouble) return Press::Double;
  return static_cast<Press>((static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::HomeTap)) % 2);
}

size_t settingRows(const SettingsPage page, const PimSettings& settings, SettingRow (&out)[kMaxSettingRows]) {
  size_t count = 0;
  if (page == SettingsPage::Buttons) {
    out[count++] = SettingRow::HomeTap;
    out[count++] = SettingRow::HomeDouble;
    for (uint8_t row = static_cast<uint8_t>(SettingRow::HomeHold); row <= static_cast<uint8_t>(SettingRow::RightHold);
         ++row) {
      out[count++] = static_cast<SettingRow>(row);
    }
    return count;
  }
  if (page == SettingsPage::AgendaView) {
    for (uint8_t row = static_cast<uint8_t>(SettingRow::DaysBack);
         row <= static_cast<uint8_t>(SettingRow::WeatherAhead); ++row) {
      out[count++] = static_cast<SettingRow>(row);
      if (row == static_cast<uint8_t>(SettingRow::TimelineNotebooks)) out[count++] = SettingRow::AgendaCategories;
    }
    assert(count <= kMaxSettingRows);
    return count;
  }
  if (page == SettingsPage::AgendaCategories) {
    for (uint8_t kind = 0; kind < kAgendaKinds; ++kind) {
      out[count++] = static_cast<SettingRow>(static_cast<uint8_t>(SettingRow::CategoriesTasks) + kind);
    }
    return count;
  }
  if (page == SettingsPage::Weather) {
    for (uint8_t row = static_cast<uint8_t>(SettingRow::WeatherPlaces);
         row <= static_cast<uint8_t>(SettingRow::WeatherWind); ++row) {
      out[count++] = static_cast<SettingRow>(row);
    }
    assert(count <= kMaxSettingRows);
    return count;
  }
  if (page == SettingsPage::Security) {
    out[count++] = SettingRow::Pin;
    // With no PIN, private records are always shown (owner, 2026-12-12).
    if (settings.typing.hasPin()) {
      out[count++] = SettingRow::PrivateRecords;
      out[count++] = SettingRow::WakeLock;
    }
    out[count++] = SettingRow::OwnerInfo;
    out[count++] = SettingRow::SdNote;
    return count;
  }
  if (page == SettingsPage::Sync) {
    out[count++] = SettingRow::AutoSync;
    if (settings.sync.mode == 2) out[count++] = SettingRow::SyncInterval;  // the interval is for battery syncs
    return count;
  }
  if (page == SettingsPage::Calendar) {
    out[count++] = SettingRow::CalendarDayStarts;
    out[count++] = SettingRow::CalendarDayEnds;
    out[count++] = SettingRow::CalendarMonth;
    out[count++] = SettingRow::CalendarViews;
    for (const uint8_t view : settings.calendar.views) {
      if (view < CalendarSettings::kViews) out[count++] = rowOfView(view);
    }
    assert(count <= kMaxSettingRows);
    return count;
  }
  if (page == SettingsPage::Launcher) {
    for (const uint8_t app : settings.navigation.launcher.apps) {
      if (app < kLauncherAppCount && launcherAppListed(static_cast<LauncherApp>(app))) {
        out[count++] = rowOfApp(static_cast<LauncherApp>(app));
      }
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
  // Weather and Security are Settings sections of their own, the rest sit
  // in System and Controls (designs D37, D40).
  out[count++] = SettingRow::Density;
  out[count++] = SettingRow::FullRefresh;
  if (settings.appearance.fullRefresh == FullRefresh::EveryNChanges) out[count++] = SettingRow::RefreshEvery;
  out[count++] = SettingRow::HighlightNotes;
  out[count++] = SettingRow::HighlightNotebook;
  out[count++] = SettingRow::AgendaView;
  out[count++] = SettingRow::Calendar;
  out[count++] = SettingRow::Launcher;
  if (frontlightPresent()) out[count++] = SettingRow::AlarmFlash;
  out[count++] = SettingRow::Import;
  out[count++] = SettingRow::Export;
  assert(count <= kMaxSettingRows);
  return count;
}

bool settingRowEnabled(const SettingRow row, const PimSettings& settings) {
  return row != SettingRow::HighlightNotebook || settings.items.highlightsToNotebook;
}

uint8_t settingChoiceCount(const SettingRow row) {
  if (isButtonRow(row)) {
    ButtonAction choices[kMaxButtonChoices];
    return static_cast<uint8_t>(buttonChoices(buttonOfRow(row), pressOfRow(row), choices));
  }
  switch (row) {
    case SettingRow::AutoCapitalise:
    case SettingRow::DoubleSpaceStop:
    case SettingRow::ShowNotes:
    case SettingRow::ShowBirthdays:
    case SettingRow::ShowWeather:
    case SettingRow::WeatherSource:
    case SettingRow::WeatherTemperature:
    case SettingRow::ReadingBarPosition:
    case SettingRow::CalendarMonth:
    case SettingRow::AlarmFlash:
      return 2;
    case SettingRow::CalendarDayStarts:
    case SettingRow::CalendarDayEnds:
      return kHourChoiceCount;
    case SettingRow::WeatherWind:
    case SettingRow::HighlightNotes:
      return 3;
    case SettingRow::AutoSync:
      return kAutoSyncChoiceCount;
    case SettingRow::SyncInterval:
      return kSyncIntervalChoiceCount;
    case SettingRow::WeatherStale:
      return kWeatherStaleChoiceCount;
    case SettingRow::WeatherAhead:
      return kWeatherAheadChoiceCount;
    case SettingRow::WeatherWarn:
    case SettingRow::WeatherWet:
      return kWeatherPercentChoiceCount;
    case SettingRow::DaysBack:
    case SettingRow::DaysAhead:
      return kTimelineDayChoiceCount;
    case SettingRow::Density:
    case SettingRow::FullRefresh:
    case SettingRow::DateOrder:
    case SettingRow::AgendaTasks:
      return 3;
    case SettingRow::RefreshEvery:
      return kRefreshEveryChoiceCount;
    case SettingRow::FirstWeekday:
      return 7;
    case SettingRow::WakeLock:
      return kWakeLockChoiceCount;
    default:
      return 0;
  }
}

uint8_t settingChoice(const SettingRow row, const PimSettings& settings) {
  const AppearanceSettings& appearance = settings.appearance;
  if (isButtonRow(row)) return buttonChoiceIndex(row, settings.navigation);
  switch (row) {
    case SettingRow::Density:
      return static_cast<uint8_t>(appearance.density);
    case SettingRow::FullRefresh:
      return static_cast<uint8_t>(appearance.fullRefresh);
    case SettingRow::RefreshEvery:
      return nearestChoice(kRefreshEveryChoices, appearance.refreshEveryN);
    case SettingRow::DaysBack:
      return nearestChoice(kTimelineDayChoices, settings.home.timeline.daysBack);
    case SettingRow::DaysAhead:
      return nearestChoice(kTimelineDayChoices, settings.home.timeline.daysAhead);
    case SettingRow::AgendaTasks: {
      const TimelineSettings& timeline = settings.home.timeline;
      if (timeline.completedTasks && !timeline.dueTasks) return 1;
      return timeline.dueTasks && !timeline.completedTasks ? 2 : 0;
    }
    case SettingRow::FirstWeekday:
      return static_cast<uint8_t>(static_cast<uint8_t>(appearance.firstWeekday) - 1);
    case SettingRow::DateOrder:
      return static_cast<uint8_t>(appearance.dateOrder);
    case SettingRow::AutoCapitalise:
      return settings.typing.autoCapitalise ? 0 : 1;
    case SettingRow::DoubleSpaceStop:
      return settings.typing.doubleSpaceStop ? 0 : 1;
    case SettingRow::AlarmFlash:
      return settings.clock.flashLight ? 0 : 1;
    case SettingRow::AutoSync:
      return settings.sync.mode < kAutoSyncChoiceCount ? settings.sync.mode : 0;
    case SettingRow::SyncInterval:
      return nearestChoice(kSyncIntervalChoices, settings.sync.intervalMinutes);
    case SettingRow::HighlightNotes:
      if (!settings.items.highlightsToNotebook) return 0;
      return settings.items.highlightPerBook ? 1 : 2;
    case SettingRow::ReadingBarPosition:
      return appearance.readingBarTop ? 1 : 0;
    case SettingRow::CalendarDayStarts:
      return std::min<uint8_t>(settings.calendar.dayStartHour, kHourChoiceCount - 1);
    case SettingRow::CalendarDayEnds:
      return static_cast<uint8_t>(std::min<uint8_t>(std::max<uint8_t>(settings.calendar.dayEndHour, 1), 24) - 1);
    case SettingRow::CalendarMonth:
      return settings.calendar.monthTitles ? 1 : 0;
    case SettingRow::WeatherSource:
      return settings.weather.source == WeatherSource::Off ? 1 : 0;
    case SettingRow::WeatherStale:
      return nearestChoice(kWeatherStaleChoices, settings.weather.staleHours);
    case SettingRow::WeatherAhead:
      return nearestChoice(kWeatherAheadChoices, settings.home.timeline.weatherAheadHours);
    case SettingRow::WeatherWarn:
      return nearestChoice(kWeatherPercentChoices, settings.weather.warnThreshold);
    case SettingRow::WeatherWet:
      return nearestChoice(kWeatherPercentChoices, settings.weather.wetThreshold);
    case SettingRow::WeatherTemperature:
      return static_cast<uint8_t>(settings.weather.temperature);
    case SettingRow::WeatherWind:
      return static_cast<uint8_t>(settings.weather.wind);
    case SettingRow::WakeLock:
      switch (settings.typing.wakeLock) {
        case WakeLock::Off:
          return 0;
        case WakeLock::EveryWake:
          return 1;
        default:
          return static_cast<uint8_t>(2 + nearestChoice(kLockMinuteChoices, settings.typing.lockMinutes));
      }
    default: {
      const bool* shown = filterOf(row, settings.home.timeline);
      return shown != nullptr && !*shown ? 1 : 0;
    }
  }
}

SettingsArea applySettingChoice(const SettingRow row, const uint8_t index, PimSettings& settings) {
  assert(index < settingChoiceCount(row));
  if (index >= settingChoiceCount(row)) return kAreaAppearance;  // nothing changed; saving is a no-op
  AppearanceSettings& appearance = settings.appearance;
  if (isButtonRow(row)) {
    ButtonAction choices[kMaxButtonChoices];
    buttonChoices(buttonOfRow(row), pressOfRow(row), choices);
    setButtonAction(settings.navigation, buttonOfRow(row), pressOfRow(row), choices[index]);
    return kAreaNavigation;
  }
  if (bool* shown = filterOf(row, settings.home.timeline)) {
    *shown = index == 0;
    return kAreaHome;
  }
  switch (row) {
    case SettingRow::DaysBack:
      settings.home.timeline.daysBack = kTimelineDayChoices[index];
      return kAreaHome;
    case SettingRow::DaysAhead:
      settings.home.timeline.daysAhead = kTimelineDayChoices[index];
      return kAreaHome;
    case SettingRow::WeatherAhead:
      settings.home.timeline.weatherAheadHours = kWeatherAheadChoices[index];
      return kAreaHome;
    case SettingRow::AgendaTasks:
      settings.home.timeline.completedTasks = index != 2;
      settings.home.timeline.dueTasks = index != 1;
      return kAreaHome;
    case SettingRow::AutoCapitalise:
      settings.typing.autoCapitalise = index == 0;
      return kAreaSecurity;
    case SettingRow::DoubleSpaceStop:
      settings.typing.doubleSpaceStop = index == 0;
      return kAreaSecurity;
    case SettingRow::AlarmFlash:
      settings.clock.flashLight = index == 0;
      return kAreaClock;
    case SettingRow::AutoSync:
      settings.sync.mode = index < kAutoSyncChoiceCount ? index : 0;
      return kAreaSync;
    case SettingRow::SyncInterval:
      settings.sync.intervalMinutes = kSyncIntervalChoices[index < kSyncIntervalChoiceCount ? index : 1];
      return kAreaSync;
    case SettingRow::HighlightNotes:  // Off, One per book, One per highlight
      settings.items.highlightsToNotebook = index != 0;
      if (index != 0) settings.items.highlightPerBook = index == 1;
      return kAreaItems;
    // The end stays after the start: the other hour moves to make room.
    case SettingRow::CalendarDayStarts:
      settings.calendar.dayStartHour = index;
      if (settings.calendar.dayEndHour <= index || settings.calendar.dayEndHour > 24) {
        settings.calendar.dayEndHour = static_cast<uint8_t>(index + 1);
      }
      return kAreaCalendar;
    case SettingRow::CalendarDayEnds:
      settings.calendar.dayEndHour = static_cast<uint8_t>(index + 1);
      if (settings.calendar.dayStartHour > index) settings.calendar.dayStartHour = index;
      return kAreaCalendar;
    case SettingRow::CalendarMonth:
      settings.calendar.monthTitles = index == 1;
      return kAreaCalendar;
    case SettingRow::WakeLock:
      if (index < 2) {
        settings.typing.wakeLock = index == 0 ? WakeLock::Off : WakeLock::EveryWake;
      } else {
        settings.typing.wakeLock = WakeLock::AfterMinutes;
        settings.typing.lockMinutes = kLockMinuteChoices[index - 2];
      }
      return kAreaSecurity;
    case SettingRow::WeatherSource:
      // On keeps a hub source as it is: Hub and Both get their choices with sync.
      if (index == 1) {
        settings.weather.source = WeatherSource::Off;
      } else if (settings.weather.source == WeatherSource::Off) {
        settings.weather.source = WeatherSource::Device;
      }
      return kAreaWeather;
    case SettingRow::WeatherStale:
      settings.weather.staleHours = kWeatherStaleChoices[index];
      return kAreaWeather;
    case SettingRow::WeatherWarn:
      settings.weather.warnThreshold = kWeatherPercentChoices[index];
      return kAreaWeather;
    case SettingRow::WeatherWet:
      settings.weather.wetThreshold = kWeatherPercentChoices[index];
      return kAreaWeather;
    case SettingRow::WeatherTemperature:
      settings.weather.temperature = static_cast<TemperatureUnit>(index);
      return kAreaWeather;
    case SettingRow::WeatherWind:
      settings.weather.wind = static_cast<WindUnit>(index);
      return kAreaWeather;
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
    case SettingRow::ReadingBarPosition:
      appearance.readingBarTop = index == 1;
      break;
    default:
      break;
  }
  return kAreaAppearance;
}

}  // namespace pim::ui
