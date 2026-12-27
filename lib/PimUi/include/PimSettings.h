#pragma once

// CrossPDA settings (pim-apps-ui design D13): one store settings record per
// area, read into PimSettings after the store opens and written back on change.
// Field tags are listed in docs/pim-record-format.md, "0x14 Settings".
#include <PimStore.h>

#include <algorithm>
#include <cstdint>

#include "PimLauncher.h"
#include "PimPin.h"

namespace pim::ui {

// Settings record areas. Area 1 is the store's own. Settings that may need to
// stay on one device (buttons, security) have areas of their own for sync.
enum SettingsArea : uint8_t {
  kAreaAppearance = 2,     // appearance and formats
  kAreaHome = 3,           // home and timeline
  kAreaNavigation = 4,     // navigation and buttons
  kAreaWeather = 5,        // weather: source, places, thresholds, units
  kAreaClock = 6,          // clock: world clock, alarms, stopwatch, timer
  kAreaSecurity = 7,       // security and typing (typing only, so far)
  kAreaCalendar = 8,       // calendar views
  kAreaItems = 9,          // new items: highlights (tag 1 retired)
  kAreaLearnedWords = 10,  // the user's learned words (PimWords.h)
  kAreaClockState = 11,    // the stopwatch, timer and snooze, kept on this device
  kAreaCalculator = 12,    // the calculator's memory and number, kept on this device (PimCalculator.h)

  kAreaSharedSecurity = 13,  // the PIN, synced (hub-sync design D13)
  kAreaSync = 14,            // automatic sync, kept on this device (hub-desktop-redesign D14)
};

enum class Density : uint8_t { Small = 0, Medium = 1, Large = 2 };
// When PIM screens do a full (flashing) refresh (spec pim-appearance).
enum class FullRefresh : uint8_t { OnAppSwitch = 0, EveryNChanges = 1, OnlyWhenAsked = 2 };
enum class DateOrder : uint8_t { DayMonthYear = 0, MonthDayYear = 1, YearMonthDay = 2 };
// ISO numbering: Monday = 1 ... Sunday = 7.
enum class Weekday : uint8_t { Monday = 1, Tuesday, Wednesday, Thursday, Friday, Saturday, Sunday };

// The items an organiser screen's status strip shows (spec pim-appearance).
constexpr uint8_t kStripDate = 1;
constexpr uint8_t kStripTime = 2;
constexpr uint8_t kStripBattery = 4;
constexpr uint8_t kStripMarks = 8;

struct AppearanceSettings {
  Density density = Density::Medium;
  FullRefresh fullRefresh = FullRefresh::OnAppSwitch;
  uint8_t refreshEveryN = 15;  // used by EveryNChanges; 1-99
  bool clock24h = true;        // Not read: SETTINGS.clockFormat decides. Kept so the record round-trips.
  Weekday firstWeekday = Weekday::Monday;
  DateOrder dateOrder = DateOrder::DayMonthYear;
  bool readingBarTop = false;  // the reader's status bar at the top of the page (area 2 tag 7)
  // Fields with tags this firmware doesn't know, written back unchanged.
  PVector<RawField> unknown;
};

constexpr size_t kMaxPinnedNotebooks = 8;
constexpr size_t kMaxRecentNotebooks = 3;

constexpr size_t kMaxTimelineNotebooks = 16;
// The Agenda's reach (design D40); larger stored values read as 7.
constexpr uint16_t kMaxTimelineDays = 7;
constexpr uint8_t kMaxWeatherAheadHours = 24;  // the Agenda's weather line

// The kinds of item the Agenda filters by category (owner, 2026-12-16).
// Birthdays and anniversaries follow Contacts. Never renumber: area 3
// stores one field per kind.
enum class AgendaKind : uint8_t { Tasks = 0, Events = 1, Notes = 2, Contacts = 3 };
constexpr uint8_t kAgendaKinds = 4;
constexpr size_t kMaxAgendaCategories = 16;

// Which categories of one kind the Agenda shows: every one (the default),
// or the ticked ones. `none` ticks items with no category.
struct AgendaCategories {
  bool none = false;
  PVector<RecordId> tags;  // store tags, at most kMaxAgendaCategories
  bool all() const { return !none && tags.empty(); }
  bool operator==(const AgendaCategories& o) const { return none == o.none && tags == o.tags; }
};
// Ticks or unticks `tag` (all zeros: None). From every category, a tick
// keeps only that one; unticking the last one gives every category again.
// False (no change) if the list is full.
bool toggleAgendaCategory(AgendaCategories& shown, const RecordId& tag);

// What the Agenda shows (spec pim-timeline "What the Agenda shows is
// configurable"; read through agendaFilter(), PimAgenda.h), set in the
// Agenda view (design D40). Stored in area 3, from the Today timeline.
// pastEvents and futureEvents are kept but not used (the days back and ahead
// do their job; 0 is None). completedTasks and dueTasks are the Tasks
// choice: both is All, and both off reads as All.
struct TimelineSettings {
  bool pastEvents = true;
  bool completedTasks = true;
  bool notes = true;  // notes created or edited
  bool futureEvents = true;
  bool dueTasks = true;
  bool birthdays = true;  // birthdays and anniversaries
  // Only these notebooks and those below them; empty: every notebook.
  PVector<RecordId> notebooks;
  uint16_t daysBack = 7;                      // 0-7
  uint16_t daysAhead = 7;                     // 0-7
  bool weatherHeaders = true;                 // the Agenda shows the default place's weather
  uint8_t weatherAheadHours = 3;              // its weather line: the forecast this many hours from now (0-24)
  AgendaCategories categories[kAgendaKinds];  // by AgendaKind
};

// The removed Today screen's Now block widgets (the Agenda replaced it,
// design D40). Still stored in area 3 and kept on save, so never renumber
// them; nothing shows them.
enum class WidgetKind : uint8_t {
  DateClock = 0,  // date, clock and battery
  Reading = 1,    // the book being read
  Schedule = 2,   // today's events, or the next days'
  DueTasks = 3,
  RecentNotes = 4,
  PinnedNotebooks = 5,
  Birthdays = 6,  // birthdays and anniversaries in the next 7 days
  QuickNote = 7,  // a button that makes a note
  // The default place's weather, then rain warnings for outdoor events: the
  // spec's rain-warnings widget is part of this one.
  Weather = 8,
};
constexpr uint8_t kWidgetKinds = 9;
// Which tasks the due tasks widget lists.
enum class DueTasksShown : uint8_t { Today = 0, TodayAndOverdue = 1, AllOpen = 2 };
constexpr uint8_t kMaxScheduleDays = 7;

struct WidgetSettings {
  // Every widget once: the old Now block's, top to bottom (the first
  // shownCount), then the hidden ones in id order. Change it only through
  // showWidget() and moveWidget().
  uint8_t order[kWidgetKinds] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
  uint8_t shownCount = 4;    // date, reading, schedule, due tasks (owner, 2026-12-11)
  uint8_t scheduleDays = 1;  // 1: today; up to kMaxScheduleDays from today
  DueTasksShown dueTasks = DueTasksShown::TodayAndOverdue;
};

bool widgetShown(const WidgetSettings& settings, WidgetKind widget);
// Adds `widget` at the bottom of the old Now block, or takes it out; false (and
// no change) if it already is so.
bool showWidget(WidgetSettings& settings, WidgetKind widget, bool shown);
// Moves a shown widget one place up (-1) or down (+1); false at an end.
bool moveWidget(WidgetSettings& settings, WidgetKind widget, int direction);
bool sameWidgetSettings(const WidgetSettings& a, const WidgetSettings& b);

struct HomeSettings {
  // Notebooks pinned in the picker, in pin order; Today's widget shows them too.
  PVector<RecordId> pinnedNotebooks;
  TimelineSettings timeline;
  WidgetSettings widgets;
  PVector<RawField> unknown;
};

// Area 4, kept on this device. Button choices (PimButtons.h) are indexed
// [PimButton][Press]; kButtonDefault means not chosen: the default applies.
constexpr uint8_t kButtonDefault = 0xFF;
constexpr uint8_t kLastButtonAction = 23;  // ButtonAction::Weather
constexpr uint8_t kPimButtonCount = 3;     // Home, Left, Right
constexpr uint8_t kPressCount = 2;         // tap, hold
struct NavigationSettings {
  uint8_t actions[kPimButtonCount][kPressCount] = {
      {kButtonDefault, kButtonDefault}, {kButtonDefault, kButtonDefault}, {kButtonDefault, kButtonDefault}};
  uint8_t homeDoubleTap = kButtonDefault;  // Home's double tap (design D40)
  LauncherOrder launcher;                  // the Launcher's apps and their order (design D40)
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
  // Highlights to Notebook (spec reader-to-notes): each highlight made in a
  // book also goes to a note, as well as the book's Highlights.
  bool highlightsToNotebook = false;
  bool highlightPerBook = true;  // false: a note per highlight
  RecordId highlightNotebook{};  // zero: the default notebook
  bool libraryCovers = false;    // the Library shows covers, not a list (tag 5)
  PVector<RawField> unknown;
};

// Area 7, kept on this device: typing (spec pim-text-entry) and security
// (spec pim-security). One struct for the area, not one per topic: each
// would keep the other's fields as unknown and write back an old copy.
constexpr size_t kWordListNameMax = 32;
constexpr size_t kOwnerInfoMax = 64;  // bytes of UTF-8: one line on the sleep screen
struct TypingSettings {
  PString wordList{"en-GB"};  // the common-words file, /CrossPDA/words/<name>.txt
  bool autoCapitalise = true;
  bool doubleSpaceStop = true;
  PinHash pin;  // not set: no readable PIN
  WakeLock wakeLock = WakeLock::Off;
  uint16_t lockMinutes = kDefaultLockMinutes;  // with WakeLock::AfterMinutes, 1 to kMaxLockMinutes
  PString owner;                               // drawn on every sleep screen; empty: none
  PVector<RawField> unknown;
  // A PIN field that couldn't be read is kept in `unknown`; it still counts
  // as a PIN (one no entry matches), so private records stay hidden.
  bool pinUnreadable() const {
    for (const RawField& field : unknown) {
      if (field.tag == kPinTag) return true;
    }
    return false;
  }
  bool hasPin() const { return pin.isSet() || pinUnreadable(); }
  // Sets (or with an unset `hash`, removes) the PIN, dropping an unreadable one.
  void replacePin(const PinHash& hash) {
    pin = hash;
    unknown.erase(std::remove_if(unknown.begin(), unknown.end(), [](const RawField& f) { return f.tag == kPinTag; }),
                  unknown.end());
  }
  static constexpr uint16_t kPinTag = 4;  // docs/pim-record-format.md, area 7
};

// Area 5, weather (spec pim-weather, pim-home "Weather source"). Places are
// kept here so they sync with the store.
enum class WeatherSource : uint8_t { Off = 0, Device = 1, Hub = 2, Both = 3 };
enum class TemperatureUnit : uint8_t { Celsius = 0, Fahrenheit = 1 };
enum class WindUnit : uint8_t { Mph = 0, KilometresPerHour = 1, MetresPerSecond = 2 };
constexpr size_t kMaxWeatherPlaces = 10;
constexpr size_t kPlaceNameMax = 40;  // bytes of UTF-8
constexpr uint8_t kMaxStaleHours = 48;
struct WeatherPlace {
  PString name;
  int32_t latitude = 0;  // hundredths of a degree, rounded (roundCoordinate)
  int32_t longitude = 0;
};
struct WeatherSettings {
  // Device: nothing is fetched until a place is saved.
  WeatherSource source = WeatherSource::Device;
  uint8_t staleHours = 3;        // 1-48: a forecast older than this is fetched again
  PVector<WeatherPlace> places;  // in the user's order
  uint8_t defaultPlace = 0;      // index into places
  uint8_t warnThreshold = 50;    // %, rain warnings for outdoor events
  uint8_t wetThreshold = 50;     // %, a wet hour in the quick answers
  TemperatureUnit temperature = TemperatureUnit::Celsius;
  WindUnit wind = WindUnit::Mph;
  PVector<RawField> unknown;
};
bool fetchesOnDevice(const WeatherSettings& settings);
bool sameWeatherSettings(const WeatherSettings& a, const WeatherSettings& b);  // ignoring `unknown`
// `length` cut to at most `max` bytes without splitting a UTF-8 character.
size_t utf8Cut(const char* text, size_t length, size_t max);
// The saved place at this position, or -1.
int findPlace(const WeatherSettings& settings, int32_t latitude, int32_t longitude);
// Place list changes; each returns false (and changes nothing) if it can't.
// A name is cut to kPlaceNameMax bytes at a character boundary. A position
// already saved is not added again.
bool addPlace(WeatherSettings& settings, const char* name, size_t length, int32_t latitude, int32_t longitude);
bool removePlace(WeatherSettings& settings, size_t index);
bool movePlace(WeatherSettings& settings, size_t index, int direction);  // -1 up, +1 down
bool renamePlace(WeatherSettings& settings, size_t index, const char* name, size_t length);
bool setDefaultPlace(WeatherSettings& settings, size_t index);

// Area 6, clock (spec pim-clock): world clock places, alarms and recent
// timer durations.
constexpr size_t kMaxWorldPlaces = 8;
constexpr size_t kMaxAlarms = 10;
constexpr size_t kAlarmLabelMax = 40;  // bytes of UTF-8
constexpr size_t kMaxLaps = 20;
constexpr size_t kMaxRecentTimers = 5;
constexpr uint32_t kMaxTimerSeconds = 24 * 3600;
constexpr uint8_t kEveryDay = 0x7F;
struct Alarm {
  uint16_t minute = 7 * 60;  // local time, minutes from midnight
  uint8_t days = 0;          // bit 0 Monday ... bit 6 Sunday; 0: once
  bool on = true;
  PString label;
};
struct ClockSettings {
  // Indexes into CrossPoint's time zone table (src/util/Timezones.cpp,
  // append only), in the user's order.
  PVector<uint8_t> places;
  PVector<Alarm> alarms;           // by time, then as added
  PVector<uint32_t> recentTimers;  // seconds, newest first
  bool flashLight = false;         // flash the frontlight for due notices
  PVector<RawField> unknown;
};
bool sameClockSettings(const ClockSettings& a, const ClockSettings& b);  // ignoring `unknown`

// Area 11, kept on this device: what the stopwatch, timer and snooze are
// doing. Times are on the UTC clock, so they keep counting while the device
// sleeps.
struct ClockState {
  int64_t stopwatchStart = 0;   // ms since 1970 UTC while running; 0: stopped
  int64_t stopwatchBanked = 0;  // ms counted before stopwatchStart
  PVector<uint32_t> laps;       // the stopwatch's ms at each lap, oldest first
  int64_t timerEnd = 0;         // ms since 1970 UTC while running; 0: not running
  uint32_t timerLeft = 0;       // ms left while paused; 0: not paused
  uint32_t timerSeconds = 0;    // the duration last started
  // A snoozed alarm rings again at snoozeUntil (0: none) with the time and
  // label it had, whatever happens to the alarm list meanwhile.
  int64_t snoozeUntil = 0;
  uint16_t snoozeMinute = 0;
  PString snoozeLabel;
  PVector<RawField> unknown;
};
bool sameClockState(const ClockState& a, const ClockState& b);  // ignoring `unknown`

// Area 14, kept on this device: automatic sync (hub-desktop-redesign D14).
// `mode` holds pim::sync::AutoSync (0 Off, 1 when plugged in, 2 plugged in
// and on battery, 3 always live); `intervalMinutes` is 15, 30 or 60, used
// on battery by mode 2.
struct SyncSettings {
  uint8_t mode = 0;
  uint8_t intervalMinutes = 30;
  PVector<RawField> unknown;
};

struct PimSettings {
  AppearanceSettings appearance;
  HomeSettings home;
  NavigationSettings navigation;
  CalendarSettings calendar;
  ItemSettings items;
  TypingSettings typing;
  WeatherSettings weather;
  ClockSettings clock;
  ClockState clockState;
  SyncSettings sync;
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
// A place whose name is empty or whose position is out of range is dropped;
// a default past the list's end is read as the first place.
WeatherSettings decodeWeather(const PVector<RawField>& fields);
PVector<RawField> encodeWeather(const WeatherSettings& settings);
// Places past kMaxWorldPlaces or repeated, alarms with a minute past 23:59,
// and recent durations past their cap are dropped; alarms are sorted by time.
ClockSettings decodeClock(const PVector<RawField>& fields);
PVector<RawField> encodeClock(const ClockSettings& settings);
// Laps past kMaxLaps, negative times and a paused time over a day are dropped.
ClockState decodeClockState(const PVector<RawField>& fields);
PVector<RawField> encodeClockState(const ClockState& state);
// A mode past 3 reads as Off; an interval other than 15, 30 or 60 as 30.
SyncSettings decodeSync(const PVector<RawField>& fields);
PVector<RawField> encodeSync(const SyncSettings& settings);

// Areas with no record get the defaults.
PimSettings loadSettings(const PimStore& store);
bool saveAppearance(PimStore& store, const AppearanceSettings& settings);
bool saveHome(PimStore& store, const HomeSettings& settings);
bool saveNavigation(PimStore& store, const NavigationSettings& settings);
bool saveCalendar(PimStore& store, const CalendarSettings& settings);
bool saveItems(PimStore& store, const ItemSettings& settings);
// The PIN goes to area 13, written only when it changes (or moves there);
// area 7 keeps the rest. loadSettings() takes the PIN from area 13 if it exists.
bool saveTyping(PimStore& store, const TypingSettings& settings);
bool saveWeather(PimStore& store, const WeatherSettings& settings);
bool saveClock(PimStore& store, const ClockSettings& settings);
bool saveClockState(PimStore& store, const ClockState& state);
bool saveSync(PimStore& store, const SyncSettings& settings);

}  // namespace pim::ui
