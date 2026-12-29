#include <gtest/gtest.h>

#include <vector>

#include "../pim_store/StoreFixture.h"
#include "PimSettings.h"

using pim::PVector;
using pim::RawField;
using namespace pim::ui;

namespace {

RawField field(uint16_t tag, std::initializer_list<uint8_t> bytes) {
  RawField f;
  f.tag = tag;
  f.value.assign(bytes.begin(), bytes.end());
  return f;
}

const RawField* findTag(const PVector<RawField>& fields, uint16_t tag) {
  for (const RawField& f : fields) {
    if (f.tag == tag) return &f;
  }
  return nullptr;
}

}  // namespace

// Spec pim-appearance and pim-home defaults.
TEST(PimSettings, DefaultsMatchTheSpecs) {
  const PimSettings s;
  EXPECT_EQ(s.appearance.density, Density::Medium);
  EXPECT_EQ(s.appearance.fullRefresh, FullRefresh::OnAppSwitch);
  EXPECT_TRUE(s.appearance.clock24h);
  EXPECT_EQ(s.appearance.firstWeekday, Weekday::Monday);
  EXPECT_EQ(s.appearance.dateOrder, DateOrder::DayMonthYear);
}

TEST(PimSettings, EmptyRecordDecodesToDefaults) {
  const AppearanceSettings a = decodeAppearance({});
  EXPECT_EQ(a.density, Density::Medium);
  EXPECT_EQ(a.refreshEveryN, 15);
  EXPECT_TRUE(a.unknown.empty());
}

TEST(PimSettings, AppearanceRoundTrips) {
  AppearanceSettings a;
  a.density = Density::Large;
  a.fullRefresh = FullRefresh::EveryNChanges;
  a.refreshEveryN = 7;
  a.clock24h = false;
  a.firstWeekday = Weekday::Sunday;
  a.dateOrder = DateOrder::YearMonthDay;
  const AppearanceSettings b = decodeAppearance(encodeAppearance(a));
  EXPECT_EQ(b.density, Density::Large);
  EXPECT_EQ(b.fullRefresh, FullRefresh::EveryNChanges);
  EXPECT_EQ(b.refreshEveryN, 7);
  EXPECT_FALSE(b.clock24h);
  EXPECT_EQ(b.firstWeekday, Weekday::Sunday);
  EXPECT_EQ(b.dateOrder, DateOrder::YearMonthDay);
}

// The reader's status bar position (spec pim-appearance "One status bar while reading").
TEST(PimSettings, ReadingBarAtTheBottomByDefault) { EXPECT_FALSE(AppearanceSettings{}.readingBarTop); }

TEST(PimSettings, ReadingBarTopRoundTrips) {
  AppearanceSettings a;
  a.readingBarTop = true;
  EXPECT_TRUE(decodeAppearance(encodeAppearance(a)).readingBarTop);
}

TEST(PimSettings, ReadingBarOtherValuesReadAsBottom) {
  AppearanceSettings a;
  a.readingBarTop = true;
  PVector<RawField> old;  // a record written before tag 7
  for (const RawField& field : encodeAppearance(a)) {
    if (field.tag != 7) old.push_back(field);
  }
  EXPECT_FALSE(decodeAppearance(old).readingBarTop);
  for (const uint8_t value : {2, 7, 0x80}) {  // 7 and 0x80: values 13.2's strip wrote here
    PVector<RawField> fields = encodeAppearance(a);
    for (RawField& field : fields) {
      if (field.tag == 7) field.value[0] = value;
    }
    EXPECT_FALSE(decodeAppearance(fields).readingBarTop) << static_cast<int>(value);
  }
  PVector<RawField> fields = encodeAppearance(a);
  for (RawField& field : fields) {
    if (field.tag == 7) field.value.push_back(0);  // two bytes
  }
  EXPECT_FALSE(decodeAppearance(fields).readingBarTop);
}

TEST(PimSettings, EncodesOneByteFieldsWithDocumentedTags) {
  const PVector<RawField> fields = encodeAppearance(AppearanceSettings{});
  ASSERT_EQ(fields.size(), 7u);
  const RawField* density = findTag(fields, 1);
  ASSERT_NE(density, nullptr);
  ASSERT_EQ(density->value.size(), 1u);
  EXPECT_EQ(density->value[0], 1);  // Medium
  const RawField* weekday = findTag(fields, 5);
  ASSERT_NE(weekday, nullptr);
  EXPECT_EQ(weekday->value[0], 1);  // Monday
  const RawField* bar = findTag(fields, 7);
  ASSERT_NE(bar, nullptr);
  EXPECT_EQ(bar->value[0], 0);  // the reader's status bar at the bottom
  const PVector<RawField> homeFields = encodeHome(HomeSettings{});
  EXPECT_EQ(findTag(homeFields, 1), nullptr);  // tag 1 is retired
}

TEST(PimSettings, OutOfRangeOrWrongSizeKeepsDefault) {
  const AppearanceSettings a = decodeAppearance({field(1, {9}), field(3, {0}), field(5, {8}), field(6, {1, 2})});
  EXPECT_EQ(a.density, Density::Medium);
  EXPECT_EQ(a.refreshEveryN, 15);
  EXPECT_EQ(a.firstWeekday, Weekday::Monday);
  EXPECT_EQ(a.dateOrder, DateOrder::DayMonthYear);
}

// Area 3 tag 1 held the old home screen choice (Today or Launcher). It is
// read without error and dropped, so it is not written back.
TEST(PimSettings, RetiredHomeScreenTagIsDropped) {
  const HomeSettings h = decodeHome({field(1, {1}), field(40, {7})});
  ASSERT_EQ(h.unknown.size(), 1u);  // only the newer tag 40
  const PVector<RawField> out = encodeHome(h);
  EXPECT_EQ(findTag(out, 1), nullptr);
  EXPECT_NE(findTag(out, 40), nullptr);
}

TEST(PimSettings, AnyNonZeroBoolIsTrue) {
  EXPECT_TRUE(decodeAppearance({field(4, {2})}).clock24h);
  EXPECT_FALSE(decodeAppearance({field(4, {0})}).clock24h);
}

// A newer firmware's fields survive an older firmware changing a setting.
TEST(PimSettings, UnknownFieldsAreKept) {
  AppearanceSettings a = decodeAppearance({field(1, {2}), field(40, {1, 2, 3})});
  ASSERT_EQ(a.unknown.size(), 1u);
  a.density = Density::Small;
  const PVector<RawField> out = encodeAppearance(a);
  const RawField* kept = findTag(out, 40);
  ASSERT_NE(kept, nullptr);
  EXPECT_EQ(kept->value, (PVector<uint8_t>{1, 2, 3}));
  EXPECT_EQ(findTag(out, 1)->value[0], 0);  // Small

  const HomeSettings h = decodeHome({field(40, {7})});
  const PVector<RawField> homeOut = encodeHome(h);
  ASSERT_NE(findTag(homeOut, 40), nullptr);
}

TEST(PimSettings, NewStoreLoadsDefaults) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_EQ(loaded.appearance.density, Density::Medium);
}

TEST(PimSettings, SavedSettingsSurviveRestart) {
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    PimSettings settings = loadSettings(s.store);
    settings.appearance.clock24h = false;
    settings.appearance.dateOrder = DateOrder::MonthDayYear;
    settings.home.timeline.daysAhead = 3;
    ASSERT_TRUE(saveAppearance(s.store, settings.appearance));
    ASSERT_TRUE(saveHome(s.store, settings.home));
  }
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_FALSE(loaded.appearance.clock24h);
  EXPECT_EQ(loaded.appearance.dateOrder, DateOrder::MonthDayYear);
  EXPECT_EQ(loaded.home.timeline.daysAhead, 3);
}

// Spec pim-item-screens "Day view hours are a user setting"; area 8 in
// docs/pim-record-format.md.
TEST(PimSettings, CalendarHours) {
  const CalendarSettings defaults = decodeCalendar({});
  EXPECT_EQ(defaults.dayStartHour, 8);
  EXPECT_EQ(defaults.dayEndHour, 18);

  CalendarSettings early;
  early.dayStartHour = 6;
  early.dayEndHour = 24;
  const PVector<RawField> fields = encodeCalendar(early);
  ASSERT_NE(findTag(fields, 1), nullptr);
  EXPECT_EQ(findTag(fields, 1)->value[0], 6);
  const CalendarSettings back = decodeCalendar(fields);
  EXPECT_EQ(back.dayStartHour, 6);
  EXPECT_EQ(back.dayEndHour, 24);
  EXPECT_FALSE(back.monthTitles);
  early.monthTitles = true;
  EXPECT_TRUE(decodeCalendar(encodeCalendar(early)).monthTitles);
  EXPECT_EQ(back.lastView, 0);
  early.lastView = 2;  // Week boxes
  EXPECT_EQ(decodeCalendar(encodeCalendar(early)).lastView, 2);
  EXPECT_FALSE(back.showTasks);  // Events first
  early.showTasks = true;
  EXPECT_TRUE(decodeCalendar(encodeCalendar(early)).showTasks);

  // An end not after the start: both defaults.
  PVector<RawField> wrong;
  wrong.push_back(field(1, {12}));
  wrong.push_back(field(2, {9}));
  wrong.push_back(field(4, {7}));  // no such view: Day
  const CalendarSettings fixed = decodeCalendar(wrong);
  EXPECT_EQ(fixed.dayStartHour, 8);
  EXPECT_EQ(fixed.dayEndHour, 18);
  EXPECT_EQ(fixed.lastView, 0);

  store_test::Device device;
  {
    store_test::Device::Session s(device);
    ASSERT_TRUE(saveCalendar(s.store, early));
  }
  store_test::Device::Session s(device);
  EXPECT_EQ(loadSettings(s.store).calendar.dayStartHour, 6);
  EXPECT_EQ(loadSettings(s.store).calendar.lastView, 2);
  EXPECT_TRUE(loadSettings(s.store).calendar.showTasks);
}

// Spec pim-item-screens "Calendar views and the view row": which views, in
// what order (owner, 2026-12-09: pick a view, then show, hide or move it).
TEST(PimSettings, CalendarViewRow) {
  CalendarSettings settings;
  const auto row = [](const CalendarSettings& s) {
    std::vector<int> out;
    for (uint8_t i = 0; i < s.viewCount; ++i) out.push_back(s.views[i]);
    return out;
  };
  EXPECT_EQ(row(settings), (std::vector<int>{0, 1, 2, 3}));
  EXPECT_TRUE(showView(settings, 2, false));  // hide Week boxes
  EXPECT_EQ(row(settings), (std::vector<int>{0, 1, 3}));
  EXPECT_FALSE(viewShown(settings, 2));
  EXPECT_FALSE(showView(settings, 2, false));  // already hidden
  EXPECT_TRUE(moveView(settings, 3, -1));      // Month left
  EXPECT_EQ(row(settings), (std::vector<int>{0, 3, 1}));
  EXPECT_FALSE(moveView(settings, 1, 1));   // at the right end
  EXPECT_FALSE(moveView(settings, 2, -1));  // hidden
  EXPECT_EQ((std::vector<int>(settings.views, settings.views + 4)), (std::vector<int>{0, 3, 1, 2}));

  // Saved and read back, the order stays.
  const CalendarSettings back = decodeCalendar(encodeCalendar(settings));
  EXPECT_EQ(row(back), (std::vector<int>{0, 3, 1}));
  EXPECT_TRUE(sameCalendarSettings(back, settings));

  EXPECT_TRUE(showView(settings, 2, true));  // back at the end
  EXPECT_EQ(row(settings), (std::vector<int>{0, 3, 1, 2}));
  for (uint8_t v : {0, 3, 1}) EXPECT_TRUE(showView(settings, v, false));
  EXPECT_EQ(row(settings), (std::vector<int>{2}));
  EXPECT_FALSE(showView(settings, 2, false));  // the last view stays
  EXPECT_FALSE(showView(settings, 9, true));
  EXPECT_EQ((std::vector<int>(settings.views, settings.views + 4)), (std::vector<int>{2, 0, 1, 3}));

  // A saved row lists its views, then the others in id order.
  PVector<RawField> saved;
  RawField two;
  two.tag = 5;
  two.value.push_back(3);
  two.value.push_back(0);
  saved.push_back(two);
  const CalendarSettings read = decodeCalendar(saved);
  EXPECT_EQ((std::vector<int>(read.views, read.views + 4)), (std::vector<int>{3, 0, 1, 2}));
  EXPECT_EQ(read.viewCount, 2);

  // `views` filled by hand without the view: refused, nothing read past it.
  CalendarSettings broken;
  broken.views[2] = 1;  // {0, 1, 1, 3}: no 2
  broken.viewCount = 3;
  EXPECT_FALSE(showView(broken, 2, true));

  // A row repeating a view, or empty, is ignored: all four.
  for (const std::vector<uint8_t>& bad : {std::vector<uint8_t>{1, 1}, std::vector<uint8_t>{}, std::vector<uint8_t>{4},
                                          std::vector<uint8_t>{0, 1, 2, 3, 0}}) {
    PVector<RawField> fields;
    RawField f;
    f.tag = 5;
    for (uint8_t v : bad) f.value.push_back(v);
    fields.push_back(f);
    EXPECT_EQ(row(decodeCalendar(fields)), (std::vector<int>{0, 1, 2, 3}));
  }
}

// Area 9: defaults are not written; tag 1 (the removed templates notebook) is
// dropped when read and never written again.
TEST(PimSettings, ItemsDefaultsAndRetiredTemplatesTag) {
  ItemSettings items;
  EXPECT_TRUE(encodeItems(items).empty());
  PVector<RawField> old(1);
  old[0].tag = 1;
  old[0].value.assign(16, 7);
  const ItemSettings back = decodeItems(old);
  EXPECT_TRUE(back.unknown.empty());
  EXPECT_TRUE(encodeItems(back).empty());
}

// Area 9: the highlight settings; defaults (one note per book, the default notebook) are not written.
TEST(PimSettings, HighlightSettingsRoundTrip) {
  ItemSettings items;
  EXPECT_TRUE(items.highlightPerBook);
  items.highlightPerBook = false;
  items.highlightNotebook[3] = 4;
  const ItemSettings back = decodeItems(encodeItems(items));
  EXPECT_FALSE(back.highlightPerBook);
  EXPECT_EQ(back.highlightNotebook, items.highlightNotebook);
  EXPECT_TRUE(back.unknown.empty());
  PVector<RawField> bad(1);
  bad[0].tag = 2;
  bad[0].value.assign(1, 5);  // out of range: keeps one per book
  EXPECT_TRUE(decodeItems(bad).highlightPerBook);
}

// Area 9 tag 4, Highlights to Notebook: off by default and not written then.
TEST(PimSettings, HighlightsToNotebookRoundTrip) {
  ItemSettings items;
  EXPECT_FALSE(items.highlightsToNotebook);
  EXPECT_TRUE(encodeItems(items).empty());
  items.highlightsToNotebook = true;
  const PVector<RawField> fields = encodeItems(items);
  ASSERT_EQ(fields.size(), 1u);
  EXPECT_EQ(fields[0].tag, 4);
  EXPECT_TRUE(decodeItems(fields).highlightsToNotebook);
  PVector<RawField> bad(1);
  bad[0].tag = 4;
  bad[0].value.assign(1, 7);  // out of range: off
  EXPECT_FALSE(decodeItems(bad).highlightsToNotebook);
}

// Area 9 tag 5, the Library's view (pim-apps-ui 30.5): List by default, not written then.
TEST(PimSettings, LibraryCoversRoundTrip) {
  ItemSettings items;
  EXPECT_FALSE(items.libraryCovers);
  items.libraryCovers = true;
  const PVector<RawField> fields = encodeItems(items);
  ASSERT_EQ(fields.size(), 1u);
  EXPECT_EQ(fields[0].tag, 5);
  EXPECT_TRUE(decodeItems(fields).libraryCovers);
  EXPECT_TRUE(decodeItems(fields).unknown.empty());
  PVector<RawField> bad(1);
  bad[0].tag = 5;
  bad[0].value.assign(1, 2);  // out of range: List
  EXPECT_FALSE(decodeItems(bad).libraryCovers);
}

TEST(PimSettings, TypingRoundTripsAndChecksTheListName) {
  const TypingSettings defaults;
  EXPECT_EQ(defaults.wordList, "en-GB");
  EXPECT_TRUE(defaults.autoCapitalise);
  EXPECT_TRUE(defaults.doubleSpaceStop);
  TypingSettings changed;
  changed.wordList = "en-US";
  changed.autoCapitalise = false;
  const TypingSettings back = decodeTyping(encodeTyping(changed));
  EXPECT_EQ(back.wordList, "en-US");
  EXPECT_FALSE(back.autoCapitalise);
  EXPECT_TRUE(back.doubleSpaceStop);

  pim::PVector<pim::RawField> fields = encodeTyping(changed);
  fields[0].value.assign({'.', '.', '/', 'x'});  // a path, not a name
  EXPECT_EQ(decodeTyping(fields).wordList, "en-GB");

  store_test::Device device;
  {
    store_test::Device::Session s(device);
    ASSERT_TRUE(saveTyping(s.store, changed));
  }
  store_test::Device::Session s(device);
  EXPECT_EQ(loadSettings(s.store).typing.wordList, "en-US");
}

// Spec pim-timeline "What the timeline shows is configurable", "Reach": area 3 tags 3-11.
TEST(PimSettings, TimelineRoundTrips) {
  HomeSettings home;
  EXPECT_TRUE(sameTimelineSettings(decodeHome({}).timeline, TimelineSettings{}));
  EXPECT_EQ(decodeHome({}).timeline.daysBack, 7);
  EXPECT_EQ(decodeHome({}).timeline.daysAhead, 7);
  EXPECT_EQ(decodeHome({}).timeline.weatherAheadHours, 3);  // absent: 3 hours

  home.timeline.notes = false;
  home.timeline.birthdays = false;
  home.timeline.daysBack = 0;
  home.timeline.daysAhead = 5;
  home.timeline.weatherAheadHours = 6;
  pim::RecordId a{};
  a[0] = 1;
  pim::RecordId b{};
  b[0] = 2;
  home.timeline.notebooks.push_back(a);
  home.timeline.notebooks.push_back(b);
  const PVector<RawField> fields = encodeHome(home);
  const RawField* ahead = findTag(fields, 11);
  ASSERT_NE(ahead, nullptr);
  ASSERT_EQ(ahead->value.size(), 2u);
  EXPECT_EQ(ahead->value[0], 5);  // little-endian
  EXPECT_EQ(ahead->value[1], 0);
  const RawField* weather = findTag(fields, 20);
  ASSERT_NE(weather, nullptr);
  EXPECT_EQ(weather->value[0], 6);
  EXPECT_EQ(decodeHome({field(20, {99})}).timeline.weatherAheadHours, 3);  // out of range: kept
  const HomeSettings back = decodeHome(fields);
  EXPECT_TRUE(sameTimelineSettings(back.timeline, home.timeline));
  EXPECT_TRUE(back.unknown.empty());

  TimelineSettings other = home.timeline;
  other.dueTasks = false;
  EXPECT_FALSE(sameTimelineSettings(other, home.timeline));
  other = home.timeline;
  other.weatherAheadHours = 1;
  EXPECT_FALSE(sameTimelineSettings(other, home.timeline));

  // A bool of the wrong size keeps its default; timeline tags among unknown ones round-trip.
  const HomeSettings mixed =
      decodeHome({field(30, {1}), field(5, {0, 0}), field(4, {0}), field(31, {2, 3}), field(11, {200, 0})});
  EXPECT_TRUE(mixed.timeline.notes);
  EXPECT_FALSE(mixed.timeline.completedTasks);
  EXPECT_EQ(mixed.timeline.daysAhead, 7);  // older firmware's 200 days: the Agenda's 7
  ASSERT_EQ(mixed.unknown.size(), 2u);
  const HomeSettings mixedBack = decodeHome(encodeHome(mixed));
  EXPECT_TRUE(sameTimelineSettings(mixedBack.timeline, mixed.timeline));
  ASSERT_EQ(mixedBack.unknown.size(), 2u);
  EXPECT_EQ(mixedBack.unknown[1].value, (PVector<uint8_t>{2, 3}));

  // Days are capped at 7 (design D40); a wrong size keeps the default.
  const HomeSettings capped = decodeHome({field(10, {0xFF, 0x7F}), field(11, {5})});
  EXPECT_EQ(capped.timeline.daysBack, 7);
  EXPECT_EQ(capped.timeline.daysAhead, 7);

  // The Tasks row has no "none": both off (older firmware) reads as All.
  const HomeSettings noTasks = decodeHome({field(4, {0}), field(7, {0})});
  EXPECT_TRUE(noTasks.timeline.completedTasks);
  EXPECT_TRUE(noTasks.timeline.dueTasks);

  // Stored and read back through the store.
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    ASSERT_TRUE(saveHome(s.store, home));
  }
  store_test::Device::Session s(device);
  EXPECT_TRUE(sameTimelineSettings(loadSettings(s.store).home.timeline, home.timeline));
}

// Spec pim-timeline "Agenda by category": area 3 tags 16-19, absent for All.
TEST(PimSettings, AgendaCategoriesRoundTrip) {
  HomeSettings home;
  for (const AgendaCategories& c : decodeHome({}).timeline.categories) EXPECT_TRUE(c.all());
  for (uint16_t tag = 16; tag <= 19; ++tag) EXPECT_EQ(findTag(encodeHome(home), tag), nullptr);

  pim::RecordId work{};
  work[0] = 7;
  pim::RecordId homeTag{};
  homeTag[15] = 9;
  AgendaCategories& tasks = home.timeline.categories[static_cast<uint8_t>(AgendaKind::Tasks)];
  tasks.tags = {homeTag, work};
  AgendaCategories& contacts = home.timeline.categories[static_cast<uint8_t>(AgendaKind::Contacts)];
  contacts.none = true;
  const PVector<RawField> fields = encodeHome(home);
  const RawField* tasksField = findTag(fields, 16);
  ASSERT_NE(tasksField, nullptr);
  ASSERT_EQ(tasksField->value.size(), 33u);
  EXPECT_EQ(tasksField->value[0], 0);
  EXPECT_EQ(tasksField->value[16], 9);  // the first ID's last byte
  EXPECT_EQ(findTag(fields, 17), nullptr);
  const RawField* contactsField = findTag(fields, 19);
  ASSERT_NE(contactsField, nullptr);
  EXPECT_EQ(contactsField->value, (PVector<uint8_t>{1}));
  const HomeSettings back = decodeHome(fields);
  EXPECT_TRUE(sameTimelineSettings(back.timeline, home.timeline));
  EXPECT_TRUE(back.unknown.empty());

  TimelineSettings other = home.timeline;
  other.categories[static_cast<uint8_t>(AgendaKind::Notes)].none = true;
  EXPECT_FALSE(sameTimelineSettings(other, home.timeline));

  // A wrong size or unknown flags keep All; repeated IDs are read once.
  EXPECT_TRUE(decodeHome({field(16, {0, 1, 2})}).timeline.categories[0].all());
  EXPECT_TRUE(decodeHome({field(16, {2})}).timeline.categories[0].all());
  EXPECT_TRUE(decodeHome({field(16, {})}).timeline.categories[0].all());
  RawField twice = field(17, {0});
  for (int copy = 0; copy < 2; ++copy) twice.value.insert(twice.value.end(), work.begin(), work.end());
  EXPECT_EQ(decodeHome({twice}).timeline.categories[1].tags.size(), 1u);

  // Stored and read back through the store.
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    ASSERT_TRUE(saveHome(s.store, home));
  }
  store_test::Device::Session s(device);
  EXPECT_TRUE(sameTimelineSettings(loadSettings(s.store).home.timeline, home.timeline));
}

// From All a tick keeps only that category; unticking the last gives All.
TEST(PimSettings, ToggleAgendaCategory) {
  AgendaCategories c;
  pim::RecordId work{};
  work[0] = 1;
  pim::RecordId homeTag{};
  homeTag[0] = 2;
  ASSERT_TRUE(toggleAgendaCategory(c, homeTag));
  EXPECT_FALSE(c.all());
  EXPECT_EQ(c.tags, (PVector<pim::RecordId>{homeTag}));
  ASSERT_TRUE(toggleAgendaCategory(c, work));
  EXPECT_EQ(c.tags.size(), 2u);
  ASSERT_TRUE(toggleAgendaCategory(c, pim::RecordId{}));
  EXPECT_TRUE(c.none);
  ASSERT_TRUE(toggleAgendaCategory(c, homeTag));
  ASSERT_TRUE(toggleAgendaCategory(c, work));
  ASSERT_TRUE(toggleAgendaCategory(c, pim::RecordId{}));
  EXPECT_TRUE(c.all());
  // At most kMaxAgendaCategories.
  for (uint8_t i = 1; i <= kMaxAgendaCategories; ++i) {
    pim::RecordId id{};
    id[1] = i;
    ASSERT_TRUE(toggleAgendaCategory(c, id));
  }
  pim::RecordId extra{};
  extra[2] = 1;
  EXPECT_FALSE(toggleAgendaCategory(c, extra));
  EXPECT_EQ(c.tags.size(), kMaxAgendaCategories);
}

// Spec pim-weather "Saved places", "Units", pim-home "Weather source": area 5.
TEST(PimSettings, WeatherRoundTripsAndKeepsPlacesInOrder) {
  const WeatherSettings defaults = decodeWeather({});
  EXPECT_EQ(defaults.source, WeatherSource::Device);
  EXPECT_EQ(defaults.staleHours, 3);
  EXPECT_EQ(defaults.temperature, TemperatureUnit::Celsius);  // spec "Defaults": °C and mph
  EXPECT_EQ(defaults.wind, WindUnit::Mph);
  EXPECT_EQ(defaults.warnThreshold, 50);
  EXPECT_EQ(defaults.wetThreshold, 50);
  EXPECT_TRUE(defaults.places.empty());

  WeatherSettings w;
  w.source = WeatherSource::Both;
  w.staleHours = 6;
  w.warnThreshold = 70;
  w.wetThreshold = 40;
  w.temperature = TemperatureUnit::Fahrenheit;
  w.wind = WindUnit::MetresPerSecond;
  ASSERT_TRUE(addPlace(w, "Home", 4, 5277, -122));
  ASSERT_TRUE(addPlace(w, "Club", 4, -5, 17999));
  ASSERT_TRUE(setDefaultPlace(w, 1));
  const WeatherSettings back = decodeWeather(encodeWeather(w));
  EXPECT_TRUE(sameWeatherSettings(w, back));
  ASSERT_EQ(back.places.size(), 2u);
  EXPECT_EQ(back.places[1].name, "Club");
  EXPECT_EQ(back.places[1].latitude, -5);
  EXPECT_EQ(back.places[0].longitude, -122);
  EXPECT_EQ(back.defaultPlace, 1);

  // Unknown tags are kept; out-of-range values keep the defaults.
  WeatherSettings odd = decodeWeather({field(1, {9}), field(2, {0}), field(5, {101}), field(8, {3}), field(40, {1})});
  EXPECT_EQ(odd.source, WeatherSource::Device);
  EXPECT_EQ(odd.staleHours, 3);
  EXPECT_EQ(odd.warnThreshold, 50);
  EXPECT_EQ(odd.wind, WindUnit::Mph);
  ASSERT_NE(findTag(encodeWeather(odd), 40), nullptr);

  // A bad place is dropped; a default past the end is the first place.
  const WeatherSettings bad = decodeWeather({field(3, {0x10, 0x27, 0, 0, 'X'}),  // latitude 100.00
                                             field(3, {0, 0, 0, 0}),             // no name
                                             field(3, {1, 0, 2, 0, 'O', 'k'}), field(4, {5})});
  ASSERT_EQ(bad.places.size(), 1u);
  EXPECT_EQ(bad.places[0].name, "Ok");
  EXPECT_EQ(bad.defaultPlace, 0);

  store_test::Device device;
  {
    store_test::Device::Session s(device);
    ASSERT_TRUE(saveWeather(s.store, w));
  }
  store_test::Device::Session s(device);
  EXPECT_TRUE(sameWeatherSettings(loadSettings(s.store).weather, w));
}

TEST(PimSettings, WeatherPlaceListChanges) {
  WeatherSettings w;
  ASSERT_TRUE(addPlace(w, "A", 1, 0, 0));
  ASSERT_TRUE(addPlace(w, "B", 1, 100, 100));
  ASSERT_TRUE(addPlace(w, "C", 1, 200, 200));
  EXPECT_FALSE(addPlace(w, "", 0, 0, 0));
  EXPECT_FALSE(addPlace(w, "Far", 3, 9001, 0));
  ASSERT_TRUE(setDefaultPlace(w, 2));
  // The default follows its place when moved or when one above is removed.
  ASSERT_TRUE(movePlace(w, 2, -1));
  EXPECT_EQ(w.places[1].name, "C");
  EXPECT_EQ(w.defaultPlace, 1);
  EXPECT_FALSE(movePlace(w, 0, -1));
  ASSERT_TRUE(removePlace(w, 0));
  EXPECT_EQ(w.places[0].name, "C");
  EXPECT_EQ(w.defaultPlace, 0);
  ASSERT_TRUE(removePlace(w, 0));  // the default itself: the first place
  EXPECT_EQ(w.places[0].name, "B");
  EXPECT_EQ(w.defaultPlace, 0);
  ASSERT_TRUE(renamePlace(w, 0, "Club", 4));
  EXPECT_EQ(w.places[0].name, "Club");
  // Names are cut at a character boundary.
  const std::string longName = std::string(39, 'a') + "\xC3\xA9";  // 41 bytes, é last
  ASSERT_TRUE(renamePlace(w, 0, longName.data(), longName.size()));
  EXPECT_EQ(w.places[0].name.size(), 39u);
  // One place per position.
  EXPECT_EQ(findPlace(w, 100, 100), 0);
  EXPECT_EQ(findPlace(w, 0, 0), -1);
  EXPECT_FALSE(addPlace(w, "Again", 5, 100, 100));
  EXPECT_EQ(w.places.size(), 1u);
  for (int i = 1; i <= 20; ++i) addPlace(w, "P", 1, i * 10, 0);
  EXPECT_EQ(w.places.size(), kMaxWeatherPlaces);
}

// Area 4 tags 9 and 10 (docs/pim-record-format.md): the Launcher's apps.
TEST(PimSettings, LauncherOrderRoundTrips) {
  NavigationSettings settings;
  // The default order is not written: old stores and new ones read the same.
  EXPECT_EQ(findTag(encodeNavigation(settings), 9), nullptr);
  EXPECT_EQ(findTag(encodeNavigation(settings), 10), nullptr);
  ASSERT_TRUE(showApp(settings.launcher, LauncherApp::Trash, false));
  ASSERT_TRUE(moveApp(settings.launcher, LauncherApp::Notes, -1));
  const PVector<RawField> fields = encodeNavigation(settings);
  const RawField* shown = findTag(fields, 9);
  const RawField* hidden = findTag(fields, 10);
  ASSERT_NE(shown, nullptr);
  ASSERT_NE(hidden, nullptr);
  EXPECT_EQ(shown->value.size(), kLauncherAppCount - 1u);
  EXPECT_EQ(shown->value[2], static_cast<uint8_t>(LauncherApp::Notes));
  ASSERT_EQ(hidden->value.size(), 1u);
  EXPECT_EQ(hidden->value[0], static_cast<uint8_t>(LauncherApp::Trash));
  const NavigationSettings decoded = decodeNavigation(fields);
  EXPECT_TRUE(sameLauncherOrder(decoded.launcher, settings.launcher));
  EXPECT_TRUE(decoded.unknown.empty());
}

// A store written before an app existed: the new app joins the end of the
// shown apps; unknown ids are dropped.
TEST(PimSettings, LauncherNewAppsAppended) {
  PVector<RawField> fields;
  fields.push_back(field(9, {9, 0, 1, 2, 3, 4, 5, 6, 7, 99}));
  fields.push_back(field(10, {8}));
  const NavigationSettings decoded = decodeNavigation(fields);
  const LauncherOrder& order = decoded.launcher;
  ASSERT_EQ(order.shownCount, 13);
  EXPECT_EQ(order.apps[0], static_cast<uint8_t>(LauncherApp::Settings));
  EXPECT_EQ(order.apps[9], static_cast<uint8_t>(LauncherApp::Sync));       // new: appended
  EXPECT_EQ(order.apps[10], static_cast<uint8_t>(LauncherApp::Files));     // new: appended
  EXPECT_EQ(order.apps[11], static_cast<uint8_t>(LauncherApp::News));      // new: appended
  EXPECT_EQ(order.apps[12], static_cast<uint8_t>(LauncherApp::Projects));  // new: appended, last
  EXPECT_EQ(order.apps[13], static_cast<uint8_t>(LauncherApp::Trash));     // hidden
  EXPECT_FALSE(appShown(order, LauncherApp::Trash));
}

TEST(PimSettings, LauncherOrderSurvivesRestart) {
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    PimSettings settings = loadSettings(s.store);
    ASSERT_TRUE(showApp(settings.navigation.launcher, LauncherApp::Trash, false));
    ASSERT_TRUE(saveNavigation(s.store, settings.navigation));
  }
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_FALSE(appShown(loaded.navigation.launcher, LauncherApp::Trash));
  EXPECT_EQ(loaded.navigation.launcher.shownCount, kLauncherAppCount - 1);
}

// Only tag 10: the hidden apps go, the rest stay in id order.
TEST(PimSettings, LauncherHiddenWithoutShown) {
  PVector<RawField> fields;
  fields.push_back(field(10, {8, 10}));
  const LauncherOrder& order = decodeNavigation(fields).launcher;
  ASSERT_EQ(order.shownCount, kLauncherAppCount - 2);
  EXPECT_EQ(order.apps[7], static_cast<uint8_t>(LauncherApp::Books));
  EXPECT_EQ(order.apps[8], static_cast<uint8_t>(LauncherApp::Settings));
  EXPECT_EQ(order.apps[9], static_cast<uint8_t>(LauncherApp::Files));
  EXPECT_EQ(order.apps[10], static_cast<uint8_t>(LauncherApp::News));
  EXPECT_EQ(order.apps[11], static_cast<uint8_t>(LauncherApp::Projects));
  EXPECT_FALSE(appShown(order, LauncherApp::Trash));
  EXPECT_FALSE(appShown(order, LauncherApp::Sync));  // hidden by the user (id 10)
}

// An empty tag 9: no app is placed, so every app not hidden is appended.
// pim-projects D11: a list stored before News and Projects gets both at
// the end, Projects last.
TEST(PimSettings, LauncherListFromBeforeNewsGetsProjectsLast) {
  PVector<RawField> fields;
  fields.push_back(field(9, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}));
  fields.push_back(field(10, {}));
  const LauncherOrder order = decodeNavigation(fields).launcher;
  ASSERT_EQ(order.shownCount, kLauncherAppCount);
  EXPECT_EQ(order.apps[11], static_cast<uint8_t>(LauncherApp::Files));
  EXPECT_EQ(order.apps[12], static_cast<uint8_t>(LauncherApp::News));
  EXPECT_EQ(order.apps[13], static_cast<uint8_t>(LauncherApp::Projects));
}

TEST(PimSettings, LauncherEmptyShown) {
  PVector<RawField> fields;
  fields.push_back(field(9, {}));
  EXPECT_TRUE(sameLauncherOrder(decodeNavigation(fields).launcher, LauncherOrder{}));
  fields.push_back(field(10, {0}));
  const LauncherOrder& order = decodeNavigation(fields).launcher;
  EXPECT_EQ(order.shownCount, kLauncherAppCount - 1);  // Calendar hidden
  EXPECT_EQ(order.apps[0], static_cast<uint8_t>(LauncherApp::Contacts));
  EXPECT_EQ(order.apps[13], static_cast<uint8_t>(LauncherApp::Calendar));
}

// A reorder with nothing hidden is written (tag 10 empty) and read back.
TEST(PimSettings, LauncherReorderRoundTrips) {
  NavigationSettings settings;
  ASSERT_TRUE(moveApp(settings.launcher, LauncherApp::Files, -1));
  const PVector<RawField> fields = encodeNavigation(settings);
  const RawField* shown = findTag(fields, 9);
  const RawField* hidden = findTag(fields, 10);
  ASSERT_NE(shown, nullptr);
  EXPECT_EQ(shown->value.size(), kLauncherAppCount + 0u);
  EXPECT_TRUE(hidden == nullptr || hidden->value.empty());
  const LauncherOrder decoded = decodeNavigation(fields).launcher;
  EXPECT_TRUE(sameLauncherOrder(decoded, settings.launcher));
  EXPECT_EQ(decoded.apps[10], static_cast<uint8_t>(LauncherApp::Files));  // past Sync
}

// Area 14, automatic sync (hub-desktop-redesign 11.2): Off and 30 minutes by default.
TEST(PimSettings, AutoSyncDefaultsToOffAndRoundTrips) {
  store_test::Device device;
  store_test::Device::Session s(device);
  EXPECT_EQ(loadSettings(s.store).sync.mode, 0);
  EXPECT_EQ(loadSettings(s.store).sync.intervalMinutes, 30);
  SyncSettings sync;
  sync.mode = 2;
  sync.intervalMinutes = 15;
  sync.unknown.push_back(field(9, {1}));
  ASSERT_TRUE(saveSync(s.store, sync));
  const SyncSettings loaded = loadSettings(s.store).sync;
  EXPECT_EQ(loaded.mode, 2);
  EXPECT_EQ(loaded.intervalMinutes, 15);
  ASSERT_EQ(loaded.unknown.size(), 1u);  // a newer firmware's field is kept
  const SyncSettings bad = decodeSync({field(1, {4}), field(2, {45})});
  EXPECT_EQ(bad.mode, 0);
  EXPECT_EQ(bad.intervalMinutes, 30);
}
