#include <gtest/gtest.h>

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

  HomeSettings h = decodeHome({field(1, {1}), field(9, {7})});
  EXPECT_EQ(h.home, HomeScreen::Launcher);
  const PVector<RawField> homeOut = encodeHome(h);
  ASSERT_NE(findTag(homeOut, 9), nullptr);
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
}
