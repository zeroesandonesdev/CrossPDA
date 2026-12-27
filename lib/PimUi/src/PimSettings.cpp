#include "PimSettings.h"

#include <algorithm>
#include <cstring>

namespace pim::ui {

namespace {

// Area 2, appearance and formats.
constexpr uint16_t kTagDensity = 1;
constexpr uint16_t kTagFullRefresh = 2;
constexpr uint16_t kTagRefreshEveryN = 3;
constexpr uint16_t kTagClock24h = 4;
constexpr uint16_t kTagFirstWeekday = 5;
constexpr uint16_t kTagDateOrder = 6;
constexpr uint16_t kTagReadingBarTop = 7;
// Area 3, home and timeline.
constexpr uint16_t kTagRetiredHomeScreen = 1;  // the old home screen choice; dropped when read
constexpr uint16_t kTagPinnedNotebook = 2;     // repeated
constexpr uint16_t kTagShowPastEvents = 3;
constexpr uint16_t kTagShowCompletedTasks = 4;
constexpr uint16_t kTagShowNotes = 5;
constexpr uint16_t kTagShowFutureEvents = 6;
constexpr uint16_t kTagShowDueTasks = 7;
constexpr uint16_t kTagShowBirthdays = 8;
constexpr uint16_t kTagTimelineNotebook = 9;  // repeated
constexpr uint16_t kTagDaysBack = 10;
constexpr uint16_t kTagDaysAhead = 11;
constexpr uint16_t kTagWidgetRow = 12;
constexpr uint16_t kTagScheduleDays = 13;
constexpr uint16_t kTagDueTasksShown = 14;
constexpr uint16_t kTagWeatherHeaders = 15;
constexpr uint16_t kTagFirstAgendaCategories = 16;  // 16-19: AgendaKind order
constexpr uint16_t kTagWeatherAheadHours = 20;
// Area 4, buttons: tags 1-6 are Home tap, Home hold, Left tap, Left hold,
// Right tap, Right hold.
constexpr uint16_t kTagFirstButton = 1;
constexpr uint16_t kTagRecentNotebook = 7;  // repeated
constexpr uint16_t kTagHomeDoubleTap = 8;
constexpr uint16_t kTagLauncherShown = 9;    // app ids in order
constexpr uint16_t kTagLauncherHidden = 10;  // app ids
// Area 8, calendar views.
constexpr uint16_t kTagDayStartHour = 1;
constexpr uint16_t kTagDayEndHour = 2;
constexpr uint16_t kTagMonthTitles = 3;
constexpr uint16_t kTagLastView = 4;
constexpr uint16_t kTagViewRow = 5;
constexpr uint16_t kTagShowTasks = 6;
// Area 9.
constexpr uint16_t kTagRetiredTemplates = 1;  // the old templates notebook; dropped when read
constexpr uint16_t kTagHighlightNotes = 2;    // 0 one per book, 1 one per highlight
constexpr uint16_t kTagHighlightNotebook = 3;
constexpr uint16_t kTagHighlightsToNotebook = 4;  // 1: every highlight also goes to a note
constexpr uint16_t kTagLibraryCovers = 5;         // 1: the Library shows covers
// Area 7, typing.
constexpr uint16_t kTagWordList = 1;
constexpr uint16_t kTagAutoCapitalise = 2;
constexpr uint16_t kTagDoubleSpaceStop = 3;
constexpr uint16_t kTagPin = TypingSettings::kPinTag;  // u32 iterations, salt, hash
constexpr uint16_t kSharedPinTag = 1;                  // area 13: the same form
constexpr uint16_t kTagWakeLock = 5;
constexpr uint16_t kTagLockMinutes = 6;
constexpr uint16_t kTagOwner = 7;
constexpr uint8_t kMaxLastView = 3;  // CalendarViewId::Month
// Area 5, weather.
constexpr uint16_t kTagWeatherSource = 1;
constexpr uint16_t kTagStaleHours = 2;
constexpr uint16_t kTagPlace = 3;  // repeated, in order
constexpr uint16_t kTagDefaultPlace = 4;
constexpr uint16_t kTagWarnThreshold = 5;
constexpr uint16_t kTagWetThreshold = 6;
constexpr uint16_t kTagTemperatureUnit = 7;
constexpr uint16_t kTagWindUnit = 8;
// Area 6, clock.
constexpr uint16_t kTagWorldPlace = 1;   // repeated
constexpr uint16_t kTagAlarm = 2;        // repeated
constexpr uint16_t kTagRecentTimer = 3;  // repeated
constexpr uint16_t kTagFlashLight = 4;
// Area 11, clock state.
constexpr uint16_t kTagStopwatchStart = 1;
constexpr uint16_t kTagStopwatchBanked = 2;
constexpr uint16_t kTagLap = 3;  // repeated
constexpr uint16_t kTagTimerEnd = 4;
constexpr uint16_t kTagTimerLeft = 5;
constexpr uint16_t kTagTimerSeconds = 6;
constexpr uint16_t kTagSnooze = 7;
constexpr uint8_t kAlarmOn = 0x01;
constexpr int32_t kMaxLatitude = 9000;  // hundredths
constexpr int32_t kMaxLongitude = 18000;

int16_t readI16(const uint8_t* bytes) { return static_cast<int16_t>(bytes[0] | (bytes[1] << 8)); }

// Little-endian, `count` bytes.
uint64_t readLe(const uint8_t* bytes, const size_t count) {
  uint64_t value = 0;
  for (size_t i = count; i > 0; --i) value = (value << 8) | bytes[i - 1];
  return value;
}

void appendLe(PVector<uint8_t>& out, uint64_t value, const size_t count) {
  for (size_t i = 0; i < count; ++i) {
    out.push_back(static_cast<uint8_t>(value & 0xFF));
    value >>= 8;
  }
}

bool readU32(const RawField& field, uint32_t& out) {
  if (field.value.size() != 4) return false;
  out = static_cast<uint32_t>(readLe(field.value.data(), 4));
  return true;
}

// A time: i64 ms since 1970; not negative.
bool readTime(const RawField& field, int64_t& out) {
  if (field.value.size() != 8) return false;
  const auto value = static_cast<int64_t>(readLe(field.value.data(), 8));
  if (value < 0) return false;
  out = value;
  return true;
}

void addLe(PVector<RawField>& fields, const uint16_t tag, const uint64_t value, const size_t count) {
  RawField field;
  field.tag = tag;
  appendLe(field.value, value, count);
  fields.push_back(std::move(field));
}

// The field's u8 value if it is one byte and in [low, high].
bool readU8(const RawField& field, uint8_t low, uint8_t high, uint8_t& out) {
  if (field.value.size() != 1) return false;
  const uint8_t value = field.value[0];
  if (value < low || value > high) return false;
  out = value;
  return true;
}

void addU8(PVector<RawField>& fields, uint16_t tag, uint8_t value) {
  RawField field;
  field.tag = tag;
  field.value.push_back(value);
  fields.push_back(std::move(field));
}

// A u16 (little-endian) capped at `high`.
bool readU16(const RawField& field, uint16_t high, uint16_t& out) {
  if (field.value.size() != 2) return false;
  out = std::min<uint16_t>(static_cast<uint16_t>(field.value[0] | (field.value[1] << 8)), high);
  return true;
}

void addU16(PVector<RawField>& fields, uint16_t tag, uint16_t value) {
  RawField field;
  field.tag = tag;
  field.value.push_back(static_cast<uint8_t>(value & 0xFF));
  field.value.push_back(static_cast<uint8_t>(value >> 8));
  fields.push_back(std::move(field));
}

// bool: any non-zero value is true (docs/pim-record-format.md).
void readBool(const RawField& field, bool& out) {
  if (field.value.size() == 1) out = field.value[0] != 0;
}

bool readId(const RawField& field, RecordId& out) {
  if (field.value.size() != out.size()) return false;
  for (size_t i = 0; i < out.size(); ++i) out[i] = field.value[i];
  return true;
}

// Adds a decoded ID unless it is a duplicate or the list is full.
void addDecodedId(PVector<RecordId>& ids, const RecordId& id, const size_t cap) {
  if (ids.size() < cap && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
}

// A flags byte (bit 0 set: items with no category are shown), then the
// shown tags' IDs; IDs past kMaxAgendaCategories are ignored. A field of
// another size, or with unknown flags, keeps every category.
void decodeAgendaCategories(const RawField& field, AgendaCategories& out) {
  constexpr size_t kIdSize = sizeof(RecordId);
  if (field.value.empty() || (field.value.size() - 1) % kIdSize != 0 || field.value[0] > 1) return;
  AgendaCategories read;
  read.none = field.value[0] == 1;
  for (size_t at = 1; at < field.value.size(); at += kIdSize) {
    RecordId id{};
    std::copy(field.value.begin() + at, field.value.begin() + at + kIdSize, id.begin());
    addDecodedId(read.tags, id, kMaxAgendaCategories);
  }
  out = std::move(read);
}

void addIds(PVector<RawField>& fields, uint16_t tag, const PVector<RecordId>& ids) {
  for (const RecordId& id : ids) {
    RawField field;
    field.tag = tag;
    field.value.assign(id.begin(), id.end());
    fields.push_back(std::move(field));
  }
}

void addUnknown(PVector<RawField>& fields, const PVector<RawField>& unknown) {
  for (const RawField& field : unknown) fields.push_back(field);
}

// The Now block's widgets, top to bottom. Ids this firmware doesn't know (a
// newer one's widgets) are skipped; a repeated id makes the row invalid, and
// the defaults stay.
static_assert(kWidgetKinds <= 16, "the seen ids fit a uint16_t");
void decodeWidgetRow(const RawField& field, WidgetSettings& out) {
  WidgetSettings decoded;
  uint16_t seen = 0;
  uint8_t count = 0;
  for (const uint8_t id : field.value) {
    if (id >= kWidgetKinds) continue;
    if (seen & (1u << id)) return;
    seen = static_cast<uint16_t>(seen | (1u << id));
    decoded.order[count++] = id;
  }
  decoded.shownCount = count;
  // The hidden widgets follow, in id order (see WidgetSettings::order).
  for (uint8_t id = 0; id < kWidgetKinds; ++id) {
    if (!(seen & (1u << id))) decoded.order[count++] = id;
  }
  decoded.scheduleDays = out.scheduleDays;
  decoded.dueTasks = out.dueTasks;
  out = decoded;
}

}  // namespace

AppearanceSettings decodeAppearance(const PVector<RawField>& fields) {
  AppearanceSettings settings;
  uint8_t value = 0;
  for (const RawField& field : fields) {
    switch (field.tag) {
      case kTagDensity:
        if (readU8(field, 0, 2, value)) settings.density = static_cast<Density>(value);
        break;
      case kTagFullRefresh:
        if (readU8(field, 0, 2, value)) settings.fullRefresh = static_cast<FullRefresh>(value);
        break;
      case kTagRefreshEveryN:
        if (readU8(field, 1, 99, value)) settings.refreshEveryN = value;
        break;
      case kTagClock24h:
        // bool: any non-zero value is true (docs/pim-record-format.md).
        if (field.value.size() == 1) settings.clock24h = field.value[0] != 0;
        break;
      case kTagFirstWeekday:
        if (readU8(field, 1, 7, value)) settings.firstWeekday = static_cast<Weekday>(value);
        break;
      case kTagDateOrder:
        if (readU8(field, 0, 2, value)) settings.dateOrder = static_cast<DateOrder>(value);
        break;
      case kTagReadingBarTop:
        if (readU8(field, 0, 1, value)) settings.readingBarTop = value == 1;
        break;
      default:
        settings.unknown.push_back(field);
        break;
    }
  }
  return settings;
}

PVector<RawField> encodeAppearance(const AppearanceSettings& settings) {
  PVector<RawField> fields;
  addU8(fields, kTagDensity, static_cast<uint8_t>(settings.density));
  addU8(fields, kTagFullRefresh, static_cast<uint8_t>(settings.fullRefresh));
  addU8(fields, kTagRefreshEveryN, settings.refreshEveryN);
  addU8(fields, kTagClock24h, settings.clock24h ? 1 : 0);
  addU8(fields, kTagFirstWeekday, static_cast<uint8_t>(settings.firstWeekday));
  addU8(fields, kTagDateOrder, static_cast<uint8_t>(settings.dateOrder));
  addU8(fields, kTagReadingBarTop, settings.readingBarTop ? 1 : 0);
  addUnknown(fields, settings.unknown);
  return fields;
}

HomeSettings decodeHome(const PVector<RawField>& fields) {
  HomeSettings settings;
  TimelineSettings& timeline = settings.timeline;
  uint8_t value = 0;
  for (const RawField& field : fields) {
    RecordId id{};
    if (field.tag == kTagRetiredHomeScreen) {
      continue;  // Home is always the Launcher now
    } else if (field.tag == kTagPinnedNotebook) {
      if (readId(field, id)) addDecodedId(settings.pinnedNotebooks, id, kMaxPinnedNotebooks);
    } else if (field.tag == kTagShowPastEvents) {
      readBool(field, timeline.pastEvents);
    } else if (field.tag == kTagShowCompletedTasks) {
      readBool(field, timeline.completedTasks);
    } else if (field.tag == kTagShowNotes) {
      readBool(field, timeline.notes);
    } else if (field.tag == kTagShowFutureEvents) {
      readBool(field, timeline.futureEvents);
    } else if (field.tag == kTagShowDueTasks) {
      readBool(field, timeline.dueTasks);
    } else if (field.tag == kTagShowBirthdays) {
      readBool(field, timeline.birthdays);
    } else if (field.tag == kTagTimelineNotebook) {
      if (readId(field, id)) addDecodedId(timeline.notebooks, id, kMaxTimelineNotebooks);
    } else if (field.tag == kTagDaysBack) {
      readU16(field, kMaxTimelineDays, timeline.daysBack);
    } else if (field.tag == kTagDaysAhead) {
      readU16(field, kMaxTimelineDays, timeline.daysAhead);
    } else if (field.tag == kTagWeatherHeaders) {
      readBool(field, timeline.weatherHeaders);
    } else if (field.tag == kTagWeatherAheadHours) {
      readU8(field, 0, kMaxWeatherAheadHours, timeline.weatherAheadHours);
    } else if (field.tag >= kTagFirstAgendaCategories && field.tag < kTagFirstAgendaCategories + kAgendaKinds) {
      decodeAgendaCategories(field, timeline.categories[field.tag - kTagFirstAgendaCategories]);
    } else if (field.tag == kTagWidgetRow) {
      decodeWidgetRow(field, settings.widgets);
    } else if (field.tag == kTagScheduleDays) {
      readU8(field, 1, kMaxScheduleDays, settings.widgets.scheduleDays);
    } else if (field.tag == kTagDueTasksShown) {
      if (readU8(field, 0, 2, value)) settings.widgets.dueTasks = static_cast<DueTasksShown>(value);
    } else {
      settings.unknown.push_back(field);
    }
  }
  // No tasks at all isn't a choice in the Agenda view's Tasks row.
  if (!timeline.completedTasks && !timeline.dueTasks) timeline.completedTasks = timeline.dueTasks = true;
  return settings;
}

PVector<RawField> encodeHome(const HomeSettings& settings) {
  PVector<RawField> fields;
  addIds(fields, kTagPinnedNotebook, settings.pinnedNotebooks);
  const TimelineSettings& timeline = settings.timeline;
  addU8(fields, kTagShowPastEvents, timeline.pastEvents ? 1 : 0);
  addU8(fields, kTagShowCompletedTasks, timeline.completedTasks ? 1 : 0);
  addU8(fields, kTagShowNotes, timeline.notes ? 1 : 0);
  addU8(fields, kTagShowFutureEvents, timeline.futureEvents ? 1 : 0);
  addU8(fields, kTagShowDueTasks, timeline.dueTasks ? 1 : 0);
  addU8(fields, kTagShowBirthdays, timeline.birthdays ? 1 : 0);
  addIds(fields, kTagTimelineNotebook, timeline.notebooks);
  addU16(fields, kTagDaysBack, timeline.daysBack);
  addU16(fields, kTagDaysAhead, timeline.daysAhead);
  addU8(fields, kTagWeatherHeaders, timeline.weatherHeaders ? 1 : 0);
  addU8(fields, kTagWeatherAheadHours, timeline.weatherAheadHours);
  for (uint8_t kind = 0; kind < kAgendaKinds; ++kind) {
    const AgendaCategories& shown = timeline.categories[kind];
    if (shown.all()) continue;  // absent: every category
    RawField row;
    row.tag = kTagFirstAgendaCategories + kind;
    row.value.push_back(shown.none ? 1 : 0);
    for (const RecordId& id : shown.tags) row.value.insert(row.value.end(), id.begin(), id.end());
    fields.push_back(std::move(row));
  }
  const WidgetSettings& widgets = settings.widgets;
  RawField row;
  row.tag = kTagWidgetRow;
  for (uint8_t i = 0; i < widgets.shownCount && i < kWidgetKinds; ++i) row.value.push_back(widgets.order[i]);
  fields.push_back(std::move(row));  // always written: an empty row means no widgets
  addU8(fields, kTagScheduleDays, widgets.scheduleDays);
  addU8(fields, kTagDueTasksShown, static_cast<uint8_t>(widgets.dueTasks));
  addUnknown(fields, settings.unknown);
  return fields;
}

NavigationSettings decodeNavigation(const PVector<RawField>& fields) {
  NavigationSettings settings;
  uint8_t value = 0;
  const RawField* launcherShown = nullptr;
  const RawField* launcherHidden = nullptr;
  for (const RawField& field : fields) {
    const unsigned slot = field.tag - kTagFirstButton;
    if (field.tag >= kTagFirstButton && slot < kPimButtonCount * kPressCount) {
      if (readU8(field, 0, kLastButtonAction, value)) settings.actions[slot / kPressCount][slot % kPressCount] = value;
    } else if (field.tag == kTagHomeDoubleTap) {
      if (readU8(field, 0, kLastButtonAction, value)) settings.homeDoubleTap = value;
    } else if (field.tag == kTagRecentNotebook) {
      RecordId id{};
      if (readId(field, id)) addDecodedId(settings.recentNotebooks, id, kMaxRecentNotebooks);
    } else if (field.tag == kTagLauncherShown) {
      launcherShown = &field;
    } else if (field.tag == kTagLauncherHidden) {
      launcherHidden = &field;
    } else {
      settings.unknown.push_back(field);
    }
  }
  if (launcherShown != nullptr || launcherHidden != nullptr) {
    settings.launcher = launcherOrderFrom(
        launcherShown ? launcherShown->value.data() : nullptr, launcherShown ? launcherShown->value.size() : 0,
        launcherHidden ? launcherHidden->value.data() : nullptr, launcherHidden ? launcherHidden->value.size() : 0);
  }
  return settings;
}

// Only chosen actions are written; a missing field means the default.
PVector<RawField> encodeNavigation(const NavigationSettings& settings) {
  PVector<RawField> fields;
  for (unsigned slot = 0; slot < kPimButtonCount * kPressCount; ++slot) {
    const uint8_t value = settings.actions[slot / kPressCount][slot % kPressCount];
    if (value <= kLastButtonAction) addU8(fields, static_cast<uint16_t>(kTagFirstButton + slot), value);
  }
  addIds(fields, kTagRecentNotebook, settings.recentNotebooks);
  if (settings.homeDoubleTap <= kLastButtonAction) addU8(fields, kTagHomeDoubleTap, settings.homeDoubleTap);
  if (!sameLauncherOrder(settings.launcher, LauncherOrder{})) {
    RawField shown;
    shown.tag = kTagLauncherShown;
    RawField hidden;
    hidden.tag = kTagLauncherHidden;
    for (uint8_t i = 0; i < kLauncherAppCount; ++i) {
      (i < settings.launcher.shownCount ? shown : hidden).value.push_back(settings.launcher.apps[i]);
    }
    fields.push_back(std::move(shown));
    fields.push_back(std::move(hidden));
  }
  addUnknown(fields, settings.unknown);
  return fields;
}

CalendarSettings decodeCalendar(const PVector<RawField>& fields) {
  CalendarSettings settings;
  uint8_t value = 0;
  for (const RawField& field : fields) {
    if (field.tag == kTagDayStartHour) {
      if (readU8(field, 0, 23, value)) settings.dayStartHour = value;
    } else if (field.tag == kTagDayEndHour) {
      if (readU8(field, 1, 24, value)) settings.dayEndHour = value;
    } else if (field.tag == kTagMonthTitles) {
      // bool: any non-zero value is true (docs/pim-record-format.md).
      if (field.value.size() == 1) settings.monthTitles = field.value[0] != 0;
    } else if (field.tag == kTagLastView) {
      if (readU8(field, 0, kMaxLastView, value)) settings.lastView = value;
    } else if (field.tag == kTagShowTasks) {
      if (field.value.size() == 1) settings.showTasks = field.value[0] != 0;
    } else if (field.tag == kTagViewRow) {
      // The shown views' ids in order; kept only if valid (each once).
      bool valid = !field.value.empty() && field.value.size() <= CalendarSettings::kViews;
      uint8_t seen = 0;
      for (const uint8_t view : field.value) {
        valid = valid && view <= kMaxLastView && !(seen & (1u << view));
        if (valid) seen = static_cast<uint8_t>(seen | (1u << view));
      }
      if (valid) {
        settings.viewCount = static_cast<uint8_t>(field.value.size());
        for (uint8_t i = 0; i < settings.viewCount; ++i) settings.views[i] = field.value[i];
        // The hidden views follow, in id order (see CalendarSettings::views).
        uint8_t next = settings.viewCount;
        for (uint8_t view = 0; view < CalendarSettings::kViews; ++view) {
          if (!(seen & (1u << view))) settings.views[next++] = view;
        }
      }
    } else {
      settings.unknown.push_back(field);
    }
  }
  if (settings.dayEndHour <= settings.dayStartHour) {
    const CalendarSettings defaults;
    settings.dayStartHour = defaults.dayStartHour;
    settings.dayEndHour = defaults.dayEndHour;
  }
  return settings;
}

PVector<RawField> encodeCalendar(const CalendarSettings& settings) {
  PVector<RawField> fields;
  addU8(fields, kTagDayStartHour, settings.dayStartHour);
  addU8(fields, kTagDayEndHour, settings.dayEndHour);
  addU8(fields, kTagMonthTitles, settings.monthTitles ? 1 : 0);
  addU8(fields, kTagLastView, settings.lastView);
  addU8(fields, kTagShowTasks, settings.showTasks ? 1 : 0);
  RawField row;
  row.tag = kTagViewRow;
  for (uint8_t i = 0; i < settings.viewCount && i < CalendarSettings::kViews; ++i)
    row.value.push_back(settings.views[i]);
  fields.push_back(std::move(row));
  addUnknown(fields, settings.unknown);
  return fields;
}

bool viewShown(const CalendarSettings& settings, const uint8_t view) {
  for (uint8_t i = 0; i < settings.viewCount; ++i) {
    if (settings.views[i] == view) return true;
  }
  return false;
}

bool showView(CalendarSettings& settings, const uint8_t view, const bool shown) {
  if (view >= CalendarSettings::kViews || viewShown(settings, view) == shown) return false;
  if (!shown && settings.viewCount == 1) return false;  // the row keeps one view
  // `views` holds every view: shown ones first. Move `view` to the boundary.
  uint8_t at = 0;
  while (at < CalendarSettings::kViews && settings.views[at] != view) ++at;
  if (at == CalendarSettings::kViews) return false;  // `views` was filled by hand
  if (shown) {
    for (; at > settings.viewCount; --at) settings.views[at] = settings.views[at - 1];
    settings.views[settings.viewCount++] = view;
  } else {
    for (; at + 1 < CalendarSettings::kViews; ++at) settings.views[at] = settings.views[at + 1];
    settings.views[CalendarSettings::kViews - 1] = view;
    --settings.viewCount;
    // The hidden views stay in id order, as decodeCalendar() gives them.
    std::sort(settings.views + settings.viewCount, settings.views + CalendarSettings::kViews);
  }
  return true;
}

bool moveView(CalendarSettings& settings, const uint8_t view, const int direction) {
  for (uint8_t i = 0; i < settings.viewCount; ++i) {
    if (settings.views[i] != view) continue;
    const int to = i + (direction < 0 ? -1 : 1);
    if (to < 0 || to >= settings.viewCount) return false;
    std::swap(settings.views[i], settings.views[to]);
    return true;
  }
  return false;
}

bool widgetShown(const WidgetSettings& settings, const WidgetKind widget) {
  for (uint8_t i = 0; i < settings.shownCount; ++i) {
    if (settings.order[i] == static_cast<uint8_t>(widget)) return true;
  }
  return false;
}

bool showWidget(WidgetSettings& settings, const WidgetKind widget, const bool shown) {
  const auto id = static_cast<uint8_t>(widget);
  if (id >= kWidgetKinds || widgetShown(settings, widget) == shown) return false;
  uint8_t at = 0;
  while (at < kWidgetKinds && settings.order[at] != id) ++at;
  if (at == kWidgetKinds) return false;
  if (shown) {
    for (; at > settings.shownCount; --at) settings.order[at] = settings.order[at - 1];
    settings.order[settings.shownCount++] = id;
  } else {
    for (; at + 1 < kWidgetKinds; ++at) settings.order[at] = settings.order[at + 1];
    settings.order[kWidgetKinds - 1] = id;
    --settings.shownCount;
    std::sort(settings.order + settings.shownCount, settings.order + kWidgetKinds);
  }
  return true;
}

bool moveWidget(WidgetSettings& settings, const WidgetKind widget, const int direction) {
  for (uint8_t i = 0; i < settings.shownCount; ++i) {
    if (settings.order[i] != static_cast<uint8_t>(widget)) continue;
    const int to = i + (direction < 0 ? -1 : 1);
    if (to < 0 || to >= settings.shownCount) return false;
    std::swap(settings.order[i], settings.order[to]);
    return true;
  }
  return false;
}

bool sameWidgetSettings(const WidgetSettings& a, const WidgetSettings& b) {
  return a.shownCount == b.shownCount && a.scheduleDays == b.scheduleDays && a.dueTasks == b.dueTasks &&
         std::equal(a.order, a.order + kWidgetKinds, b.order);
}

bool toggleAgendaCategory(AgendaCategories& shown, const RecordId& tag) {
  if (tag == RecordId{}) {
    shown.none = !shown.none;
    return true;
  }
  const auto found = std::find(shown.tags.begin(), shown.tags.end(), tag);
  if (found != shown.tags.end()) {
    shown.tags.erase(found);
    return true;
  }
  if (shown.tags.size() >= kMaxAgendaCategories) return false;
  shown.tags.push_back(tag);
  return true;
}

bool sameTimelineSettings(const TimelineSettings& a, const TimelineSettings& b) {
  return a.pastEvents == b.pastEvents && a.completedTasks == b.completedTasks && a.notes == b.notes &&
         a.futureEvents == b.futureEvents && a.dueTasks == b.dueTasks && a.birthdays == b.birthdays &&
         a.notebooks == b.notebooks && a.daysBack == b.daysBack && a.daysAhead == b.daysAhead &&
         a.weatherHeaders == b.weatherHeaders && a.weatherAheadHours == b.weatherAheadHours &&
         std::equal(a.categories, a.categories + kAgendaKinds, b.categories);
}

bool sameCalendarSettings(const CalendarSettings& a, const CalendarSettings& b) {
  return a.dayStartHour == b.dayStartHour && a.dayEndHour == b.dayEndHour && a.monthTitles == b.monthTitles &&
         a.lastView == b.lastView && a.showTasks == b.showTasks && a.viewCount == b.viewCount &&
         std::equal(a.views, a.views + CalendarSettings::kViews, b.views);
}

// The host GCC (13) warns "writing 1 byte into a region of size 0
// [-Wstringop-overflow=]" on the inlined copy of NavigationSettings::actions,
// a 2-D array it misreads as 2 bytes long. The copy is correct.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wstringop-overflow"
#endif
PimSettings loadSettings(const PimStore& store) {
  PimSettings settings;
  PVector<RawField> fields;
  if (store.readSettings(kAreaAppearance, fields)) settings.appearance = decodeAppearance(fields);
  fields.clear();
  if (store.readSettings(kAreaHome, fields)) settings.home = decodeHome(fields);
  fields.clear();
  if (store.readSettings(kAreaNavigation, fields)) settings.navigation = decodeNavigation(fields);
  fields.clear();
  if (store.readSettings(kAreaCalendar, fields)) settings.calendar = decodeCalendar(fields);
  fields.clear();
  if (store.readSettings(kAreaItems, fields)) settings.items = decodeItems(fields);
  fields.clear();
  if (store.readSettings(kAreaSecurity, fields)) settings.typing = decodeTyping(fields);
  fields.clear();
  if (store.readSettings(kAreaSharedSecurity, fields)) {
    // Area 13 counts once it exists, even with no PIN in it.
    settings.typing.replacePin(PinHash{});
    for (RawField& f : fields) f.tag = f.tag == kSharedPinTag ? kTagPin : 0;
    const TypingSettings shared = decodeTyping(fields);
    settings.typing.pin = shared.pin;
    for (const RawField& f : shared.unknown) {
      if (f.tag == kTagPin) settings.typing.unknown.push_back(f);
    }
  }
  fields.clear();
  if (store.readSettings(kAreaWeather, fields)) settings.weather = decodeWeather(fields);
  fields.clear();
  if (store.readSettings(kAreaClock, fields)) settings.clock = decodeClock(fields);
  fields.clear();
  if (store.readSettings(kAreaClockState, fields)) settings.clockState = decodeClockState(fields);
  fields.clear();
  if (store.readSettings(kAreaSync, fields)) settings.sync = decodeSync(fields);
  return settings;
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

bool saveAppearance(PimStore& store, const AppearanceSettings& settings) {
  return store.writeSettings(kAreaAppearance, encodeAppearance(settings));
}

bool saveHome(PimStore& store, const HomeSettings& settings) {
  return store.writeSettings(kAreaHome, encodeHome(settings));
}

bool saveNavigation(PimStore& store, const NavigationSettings& settings) {
  return store.writeSettings(kAreaNavigation, encodeNavigation(settings));
}

bool saveCalendar(PimStore& store, const CalendarSettings& settings) {
  return store.writeSettings(kAreaCalendar, encodeCalendar(settings));
}

ItemSettings decodeItems(const PVector<RawField>& fields) {
  ItemSettings settings;
  for (const RawField& field : fields) {
    if (field.tag == kTagRetiredTemplates) {
      continue;  // templates were removed (owner 2026-12-14)
    } else if (field.tag == kTagHighlightNotes) {
      uint8_t perHighlight = 0;
      if (readU8(field, 0, 1, perHighlight)) settings.highlightPerBook = perHighlight == 0;
    } else if (field.tag == kTagHighlightNotebook) {
      RecordId id;
      if (readId(field, id)) settings.highlightNotebook = id;
    } else if (field.tag == kTagHighlightsToNotebook) {
      uint8_t on = 0;
      if (readU8(field, 0, 1, on)) settings.highlightsToNotebook = on == 1;
    } else if (field.tag == kTagLibraryCovers) {
      uint8_t on = 0;
      if (readU8(field, 0, 1, on)) settings.libraryCovers = on == 1;
    } else {
      settings.unknown.push_back(field);
    }
  }
  return settings;
}

PVector<RawField> encodeItems(const ItemSettings& settings) {
  PVector<RawField> fields;
  if (!settings.highlightPerBook) addU8(fields, kTagHighlightNotes, 1);
  if (settings.highlightsToNotebook) addU8(fields, kTagHighlightsToNotebook, 1);
  if (settings.libraryCovers) addU8(fields, kTagLibraryCovers, 1);
  if (!isZeroId(settings.highlightNotebook)) {
    PVector<RecordId> ids;
    ids.push_back(settings.highlightNotebook);
    addIds(fields, kTagHighlightNotebook, ids);
  }
  addUnknown(fields, settings.unknown);
  return fields;
}

bool saveItems(PimStore& store, const ItemSettings& settings) {
  return store.writeSettings(kAreaItems, encodeItems(settings));
}

bool validWordListName(const char* name, const size_t length) {
  if (length == 0 || length > kWordListNameMax) return false;
  for (size_t i = 0; i < length; ++i) {
    const char c = name[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    if (!ok) return false;
  }
  return true;
}

TypingSettings decodeTyping(const PVector<RawField>& fields) {
  TypingSettings settings;
  for (const RawField& field : fields) {
    switch (field.tag) {
      case kTagWordList: {
        const auto* text = reinterpret_cast<const char*>(field.value.data());
        if (validWordListName(text, field.value.size())) settings.wordList.assign(text, field.value.size());
        break;
      }
      case kTagAutoCapitalise:
        if (field.value.size() == 1) settings.autoCapitalise = field.value[0] != 0;
        break;
      case kTagDoubleSpaceStop:
        if (field.value.size() == 1) settings.doubleSpaceStop = field.value[0] != 0;
        break;
      case kTagWakeLock: {
        uint8_t lock = 0;
        if (readU8(field, 0, static_cast<uint8_t>(WakeLock::AfterMinutes), lock)) {
          settings.wakeLock = static_cast<WakeLock>(lock);
        }
        break;
      }
      case kTagLockMinutes: {
        uint16_t minutes = 0;
        if (readU16(field, UINT16_MAX, minutes) && minutes >= 1 && minutes <= kMaxLockMinutes) {
          settings.lockMinutes = minutes;
        }
        break;
      }
      case kTagOwner: {
        const auto* text = reinterpret_cast<const char*>(field.value.data());
        settings.owner.assign(text, utf8Cut(text, field.value.size(), kOwnerInfoMax));
        break;
      }
      case kTagPin: {
        // Unreadable: kept as it is, and taken as a PIN no entry matches
        // (fails closed: private records stay hidden).
        const bool sized = field.value.size() == 4 + kPinSaltSize + kPinHashSize;
        const auto iterations = sized ? static_cast<uint32_t>(readLe(field.value.data(), 4)) : 0;
        if (iterations == 0 || iterations > kPinMaxIterations || settings.pin.isSet()) {
          settings.unknown.push_back(field);
          break;
        }
        settings.pin.iterations = iterations;
        std::memcpy(settings.pin.salt, field.value.data() + 4, kPinSaltSize);
        std::memcpy(settings.pin.hash, field.value.data() + 4 + kPinSaltSize, kPinHashSize);
        break;
      }
      default:
        settings.unknown.push_back(field);
    }
  }
  return settings;
}

PVector<RawField> encodeTyping(const TypingSettings& settings) {
  PVector<RawField> fields;
  RawField list;
  list.tag = kTagWordList;
  list.value.assign(settings.wordList.begin(), settings.wordList.end());
  fields.push_back(std::move(list));
  addU8(fields, kTagAutoCapitalise, settings.autoCapitalise ? 1 : 0);
  addU8(fields, kTagDoubleSpaceStop, settings.doubleSpaceStop ? 1 : 0);
  if (settings.pin.isSet()) {
    RawField pin;
    pin.tag = kTagPin;
    for (int i = 0; i < 4; ++i) pin.value.push_back(static_cast<uint8_t>(settings.pin.iterations >> (8 * i)));
    pin.value.insert(pin.value.end(), settings.pin.salt, settings.pin.salt + kPinSaltSize);
    pin.value.insert(pin.value.end(), settings.pin.hash, settings.pin.hash + kPinHashSize);
    fields.push_back(std::move(pin));
  }
  addU8(fields, kTagWakeLock, static_cast<uint8_t>(settings.wakeLock));
  addU16(fields, kTagLockMinutes, settings.lockMinutes);
  if (!settings.owner.empty()) {
    RawField owner;
    owner.tag = kTagOwner;
    owner.value.assign(settings.owner.begin(), settings.owner.end());
    fields.push_back(std::move(owner));
  }
  addUnknown(fields, settings.unknown);  // an unreadable PIN too, until a new one replaces it
  return fields;
}

bool saveTyping(PimStore& store, const TypingSettings& settings) {
  PVector<RawField> fields = encodeTyping(settings);
  PVector<RawField> pin;
  for (auto it = fields.begin(); it != fields.end();) {
    if (it->tag == kTagPin) {
      pin.push_back(std::move(*it));
      pin.back().tag = kSharedPinTag;
      it = fields.erase(it);
    } else {
      ++it;
    }
  }
  PVector<RawField> current;
  const bool hasShared = store.readSettings(kAreaSharedSecurity, current);
  PVector<RawField> wanted;
  for (const RawField& f : current) {
    if (f.tag != kSharedPinTag) wanted.push_back(f);
  }
  if (!pin.empty()) {  // the readable one comes first; `current` is in tag order
    auto at = std::find_if(wanted.begin(), wanted.end(), [](const RawField& f) { return f.tag > kSharedPinTag; });
    wanted.insert(at, std::move(pin.front()));
  }
  const auto same = [](const PVector<RawField>& a, const PVector<RawField>& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const RawField& x, const RawField& y) {
             return x.tag == y.tag && x.value == y.value;
           });
  };
  // No record written by default: an empty one would mean "no PIN" to paired copies.
  if ((hasShared || !pin.empty()) && !same(wanted, current) && !store.writeSettings(kAreaSharedSecurity, wanted)) {
    return false;
  }
  return store.writeSettings(kAreaSecurity, fields);
}

bool fetchesOnDevice(const WeatherSettings& settings) {
  return settings.source == WeatherSource::Device || settings.source == WeatherSource::Both;
}

bool sameWeatherSettings(const WeatherSettings& a, const WeatherSettings& b) {
  if (a.source != b.source || a.staleHours != b.staleHours || a.defaultPlace != b.defaultPlace ||
      a.warnThreshold != b.warnThreshold || a.wetThreshold != b.wetThreshold || a.temperature != b.temperature ||
      a.wind != b.wind || a.places.size() != b.places.size()) {
    return false;
  }
  for (size_t i = 0; i < a.places.size(); ++i) {
    const WeatherPlace& x = a.places[i];
    const WeatherPlace& y = b.places[i];
    if (x.latitude != y.latitude || x.longitude != y.longitude || x.name != y.name) return false;
  }
  return true;
}

size_t utf8Cut(const char* text, size_t length, const size_t max) {
  if (length <= max) return length;
  length = max;
  while (length > 0 && (static_cast<uint8_t>(text[length]) & 0xC0) == 0x80) --length;
  return length;
}

int findPlace(const WeatherSettings& settings, const int32_t latitude, const int32_t longitude) {
  for (size_t i = 0; i < settings.places.size(); ++i) {
    if (settings.places[i].latitude == latitude && settings.places[i].longitude == longitude) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

bool addPlace(WeatherSettings& settings, const char* name, const size_t length, const int32_t latitude,
              const int32_t longitude) {
  const size_t kept = utf8Cut(name, length, kPlaceNameMax);
  if (kept == 0 || settings.places.size() >= kMaxWeatherPlaces) return false;
  if (latitude < -kMaxLatitude || latitude > kMaxLatitude || longitude < -kMaxLongitude || longitude > kMaxLongitude) {
    return false;
  }
  if (findPlace(settings, latitude, longitude) >= 0) return false;  // one place per position
  WeatherPlace place;
  place.name.assign(name, kept);
  place.latitude = latitude;
  place.longitude = longitude;
  settings.places.push_back(std::move(place));
  return true;
}

bool removePlace(WeatherSettings& settings, const size_t index) {
  if (index >= settings.places.size()) return false;
  settings.places.erase(settings.places.begin() + static_cast<std::ptrdiff_t>(index));
  // The default stays on the same place; if it was the one removed, the first.
  if (settings.defaultPlace == index) {
    settings.defaultPlace = 0;
  } else if (settings.defaultPlace > index) {
    --settings.defaultPlace;
  }
  return true;
}

bool movePlace(WeatherSettings& settings, const size_t index, const int direction) {
  const long target = static_cast<long>(index) + direction;
  if (index >= settings.places.size() || target < 0 || target >= static_cast<long>(settings.places.size())) {
    return false;
  }
  const auto other = static_cast<size_t>(target);
  std::swap(settings.places[index], settings.places[other]);
  // The default follows its place.
  if (settings.defaultPlace == index) {
    settings.defaultPlace = static_cast<uint8_t>(other);
  } else if (settings.defaultPlace == other) {
    settings.defaultPlace = static_cast<uint8_t>(index);
  }
  return true;
}

bool renamePlace(WeatherSettings& settings, const size_t index, const char* name, const size_t length) {
  const size_t kept = utf8Cut(name, length, kPlaceNameMax);
  if (index >= settings.places.size() || kept == 0) return false;
  settings.places[index].name.assign(name, kept);
  return true;
}

bool setDefaultPlace(WeatherSettings& settings, const size_t index) {
  if (index >= settings.places.size()) return false;
  settings.defaultPlace = static_cast<uint8_t>(index);
  return true;
}

WeatherSettings decodeWeather(const PVector<RawField>& fields) {
  WeatherSettings settings;
  uint8_t storedDefault = 0;
  for (const RawField& field : fields) {
    switch (field.tag) {
      case kTagWeatherSource: {
        uint8_t value = 0;
        if (readU8(field, 0, 3, value)) settings.source = static_cast<WeatherSource>(value);
        break;
      }
      case kTagStaleHours:
        readU8(field, 1, kMaxStaleHours, settings.staleHours);
        break;
      case kTagPlace: {
        // i16 latitude, i16 longitude (hundredths, little-endian), then the name.
        if (field.value.size() < 5) break;
        const uint8_t* bytes = field.value.data();
        const char* name = reinterpret_cast<const char*>(bytes + 4);
        addPlace(settings, name, field.value.size() - 4, readI16(bytes), readI16(bytes + 2));
        break;
      }
      case kTagDefaultPlace:
        readU8(field, 0, kMaxWeatherPlaces - 1, storedDefault);
        break;
      case kTagWarnThreshold:
        readU8(field, 1, 100, settings.warnThreshold);
        break;
      case kTagWetThreshold:
        readU8(field, 1, 100, settings.wetThreshold);
        break;
      case kTagTemperatureUnit: {
        uint8_t value = 0;
        if (readU8(field, 0, 1, value)) settings.temperature = static_cast<TemperatureUnit>(value);
        break;
      }
      case kTagWindUnit: {
        uint8_t value = 0;
        if (readU8(field, 0, 2, value)) settings.wind = static_cast<WindUnit>(value);
        break;
      }
      default:
        settings.unknown.push_back(field);
    }
  }
  if (storedDefault < settings.places.size()) settings.defaultPlace = storedDefault;
  return settings;
}

PVector<RawField> encodeWeather(const WeatherSettings& settings) {
  PVector<RawField> fields;
  addU8(fields, kTagWeatherSource, static_cast<uint8_t>(settings.source));
  addU8(fields, kTagStaleHours, settings.staleHours);
  for (const WeatherPlace& place : settings.places) {
    RawField field;
    field.tag = kTagPlace;
    const auto latitude = static_cast<uint16_t>(static_cast<int16_t>(place.latitude));
    const auto longitude = static_cast<uint16_t>(static_cast<int16_t>(place.longitude));
    field.value.push_back(static_cast<uint8_t>(latitude & 0xFF));
    field.value.push_back(static_cast<uint8_t>(latitude >> 8));
    field.value.push_back(static_cast<uint8_t>(longitude & 0xFF));
    field.value.push_back(static_cast<uint8_t>(longitude >> 8));
    field.value.insert(field.value.end(), place.name.begin(), place.name.end());
    fields.push_back(std::move(field));
  }
  addU8(fields, kTagDefaultPlace, settings.defaultPlace);
  addU8(fields, kTagWarnThreshold, settings.warnThreshold);
  addU8(fields, kTagWetThreshold, settings.wetThreshold);
  addU8(fields, kTagTemperatureUnit, static_cast<uint8_t>(settings.temperature));
  addU8(fields, kTagWindUnit, static_cast<uint8_t>(settings.wind));
  addUnknown(fields, settings.unknown);
  return fields;
}

bool sameClockSettings(const ClockSettings& a, const ClockSettings& b) {
  if (a.alarms.size() != b.alarms.size()) return false;
  for (size_t i = 0; i < a.alarms.size(); ++i) {
    const Alarm& x = a.alarms[i];
    const Alarm& y = b.alarms[i];
    if (x.minute != y.minute || x.days != y.days || x.on != y.on || x.label != y.label) return false;
  }
  return a.places == b.places && a.recentTimers == b.recentTimers && a.flashLight == b.flashLight;
}

bool sameClockState(const ClockState& a, const ClockState& b) {
  return a.stopwatchStart == b.stopwatchStart && a.stopwatchBanked == b.stopwatchBanked && a.laps == b.laps &&
         a.timerEnd == b.timerEnd && a.timerLeft == b.timerLeft && a.timerSeconds == b.timerSeconds &&
         a.snoozeUntil == b.snoozeUntil && a.snoozeMinute == b.snoozeMinute && a.snoozeLabel == b.snoozeLabel;
}

ClockSettings decodeClock(const PVector<RawField>& fields) {
  ClockSettings settings;
  for (const RawField& field : fields) {
    switch (field.tag) {
      case kTagWorldPlace:
        if (field.value.size() == 1 && settings.places.size() < kMaxWorldPlaces &&
            std::find(settings.places.begin(), settings.places.end(), field.value[0]) == settings.places.end()) {
          settings.places.push_back(field.value[0]);
        }
        break;
      case kTagAlarm: {
        // u16 minute, u8 days, u8 flags, then the label.
        if (field.value.size() < 4 || settings.alarms.size() >= kMaxAlarms) break;
        const uint8_t* bytes = field.value.data();
        Alarm alarm;
        alarm.minute = static_cast<uint16_t>(readLe(bytes, 2));
        if (alarm.minute >= 24 * 60) break;
        alarm.days = bytes[2] & kEveryDay;
        alarm.on = (bytes[3] & kAlarmOn) != 0;
        const char* label = reinterpret_cast<const char*>(bytes + 4);
        alarm.label.assign(label, utf8Cut(label, field.value.size() - 4, kAlarmLabelMax));
        settings.alarms.push_back(std::move(alarm));
        break;
      }
      case kTagRecentTimer: {
        uint32_t seconds = 0;
        if (settings.recentTimers.size() < kMaxRecentTimers && readU32(field, seconds) && seconds > 0 &&
            seconds <= kMaxTimerSeconds &&
            std::find(settings.recentTimers.begin(), settings.recentTimers.end(), seconds) ==
                settings.recentTimers.end()) {
          settings.recentTimers.push_back(seconds);
        }
        break;
      }
      case kTagFlashLight:
        readBool(field, settings.flashLight);
        break;
      default:
        settings.unknown.push_back(field);
    }
  }
  std::stable_sort(settings.alarms.begin(), settings.alarms.end(),
                   [](const Alarm& a, const Alarm& b) { return a.minute < b.minute; });
  return settings;
}

PVector<RawField> encodeClock(const ClockSettings& settings) {
  PVector<RawField> fields;
  for (const uint8_t place : settings.places) addU8(fields, kTagWorldPlace, place);
  for (const Alarm& alarm : settings.alarms) {
    RawField field;
    field.tag = kTagAlarm;
    appendLe(field.value, alarm.minute, 2);
    field.value.push_back(alarm.days & kEveryDay);
    field.value.push_back(alarm.on ? kAlarmOn : 0);
    field.value.insert(field.value.end(), alarm.label.begin(), alarm.label.end());
    fields.push_back(std::move(field));
  }
  for (const uint32_t seconds : settings.recentTimers) addLe(fields, kTagRecentTimer, seconds, 4);
  if (settings.flashLight) addU8(fields, kTagFlashLight, 1);
  addUnknown(fields, settings.unknown);
  return fields;
}

ClockState decodeClockState(const PVector<RawField>& fields) {
  ClockState state;
  for (const RawField& field : fields) {
    switch (field.tag) {
      case kTagStopwatchStart:
        readTime(field, state.stopwatchStart);
        break;
      case kTagStopwatchBanked:
        readTime(field, state.stopwatchBanked);
        break;
      case kTagLap: {
        uint32_t lap = 0;
        if (state.laps.size() < kMaxLaps && readU32(field, lap)) state.laps.push_back(lap);
        break;
      }
      case kTagTimerEnd:
        readTime(field, state.timerEnd);
        break;
      case kTagTimerLeft: {
        uint32_t left = 0;
        if (readU32(field, left) && left <= kMaxTimerSeconds * 1000u) state.timerLeft = left;
        break;
      }
      case kTagTimerSeconds: {
        uint32_t seconds = 0;
        if (readU32(field, seconds) && seconds <= kMaxTimerSeconds) state.timerSeconds = seconds;
        break;
      }
      case kTagSnooze:
        // i64 until, u16 minute, then the label.
        if (field.value.size() >= 10) {
          const uint8_t* bytes = field.value.data();
          const auto until = static_cast<int64_t>(readLe(bytes, 8));
          const auto minute = static_cast<uint16_t>(readLe(bytes + 8, 2));
          if (until > 0 && minute < 24 * 60) {
            state.snoozeUntil = until;
            state.snoozeMinute = minute;
            const char* label = reinterpret_cast<const char*>(bytes + 10);
            state.snoozeLabel.assign(label, utf8Cut(label, field.value.size() - 10, kAlarmLabelMax));
          }
        }
        break;
      default:
        state.unknown.push_back(field);
    }
  }
  return state;
}

PVector<RawField> encodeClockState(const ClockState& state) {
  PVector<RawField> fields;
  // Only what is in use, so an idle clock's record stays small.
  if (state.stopwatchStart != 0) addLe(fields, kTagStopwatchStart, state.stopwatchStart, 8);
  if (state.stopwatchBanked != 0) addLe(fields, kTagStopwatchBanked, state.stopwatchBanked, 8);
  for (const uint32_t lap : state.laps) addLe(fields, kTagLap, lap, 4);
  if (state.timerEnd != 0) addLe(fields, kTagTimerEnd, state.timerEnd, 8);
  if (state.timerLeft != 0) addLe(fields, kTagTimerLeft, state.timerLeft, 4);
  if (state.timerSeconds != 0) addLe(fields, kTagTimerSeconds, state.timerSeconds, 4);
  if (state.snoozeUntil != 0) {
    RawField field;
    field.tag = kTagSnooze;
    appendLe(field.value, static_cast<uint64_t>(state.snoozeUntil), 8);
    appendLe(field.value, state.snoozeMinute, 2);
    field.value.insert(field.value.end(), state.snoozeLabel.begin(), state.snoozeLabel.end());
    fields.push_back(std::move(field));
  }
  addUnknown(fields, state.unknown);
  return fields;
}

bool saveClock(PimStore& store, const ClockSettings& settings) {
  return store.writeSettings(kAreaClock, encodeClock(settings));
}

bool saveClockState(PimStore& store, const ClockState& state) {
  return store.writeSettings(kAreaClockState, encodeClockState(state));
}

bool saveWeather(PimStore& store, const WeatherSettings& settings) {
  return store.writeSettings(kAreaWeather, encodeWeather(settings));
}

// Area 14 tags (docs/pim-record-format.md).
constexpr uint16_t kTagAutoSync = 1;
constexpr uint16_t kTagSyncInterval = 2;

SyncSettings decodeSync(const PVector<RawField>& fields) {
  SyncSettings settings;
  for (const RawField& field : fields) {
    uint8_t value = 0;
    switch (field.tag) {
      case kTagAutoSync:
        if (readU8(field, 0, 3, value)) settings.mode = value;
        break;
      case kTagSyncInterval:
        if (readU8(field, 15, 60, value) && (value == 15 || value == 30 || value == 60)) {
          settings.intervalMinutes = value;
        }
        break;
      default:
        settings.unknown.push_back(field);
    }
  }
  return settings;
}

PVector<RawField> encodeSync(const SyncSettings& settings) {
  PVector<RawField> fields;
  addU8(fields, kTagAutoSync, settings.mode);
  addU8(fields, kTagSyncInterval, settings.intervalMinutes);
  addUnknown(fields, settings.unknown);
  return fields;
}

bool saveSync(PimStore& store, const SyncSettings& settings) {
  return store.writeSettings(kAreaSync, encodeSync(settings));
}

}  // namespace pim::ui
