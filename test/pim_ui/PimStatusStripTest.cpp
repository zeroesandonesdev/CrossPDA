#include <PimStatusStrip.h>
#include <gtest/gtest.h>

#include <cstring>

using namespace pim::ui;

namespace {

constexpr uint32_t k1432 = 14 * 3600 + 32 * 60 + 15;

}  // namespace

TEST(PimStatusStrip, SpecExample) {
  char text[kStatusClockTextSize];
  formatStatusClock(text, sizeof(text), 20251206, k1432, true, DateOrder::DayMonthYear, kEnglishDateNames);
  EXPECT_STREQ(text, "14:32  Sat 6 Dec");
}

TEST(PimStatusStrip, FollowsFormats) {
  char text[kStatusClockTextSize];
  formatStatusClock(text, sizeof(text), 20251206, k1432, false, DateOrder::MonthDayYear, kEnglishDateNames);
  EXPECT_STREQ(text, "2:32 PM  Sat Dec 6");
}

TEST(PimStatusStrip, TruncatesSafely) {
  char text[8];
  const size_t length =
      formatStatusClock(text, sizeof(text), 20251206, k1432, true, DateOrder::DayMonthYear, kEnglishDateNames);
  EXPECT_EQ(length, strlen(text));
  EXPECT_LT(length, sizeof(text));
}

TEST(PimStatusStrip, KeyChangesEachMinuteOnly) {
  const uint32_t key = statusStripKey(20251206, k1432, 0);
  EXPECT_EQ(key, statusStripKey(20251206, k1432 + 40, 0));
  EXPECT_NE(key, statusStripKey(20251206, k1432 + 45, 0));  // 14:33
  EXPECT_NE(statusStripKey(20251206, 23 * 3600 + 59 * 60, 0), statusStripKey(20251207, 0, 0));
  EXPECT_NE(statusStripKey(20251206, 0, 0), statusStripKey(20251207, 0, 0));
}

TEST(PimStatusStrip, SameDay) {
  const uint32_t key = statusStripKey(20251206, k1432, 0);
  EXPECT_TRUE(sameStripDay(key, statusStripKey(20251206, 0, markBit(StatusMark::Alarm))));
  EXPECT_TRUE(sameStripDay(key, statusStripKey(20251206, 23 * 3600 + 59 * 60, 0)));
  EXPECT_FALSE(sameStripDay(key, statusStripKey(20251207, 0, 0)));
  EXPECT_FALSE(sameStripDay(key, statusStripKey(0, 0, 0)));
  EXPECT_TRUE(sameStripDay(statusStripKey(0, 0, 0), statusStripKey(0, 0, markBit(StatusMark::Private))));
}

TEST(PimStatusStrip, KeyChangesWithMarksAndClock) {
  const uint32_t key = statusStripKey(20251206, k1432, 0);
  EXPECT_NE(key, statusStripKey(20251206, k1432, markBit(StatusMark::Private)));
  EXPECT_NE(key, statusStripKey(0, k1432, 0));
  EXPECT_NE(statusStripKey(0, 0, 0), statusStripKey(0, 0, markBit(StatusMark::Alarm)));
}
