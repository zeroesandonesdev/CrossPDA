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
  kAreaNavigation = 4,  // navigation and buttons
  kAreaWeather = 5,     // not used yet
  kAreaClock = 6,       // not used yet
  kAreaSecurity = 7,    // security and typing (not used yet)
  kAreaCalendar = 8,    // calendar views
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

constexpr size_t kMaxPinnedNotebooks = 8;
constexpr size_t kMaxRecentNotebooks = 3;

struct HomeSettings {
  HomeScreen home = HomeScreen::Today;
  // Notebooks pinned in the picker, in pin order; Today's widget shows them too.
  PVector<RecordId> pinnedNotebooks;
  PVector<RawField> unknown;
};

// Area 4, kept on this device. Button choices (PimButtons.h) are indexed
// [PimButton][Press]; kButtonDefault means not chosen: the default applies.
constexpr uint8_t kButtonDefault = 0xFF;
constexpr uint8_t kLastButtonAction = 14;  // ButtonAction::Sync
constexpr uint8_t kPimButtonCount = 3;     // Home, Left, Right
constexpr uint8_t kPressCount = 2;         // tap, hold
struct NavigationSettings {
  uint8_t actions[kPimButtonCount][kPressCount] = {
      {kButtonDefault, kButtonDefault}, {kButtonDefault, kButtonDefault}, {kButtonDefault, kButtonDefault}};
  // Picked in the notebook picker, newest first.
  PVector<RecordId> recentNotebooks;
  PVector<RawField> unknown;
};

// Area 8. The Day view's hours, from dayStartHour:00 to dayEndHour:00.
struct CalendarSettings {
  uint8_t dayStartHour = 8;  // 0-23
  uint8_t dayEndHour = 18;   // 1-24, after the start
  bool monthTitles = false;  // Month view: titles in the days, not marks
  uint8_t lastView = 0;      // the Calendar reopens in it: CalendarViewId, 0-3
  PVector<RawField> unknown;
};

struct PimSettings {
  AppearanceSettings appearance;
  HomeSettings home;
  NavigationSettings navigation;
  CalendarSettings calendar;
};

// A missing or out-of-range field keeps its default.
AppearanceSettings decodeAppearance(const PVector<RawField>& fields);
PVector<RawField> encodeAppearance(const AppearanceSettings& settings);
HomeSettings decodeHome(const PVector<RawField>& fields);
PVector<RawField> encodeHome(const HomeSettings& settings);
NavigationSettings decodeNavigation(const PVector<RawField>& fields);
PVector<RawField> encodeNavigation(const NavigationSettings& settings);
// Hours that don't leave the end after the start fall back to both defaults.
CalendarSettings decodeCalendar(const PVector<RawField>& fields);
PVector<RawField> encodeCalendar(const CalendarSettings& settings);

// Areas with no record get the defaults.
PimSettings loadSettings(const PimStore& store);
bool saveAppearance(PimStore& store, const AppearanceSettings& settings);
bool saveHome(PimStore& store, const HomeSettings& settings);
bool saveNavigation(PimStore& store, const NavigationSettings& settings);
bool saveCalendar(PimStore& store, const CalendarSettings& settings);

}  // namespace pim::ui
