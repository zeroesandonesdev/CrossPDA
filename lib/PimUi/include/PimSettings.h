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
  kAreaAppearance = 2,     // appearance and formats
  kAreaHome = 3,           // home and timeline
  kAreaNavigation = 4,     // navigation and buttons
  kAreaWeather = 5,        // not used yet
  kAreaClock = 6,          // not used yet
  kAreaSecurity = 7,       // security and typing (typing only, so far)
  kAreaCalendar = 8,       // calendar views
  kAreaItems = 9,          // new items (templates)
  kAreaLearnedWords = 10,  // the user's learned words (PimWords.h)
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

constexpr size_t kMaxTimelineNotebooks = 16;
constexpr uint16_t kMaxTimelineDays = 365;

// What Today's timeline shows (spec pim-timeline "What the timeline shows is
// configurable", "Reach"). Stored in area 3.
struct TimelineSettings {
  bool pastEvents = true;
  bool completedTasks = true;
  bool notes = true;  // notes created or edited
  bool futureEvents = true;
  bool dueTasks = true;
  bool birthdays = true;  // birthdays and anniversaries
  // Only these notebooks and those below them; empty: every notebook.
  PVector<RecordId> notebooks;
  uint16_t daysBack = 30;   // 0-365
  uint16_t daysAhead = 90;  // 0-365
};

// Today's Now block widgets (spec pim-home "Available widgets"). The values
// are stored in area 3, so never renumber them. Weather, rain warnings,
// alarm and timer notices and the last sync time come with their groups.
enum class WidgetKind : uint8_t {
  DateClock = 0,  // date, clock and battery
  Reading = 1,    // the book being read
  Schedule = 2,   // today's events, or the next days'
  DueTasks = 3,
  RecentNotes = 4,
  PinnedNotebooks = 5,
  Birthdays = 6,  // birthdays and anniversaries in the next 7 days
  QuickNote = 7,  // a button that makes a note
};
constexpr uint8_t kWidgetKinds = 8;
// Which tasks the due tasks widget lists.
enum class DueTasksShown : uint8_t { Today = 0, TodayAndOverdue = 1, AllOpen = 2 };
constexpr uint8_t kMaxScheduleDays = 7;

struct WidgetSettings {
  // Every widget once: the Now block's, top to bottom (the first
  // shownCount), then the hidden ones in id order. Change it only through
  // showWidget() and moveWidget().
  uint8_t order[kWidgetKinds] = {0, 1, 2, 3, 4, 5, 6, 7};
  uint8_t shownCount = 4;    // date, reading, schedule, due tasks (owner, 2026-12-11)
  uint8_t scheduleDays = 1;  // 1: today; up to kMaxScheduleDays from today
  DueTasksShown dueTasks = DueTasksShown::TodayAndOverdue;
};

bool widgetShown(const WidgetSettings& settings, WidgetKind widget);
// Adds `widget` at the bottom of the Now block, or takes it out; false (and
// no change) if it already is so.
bool showWidget(WidgetSettings& settings, WidgetKind widget, bool shown);
// Moves a shown widget one place up (-1) or down (+1); false at an end.
bool moveWidget(WidgetSettings& settings, WidgetKind widget, int direction);
bool sameWidgetSettings(const WidgetSettings& a, const WidgetSettings& b);

struct HomeSettings {
  HomeScreen home = HomeScreen::Today;
  // Notebooks pinned in the picker, in pin order; Today's widget shows them too.
  PVector<RecordId> pinnedNotebooks;
  TimelineSettings timeline;
  WidgetSettings widgets;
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
// Views are CalendarViewId values, 0-3.
struct CalendarSettings {
  static constexpr uint8_t kViews = 4;
  uint8_t dayStartHour = 8;  // 0-23
  uint8_t dayEndHour = 18;   // 1-24, after the start
  bool monthTitles = false;  // Month view: titles in the days, not marks
  uint8_t lastView = 0;      // the Calendar reopens in it
  bool showTasks = false;    // true: the Calendar reopens in Tasks mode
  // Every view id once: the row's views left to right (the first
  // viewCount), then the hidden ones in id order. Change it only through
  // showView() and moveView().
  uint8_t views[kViews] = {0, 1, 2, 3};
  uint8_t viewCount = kViews;
  PVector<RawField> unknown;
};

// The view row (spec pim-item-screens "Calendar views and the view row").
// Whether `view` is in the row.
bool viewShown(const CalendarSettings& settings, uint8_t view);
// Adds `view` at the row's end, or takes it out; false (and no change) if
// that would leave no view, or the view is unknown.
bool showView(CalendarSettings& settings, uint8_t view, bool shown);
// Moves a shown view one place left (-1) or right (+1); false at an end.
bool moveView(CalendarSettings& settings, uint8_t view, int direction);
bool sameCalendarSettings(const CalendarSettings& a, const CalendarSettings& b);  // ignoring `unknown`

// Area 9.
struct ItemSettings {
  RecordId templatesNotebook{};  // zero: no templates
  PVector<RawField> unknown;
};

// Area 7, kept on this device: typing (spec pim-text-entry). The PIN and
// private settings (task 11.1) go in this struct too, not a second one for
// the same area: each would keep the other's fields as unknown and write
// back an old copy of them.
constexpr size_t kWordListNameMax = 32;
struct TypingSettings {
  PString wordList{"en-GB"};  // the common-words file, /CrossPDA/words/<name>.txt
  bool autoCapitalise = true;
  bool doubleSpaceStop = true;
  PVector<RawField> unknown;
};

struct PimSettings {
  AppearanceSettings appearance;
  HomeSettings home;
  NavigationSettings navigation;
  CalendarSettings calendar;
  ItemSettings items;
  TypingSettings typing;
};

// A missing or out-of-range field keeps its default.
AppearanceSettings decodeAppearance(const PVector<RawField>& fields);
PVector<RawField> encodeAppearance(const AppearanceSettings& settings);
// Timeline days above 365 are read as 365.
HomeSettings decodeHome(const PVector<RawField>& fields);
PVector<RawField> encodeHome(const HomeSettings& settings);
bool sameTimelineSettings(const TimelineSettings& a, const TimelineSettings& b);
NavigationSettings decodeNavigation(const PVector<RawField>& fields);
PVector<RawField> encodeNavigation(const NavigationSettings& settings);
// Hours that don't leave the end after the start fall back to both defaults;
// a view row that isn't 1-4 different ids 0-3 falls back to all four. A
// view new to a saved row is hidden.
CalendarSettings decodeCalendar(const PVector<RawField>& fields);
PVector<RawField> encodeCalendar(const CalendarSettings& settings);
ItemSettings decodeItems(const PVector<RawField>& fields);
PVector<RawField> encodeItems(const ItemSettings& settings);
// A word-list name must be 1-kWordListNameMax letters, digits, '-' or '_'.
TypingSettings decodeTyping(const PVector<RawField>& fields);
PVector<RawField> encodeTyping(const TypingSettings& settings);
bool validWordListName(const char* name, size_t length);

// Areas with no record get the defaults.
PimSettings loadSettings(const PimStore& store);
bool saveAppearance(PimStore& store, const AppearanceSettings& settings);
bool saveHome(PimStore& store, const HomeSettings& settings);
bool saveNavigation(PimStore& store, const NavigationSettings& settings);
bool saveCalendar(PimStore& store, const CalendarSettings& settings);
bool saveItems(PimStore& store, const ItemSettings& settings);
bool saveTyping(PimStore& store, const TypingSettings& settings);

}  // namespace pim::ui
