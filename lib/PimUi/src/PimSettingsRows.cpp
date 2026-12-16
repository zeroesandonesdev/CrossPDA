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

bool isButtonRow(const SettingRow row) { return row >= SettingRow::HomeTap && row <= SettingRow::RightHold; }

PimButton buttonOf(const SettingRow row) {
  return static_cast<PimButton>((static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::HomeTap)) / 2);
}

Press pressOf(const SettingRow row) {
  return static_cast<Press>((static_cast<uint8_t>(row) - static_cast<uint8_t>(SettingRow::HomeTap)) % 2);
}

// The Agenda filter a Show row sets, or null.
bool* filterOf(const SettingRow row, TimelineSettings& timeline) {
  switch (row) {
    case SettingRow::ShowPastEvents:
      return &timeline.pastEvents;
    case SettingRow::ShowCompletedTasks:
      return &timeline.completedTasks;
    case SettingRow::ShowNotes:
      return &timeline.notes;
    case SettingRow::ShowFutureEvents:
      return &timeline.futureEvents;
    case SettingRow::ShowDueTasks:
      return &timeline.dueTasks;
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

size_t settingRows(const SettingsPage page, const PimSettings& settings, SettingRow (&out)[kMaxSettingRows]) {
  size_t count = 0;
  if (page == SettingsPage::Buttons) {
    for (uint8_t row = static_cast<uint8_t>(SettingRow::HomeTap); row <= static_cast<uint8_t>(SettingRow::RightHold);
         ++row) {
      out[count++] = static_cast<SettingRow>(row);
    }
    return count;
  }
  if (page == SettingsPage::Today) {
    // Widgets is left out: the Agenda has none (design D40).
    out[count++] = SettingRow::TodayTimeline;
    return count;
  }
  if (page == SettingsPage::TodayWidgets) {
    // Shown widgets in their order, then the hidden ones.
    for (const uint8_t widget : settings.home.widgets.order) {
      out[count++] = rowOfWidget(static_cast<WidgetKind>(widget));
    }
    return count;
  }
  if (page == SettingsPage::TodayTimeline) {
    for (uint8_t row = static_cast<uint8_t>(SettingRow::ShowPastEvents);
         row <= static_cast<uint8_t>(SettingRow::ShowWeather); ++row) {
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
  if (page == SettingsPage::Typing) {
    out[count++] = SettingRow::WordList;
    out[count++] = SettingRow::AutoCapitalise;
    out[count++] = SettingRow::DoubleSpaceStop;
    out[count++] = SettingRow::LearnedWords;
    return count;
  }
  // The rest sit in Settings' General and Controls (design D37).
  out[count++] = SettingRow::Density;
  out[count++] = SettingRow::FullRefresh;
  if (settings.appearance.fullRefresh == FullRefresh::EveryNChanges) out[count++] = SettingRow::RefreshEvery;
  out[count++] = SettingRow::HighlightNotes;
  out[count++] = SettingRow::HighlightNotebook;
  out[count++] = SettingRow::Today;
  out[count++] = SettingRow::Calendar;
  out[count++] = SettingRow::Weather;
  out[count++] = SettingRow::Security;
  assert(count <= kMaxSettingRows);
  return count;
}

uint8_t settingChoiceCount(const SettingRow row) {
  if (isButtonRow(row)) return kButtonActionCount;
  switch (row) {
    case SettingRow::AutoCapitalise:
    case SettingRow::DoubleSpaceStop:
    case SettingRow::ShowPastEvents:
    case SettingRow::ShowCompletedTasks:
    case SettingRow::ShowNotes:
    case SettingRow::ShowFutureEvents:
    case SettingRow::ShowDueTasks:
    case SettingRow::ShowBirthdays:
    case SettingRow::ShowWeather:
    case SettingRow::WeatherSource:
    case SettingRow::WeatherTemperature:
    case SettingRow::HighlightNotes:
    case SettingRow::ReadingBarPosition:
    case SettingRow::CalendarMonth:
      return 2;
    case SettingRow::CalendarDayStarts:
    case SettingRow::CalendarDayEnds:
      return kHourChoiceCount;
    case SettingRow::WeatherWind:
      return 3;
    case SettingRow::WeatherStale:
      return kWeatherStaleChoiceCount;
    case SettingRow::WeatherWarn:
    case SettingRow::WeatherWet:
      return kWeatherPercentChoiceCount;
    case SettingRow::DaysBack:
    case SettingRow::DaysAhead:
      return kTimelineDayChoiceCount;
    case SettingRow::Density:
    case SettingRow::FullRefresh:
    case SettingRow::DateOrder:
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
  if (isButtonRow(row)) {
    return static_cast<uint8_t>(buttonAction(settings.navigation, buttonOf(row), pressOf(row)));
  }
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
    case SettingRow::FirstWeekday:
      return static_cast<uint8_t>(static_cast<uint8_t>(appearance.firstWeekday) - 1);
    case SettingRow::DateOrder:
      return static_cast<uint8_t>(appearance.dateOrder);
    case SettingRow::AutoCapitalise:
      return settings.typing.autoCapitalise ? 0 : 1;
    case SettingRow::DoubleSpaceStop:
      return settings.typing.doubleSpaceStop ? 0 : 1;
    case SettingRow::HighlightNotes:
      return settings.items.highlightPerBook ? 0 : 1;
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
    setButtonAction(settings.navigation, buttonOf(row), pressOf(row), static_cast<ButtonAction>(index));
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
    case SettingRow::AutoCapitalise:
      settings.typing.autoCapitalise = index == 0;
      return kAreaSecurity;
    case SettingRow::DoubleSpaceStop:
      settings.typing.doubleSpaceStop = index == 0;
      return kAreaSecurity;
    case SettingRow::HighlightNotes:
      settings.items.highlightPerBook = index == 0;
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
