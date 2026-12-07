// Repeat rules and occurrence expansion: spec pim-recurrence (tasks 6.1-6.2).
// Dates are checked against std::chrono's calendar, a real calendar that
// shares no code with the store.
#include <gtest/gtest.h>

#include <chrono>
#include <cstring>
#include <string>
#include <vector>

#include "PimRecurrence.h"

using pim::RepeatRule;

namespace {

namespace cr = std::chrono;

uint32_t toDate(cr::year_month_day ymd) {
  return static_cast<uint32_t>(static_cast<int>(ymd.year()) * 10000 + static_cast<unsigned>(ymd.month()) * 100 +
                               static_cast<unsigned>(ymd.day()));
}

cr::year_month_day fromDate(uint32_t date) {
  return cr::year_month_day{cr::year{static_cast<int>(date / 10000)}, cr::month{date / 100 % 100}, cr::day{date % 100}};
}

RepeatRule parsed(const char* text) {
  RepeatRule rule;
  EXPECT_TRUE(pim::parseRule(text, std::strlen(text), rule)) << text;
  return rule;
}

std::string formatted(const RepeatRule& rule) {
  char buf[pim::kMaxRuleText];
  const size_t n = pim::formatRule(rule, buf, sizeof(buf));
  return std::string(buf, n);
}

std::vector<uint32_t> occurrences(const char* rule, uint32_t start, uint32_t from, uint32_t to, uint32_t span = 0,
                                  std::vector<uint32_t> excluded = {}) {
  std::vector<uint32_t> out;
  pim::forEachOccurrence(parsed(rule), start, span, from, to, excluded.data(), excluded.size(), [&](uint32_t d) {
    out.push_back(d);
    return true;
  });
  return out;
}

// The occurrences a rule should give, worked out by brute force with
// std::chrono: every day from the start is tested against the rule's meaning.
std::vector<uint32_t> bruteForce(const RepeatRule& rule, uint32_t start, uint32_t from, uint32_t to) {
  std::vector<uint32_t> out;
  const cr::sys_days first{fromDate(start)};
  const cr::year_month_day s{first};
  const cr::weekday startWd{first};
  // Monday of the start's week.
  const cr::sys_days startMonday = first - (startWd - cr::Monday);
  for (cr::sys_days day = first; toDate(cr::year_month_day{day}) <= to; day += cr::days{1}) {
    const cr::year_month_day ymd{day};
    const uint32_t date = toDate(ymd);
    if (rule.until != 0 && date > rule.until) break;
    const cr::weekday wd{day};
    const unsigned wdIndex = (wd.c_encoding() + 6) % 7;  // Monday = 0
    bool match = false;
    switch (rule.freq) {
      case RepeatRule::Freq::Daily:
        match = (day - first).count() % rule.interval == 0;
        break;
      case RepeatRule::Freq::Weekly: {
        const long week = (day - startMonday).count() / 7;
        const uint8_t days =
            rule.weekdays != 0 ? rule.weekdays : static_cast<uint8_t>(1u << ((startWd.c_encoding() + 6) % 7));
        match = week % rule.interval == 0 && (days & (1u << wdIndex));
        break;
      }
      case RepeatRule::Freq::Monthly: {
        const int months = (static_cast<int>(ymd.year()) - static_cast<int>(s.year())) * 12 +
                           static_cast<int>(static_cast<unsigned>(ymd.month())) -
                           static_cast<int>(static_cast<unsigned>(s.month()));
        if (months % rule.interval != 0) break;
        if (rule.ordinal != 0) {
          const unsigned nth = (static_cast<unsigned>(ymd.day()) - 1) / 7 + 1;
          match = wdIndex == rule.ordinalDay && nth == rule.ordinal;
        } else {
          const unsigned want = rule.monthDay != 0 ? rule.monthDay : static_cast<unsigned>(s.day());
          match = static_cast<unsigned>(ymd.day()) == want;
        }
        break;
      }
      case RepeatRule::Freq::Yearly:
        match = (static_cast<int>(ymd.year()) - static_cast<int>(s.year())) % rule.interval == 0 &&
                ymd.month() == s.month() && ymd.day() == s.day();
        break;
    }
    if (match && date >= from) out.push_back(date);
  }
  return out;
}

}  // namespace

TEST(Dates, MatchARealCalendar) {
  for (cr::sys_days day = cr::sys_days{cr::year{1900} / 1 / 1}; day < cr::sys_days{cr::year{2400} / 1 / 1};
       day += cr::days{1}) {
    const uint32_t date = toDate(cr::year_month_day{day});
    ASSERT_EQ(pim::dayNumber(date), day.time_since_epoch().count()) << date;
    ASSERT_EQ(pim::dateFromDay(day.time_since_epoch().count()), date);
    ASSERT_EQ(pim::weekdayOf(date), static_cast<int>((cr::weekday{day}.c_encoding() + 6) % 7)) << date;
  }
  EXPECT_EQ(pim::addDays(20271231, 1), 20280101u);
  EXPECT_EQ(pim::daysInMonth(2028, 2), 29);
  EXPECT_EQ(pim::daysInMonth(2100, 2), 28);
}

// Spec "Round trip".
TEST(Rules, RoundTrip) {
  const RepeatRule rule = parsed("FREQ=WEEKLY;INTERVAL=2;BYDAY=SA;UNTIL=20270731");
  EXPECT_EQ(rule.freq, RepeatRule::Freq::Weekly);
  EXPECT_EQ(rule.interval, 2);
  EXPECT_EQ(rule.weekdays, 1u << 5);
  EXPECT_EQ(rule.until, 20270731u);
  EXPECT_EQ(formatted(rule), "FREQ=WEEKLY;INTERVAL=2;BYDAY=SA;UNTIL=20270731");

  for (const char* text :
       {"FREQ=DAILY", "FREQ=DAILY;INTERVAL=99", "FREQ=WEEKLY;BYDAY=MO,WE,FR", "FREQ=WEEKLY",
        "FREQ=MONTHLY;BYMONTHDAY=31", "FREQ=MONTHLY;BYDAY=2TU", "FREQ=MONTHLY;INTERVAL=3;BYDAY=4SU", "FREQ=MONTHLY",
        "FREQ=YEARLY;UNTIL=20991231", "FREQ=WEEKLY;INTERVAL=99;BYDAY=MO,TU,WE,TH,FR,SA,SU;UNTIL=20991231"}) {
    EXPECT_EQ(formatted(parsed(text)), text);
  }
  // Parts in another order are accepted and written in the fixed order.
  EXPECT_EQ(formatted(parsed("BYDAY=FR,MO;FREQ=WEEKLY;INTERVAL=1")), "FREQ=WEEKLY;BYDAY=MO,FR");
}

// Spec "Unsupported pattern is rejected", and the rest of the subset's edges.
TEST(Rules, AnythingElseIsRejected) {
  for (const char* text : {
           "FREQ=MONTHLY;BYDAY=-1FR",     // last Friday
           "FREQ=MONTHLY;BYDAY=5FR",      // only 1st-4th
           "FREQ=MONTHLY;BYDAY=FR",       // every Friday of the month
           "FREQ=MONTHLY;BYDAY=1MO,3MO",  // two ordinals
           "FREQ=MONTHLY;BYDAY=1MO;BYMONTHDAY=3",
           "FREQ=MONTHLY;BYMONTHDAY=0",
           "FREQ=MONTHLY;BYMONTHDAY=32",
           "FREQ=MONTHLY;BYMONTHDAY=1,15",
           "FREQ=WEEKLY;BYDAY=1MO",
           "FREQ=WEEKLY;BYDAY=MO,MO",
           "FREQ=WEEKLY;BYMONTHDAY=3",
           "FREQ=DAILY;BYDAY=MO",
           "FREQ=YEARLY;BYMONTHDAY=3",
           "FREQ=YEARLY;BYDAY=1MO",
           "FREQ=DAILY;COUNT=5",
           "FREQ=DAILY;BYMONTH=3",
           "FREQ=HOURLY",
           "FREQ=DAILY;INTERVAL=0",
           "FREQ=DAILY;INTERVAL=100",
           "FREQ=DAILY;UNTIL=20270231",
           "FREQ=DAILY;UNTIL=20270101T000000Z",
           "FREQ=DAILY;FREQ=DAILY",
           "INTERVAL=2",
           "",
           "FREQ=DAILY;",
           "freq=daily",
           "FREQ=WEEKLY;BYDAY=",
       }) {
    RepeatRule rule;
    EXPECT_FALSE(pim::parseRule(text, std::strlen(text), rule)) << text;
  }
}

// Spec "Alternate Saturdays".
TEST(Occurrences, AlternateSaturdays) {
  EXPECT_EQ(occurrences("FREQ=WEEKLY;INTERVAL=2;BYDAY=SA", 20270102, 20270101, 20270131),
            (std::vector<uint32_t>{20270102, 20270116, 20270130}));
}

// Spec "Second Tuesday of the month".
TEST(Occurrences, SecondTuesday) {
  EXPECT_EQ(occurrences("FREQ=MONTHLY;BYDAY=2TU", 20270101, 20270101, 20270331),
            (std::vector<uint32_t>{20270112, 20270209, 20270309}));
}

// Spec "Until a date".
TEST(Occurrences, UntilADateIsIncluded) {
  EXPECT_EQ(occurrences("FREQ=DAILY;UNTIL=20270303", 20270301, 20270301, 20270331),
            (std::vector<uint32_t>{20270301, 20270302, 20270303}));
}

// Spec "Weekly event in a week view".
TEST(Occurrences, WeeklyEventInAWeekView) {
  EXPECT_EQ(occurrences("FREQ=WEEKLY;BYDAY=SA", 20270102, 20270111, 20270117), (std::vector<uint32_t>{20270116}));
}

// Spec "Training cancelled once".
TEST(Occurrences, ExcludedDatesAreSkipped) {
  EXPECT_EQ(occurrences("FREQ=WEEKLY", 20270102, 20270101, 20270131, 0, {20270116}),
            (std::vector<uint32_t>{20270102, 20270109, 20270123, 20270130}));
}

TEST(Occurrences, MultiDayEventsOverlapTheRange) {
  // A three-day event every month on the 30th still shows in the first two
  // days of the next month.
  EXPECT_EQ(occurrences("FREQ=MONTHLY;BYMONTHDAY=30", 20270130, 20270301, 20270301, 2), (std::vector<uint32_t>{}));
  EXPECT_EQ(occurrences("FREQ=MONTHLY;BYMONTHDAY=30", 20270130, 20270201, 20270201, 2),
            (std::vector<uint32_t>{20270130}));
  EXPECT_EQ(occurrences("FREQ=MONTHLY;BYMONTHDAY=30", 20270130, 20270401, 20270401, 2),
            (std::vector<uint32_t>{20270330}));
}

TEST(Occurrences, ShortMonthsAndLeapDays) {
  EXPECT_EQ(occurrences("FREQ=MONTHLY;BYMONTHDAY=31", 20270131, 20270101, 20270630),
            (std::vector<uint32_t>{20270131, 20270331, 20270531}));
  EXPECT_EQ(occurrences("FREQ=YEARLY", 20280229, 20280101, 20361231),
            (std::vector<uint32_t>{20280229, 20320229, 20360229}));
}

// Every supported shape against the brute-force calendar walk, over several
// years and from a range that starts long after the series.
TEST(Occurrences, MatchBruteForceOverAllShapes) {
  const char* rules[] = {
      "FREQ=DAILY",
      "FREQ=DAILY;INTERVAL=3",
      "FREQ=DAILY;INTERVAL=17;UNTIL=20290615",
      "FREQ=WEEKLY",
      "FREQ=WEEKLY;INTERVAL=2;BYDAY=SA",
      "FREQ=WEEKLY;INTERVAL=3;BYDAY=MO,WE,SU",
      "FREQ=WEEKLY;BYDAY=TU,TH;UNTIL=20280229",
      "FREQ=MONTHLY",
      "FREQ=MONTHLY;BYMONTHDAY=29",
      "FREQ=MONTHLY;INTERVAL=2;BYMONTHDAY=31",
      "FREQ=MONTHLY;BYDAY=1MO",
      "FREQ=MONTHLY;INTERVAL=5;BYDAY=4FR",
      "FREQ=YEARLY",
      "FREQ=YEARLY;INTERVAL=4",
  };
  const uint32_t starts[] = {20270102, 20270131, 20280229, 20261230};
  for (const char* text : rules) {
    const RepeatRule rule = parsed(text);
    for (uint32_t start : starts) {
      for (const auto& [from, to] : {std::pair<uint32_t, uint32_t>{20260101, 20311231}, {20300315, 20300704}}) {
        EXPECT_EQ(occurrences(text, start, from, to), bruteForce(rule, start, from, to))
            << text << " from " << start << " in " << from << "-" << to;
      }
    }
  }
}

TEST(Occurrences, NextAndPrevious) {
  const RepeatRule bins = parsed("FREQ=WEEKLY;BYDAY=TU");
  EXPECT_EQ(pim::nextOccurrence(bins, 20270105, 20270104), 20270105u);
  EXPECT_EQ(pim::nextOccurrence(bins, 20270105, 20270106), 20270112u);
  EXPECT_EQ(pim::previousOccurrence(bins, 20270105, 20270121), 20270119u);
  EXPECT_EQ(pim::previousOccurrence(bins, 20270105, 20270104), 0u);
  const RepeatRule leap = parsed("FREQ=YEARLY");
  EXPECT_EQ(pim::previousOccurrence(leap, 20280229, 20310301), 20280229u);
  const RepeatRule ended = parsed("FREQ=DAILY;UNTIL=20270110");
  EXPECT_EQ(pim::nextOccurrence(ended, 20270101, 20270111), 0u);
}
