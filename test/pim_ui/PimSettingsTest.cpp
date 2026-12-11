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
  EXPECT_EQ(s.home.home, HomeScreen::Today);
}

TEST(PimSettings, EmptyRecordDecodesToDefaults) {
  const AppearanceSettings a = decodeAppearance({});
  EXPECT_EQ(a.density, Density::Medium);
  EXPECT_EQ(a.refreshEveryN, 15);
  EXPECT_TRUE(a.unknown.empty());
  EXPECT_EQ(decodeHome({}).home, HomeScreen::Today);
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

TEST(PimSettings, EncodesOneByteFieldsWithDocumentedTags) {
  const PVector<RawField> fields = encodeAppearance(AppearanceSettings{});
  ASSERT_EQ(fields.size(), 6u);
  const RawField* density = findTag(fields, 1);
  ASSERT_NE(density, nullptr);
  ASSERT_EQ(density->value.size(), 1u);
  EXPECT_EQ(density->value[0], 1);  // Medium
  const RawField* weekday = findTag(fields, 5);
  ASSERT_NE(weekday, nullptr);
  EXPECT_EQ(weekday->value[0], 1);  // Monday
  const PVector<RawField> homeFields = encodeHome(HomeSettings{});
  const RawField* home = findTag(homeFields, 1);
  ASSERT_NE(home, nullptr);
  EXPECT_EQ(home->value[0], 0);  // Today
}

TEST(PimSettings, OutOfRangeOrWrongSizeKeepsDefault) {
  const AppearanceSettings a = decodeAppearance({field(1, {9}), field(3, {0}), field(5, {8}), field(6, {1, 2})});
  EXPECT_EQ(a.density, Density::Medium);
  EXPECT_EQ(a.refreshEveryN, 15);
  EXPECT_EQ(a.firstWeekday, Weekday::Monday);
  EXPECT_EQ(a.dateOrder, DateOrder::DayMonthYear);
  EXPECT_EQ(decodeHome({field(1, {5})}).home, HomeScreen::Today);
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

  HomeSettings h = decodeHome({field(1, {1}), field(40, {7})});
  EXPECT_EQ(h.home, HomeScreen::Launcher);
  const PVector<RawField> homeOut = encodeHome(h);
  ASSERT_NE(findTag(homeOut, 40), nullptr);
}

TEST(PimSettings, NewStoreLoadsDefaults) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_EQ(loaded.appearance.density, Density::Medium);
  EXPECT_EQ(loaded.home.home, HomeScreen::Today);
}

TEST(PimSettings, SavedSettingsSurviveRestart) {
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    PimSettings settings = loadSettings(s.store);
    settings.appearance.clock24h = false;
    settings.appearance.dateOrder = DateOrder::MonthDayYear;
    settings.home.home = HomeScreen::Launcher;
    ASSERT_TRUE(saveAppearance(s.store, settings.appearance));
    ASSERT_TRUE(saveHome(s.store, settings.home));
  }
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_FALSE(loaded.appearance.clock24h);
  EXPECT_EQ(loaded.appearance.dateOrder, DateOrder::MonthDayYear);
  EXPECT_EQ(loaded.home.home, HomeScreen::Launcher);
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

// Area 9: the templates notebook round-trips; none is not written.
TEST(PimSettings, ItemsRoundTrip) {
  ItemSettings items;
  EXPECT_TRUE(encodeItems(items).empty());
  items.templatesNotebook[0] = 7;
  items.templatesNotebook[15] = 9;
  const ItemSettings back = decodeItems(encodeItems(items));
  EXPECT_EQ(back.templatesNotebook, items.templatesNotebook);
  PVector<RawField> wrong(1);
  wrong[0].tag = 1;
  wrong[0].value.assign(3, 1);
  EXPECT_TRUE(pim::isZeroId(decodeItems(wrong).templatesNotebook));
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
  EXPECT_EQ(decodeHome({}).timeline.daysBack, 30);
  EXPECT_EQ(decodeHome({}).timeline.daysAhead, 90);

  home.timeline.notes = false;
  home.timeline.birthdays = false;
  home.timeline.daysBack = 7;
  home.timeline.daysAhead = 365;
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
  EXPECT_EQ(ahead->value[0], 365 & 0xFF);  // little-endian
  EXPECT_EQ(ahead->value[1], 365 >> 8);
  const HomeSettings back = decodeHome(fields);
  EXPECT_TRUE(sameTimelineSettings(back.timeline, home.timeline));
  EXPECT_TRUE(back.unknown.empty());

  TimelineSettings other = home.timeline;
  other.dueTasks = false;
  EXPECT_FALSE(sameTimelineSettings(other, home.timeline));

  // A bool of the wrong size keeps its default; timeline tags among unknown ones round-trip.
  const HomeSettings mixed =
      decodeHome({field(30, {1}), field(5, {0, 0}), field(4, {0}), field(31, {2, 3}), field(11, {200, 0})});
  EXPECT_TRUE(mixed.timeline.notes);
  EXPECT_FALSE(mixed.timeline.completedTasks);
  EXPECT_EQ(mixed.timeline.daysAhead, 200);
  ASSERT_EQ(mixed.unknown.size(), 2u);
  const HomeSettings mixedBack = decodeHome(encodeHome(mixed));
  EXPECT_TRUE(sameTimelineSettings(mixedBack.timeline, mixed.timeline));
  ASSERT_EQ(mixedBack.unknown.size(), 2u);
  EXPECT_EQ(mixedBack.unknown[1].value, (PVector<uint8_t>{2, 3}));

  // Days are capped at 365; a wrong size keeps the default.
  const HomeSettings capped = decodeHome({field(10, {0xFF, 0x7F}), field(11, {5})});
  EXPECT_EQ(capped.timeline.daysBack, 365);
  EXPECT_EQ(capped.timeline.daysAhead, 90);

  // Stored and read back through the store.
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    ASSERT_TRUE(saveHome(s.store, home));
  }
  store_test::Device::Session s(device);
  EXPECT_TRUE(sameTimelineSettings(loadSettings(s.store).home.timeline, home.timeline));
}
