#pragma once

// CrossPDA settings (pim-apps-ui design D13): one store settings record per
// area, read into PimSettings after the store opens and written back on change.
// Field tags are listed in docs/pim-record-format.md, "0x14 Settings".
#include <PimStore.h>

#include <cstdint>

namespace pim::ui {

// Settings record areas. Area 1 is the store's own. Settings that may need to
// stay on one device (buttons, security) have areas of their own for sync.
enum SettingsArea : uint8_t {
  kAreaAppearance = 2,  // appearance and formats
  kAreaHome = 3,        // home and timeline
  kAreaNavigation = 4,  // navigation and buttons (not used yet)
  kAreaWeather = 5,     // not used yet
  kAreaClock = 6,       // not used yet
  kAreaSecurity = 7,    // security and typing (not used yet)
};

enum class Density : uint8_t { Small = 0, Medium = 1, Large = 2 };
// When PIM screens do a full (flashing) refresh (spec pim-appearance).
enum class FullRefresh : uint8_t { OnAppSwitch = 0, EveryNChanges = 1, OnlyWhenAsked = 2 };
enum class DateOrder : uint8_t { DayMonthYear = 0, MonthDayYear = 1, YearMonthDay = 2 };
// ISO numbering: Monday = 1 ... Sunday = 7.
enum class Weekday : uint8_t { Monday = 1, Tuesday, Wednesday, Thursday, Friday, Saturday, Sunday };
enum class HomeScreen : uint8_t { Today = 0, Launcher = 1 };

struct AppearanceSettings {
  Density density = Density::Medium;
  FullRefresh fullRefresh = FullRefresh::OnAppSwitch;
  uint8_t refreshEveryN = 15;  // used by EveryNChanges; 1-99
  bool clock24h = true;        // Not read: SETTINGS.clockFormat decides. Kept so the record round-trips.
  Weekday firstWeekday = Weekday::Monday;
  DateOrder dateOrder = DateOrder::DayMonthYear;
  // Fields with tags this firmware doesn't know, written back unchanged.
  PVector<RawField> unknown;
};

struct HomeSettings {
  HomeScreen home = HomeScreen::Today;
  PVector<RawField> unknown;
};

struct PimSettings {
  AppearanceSettings appearance;
  HomeSettings home;
};

// A missing or out-of-range field keeps its default.
AppearanceSettings decodeAppearance(const PVector<RawField>& fields);
PVector<RawField> encodeAppearance(const AppearanceSettings& settings);
HomeSettings decodeHome(const PVector<RawField>& fields);
PVector<RawField> encodeHome(const HomeSettings& settings);

// Areas with no record get the defaults.
PimSettings loadSettings(const PimStore& store);
bool saveAppearance(PimStore& store, const AppearanceSettings& settings);
bool saveHome(PimStore& store, const HomeSettings& settings);

}  // namespace pim::ui
