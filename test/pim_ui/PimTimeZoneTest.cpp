#include <PimRecurrence.h>
#include <PimTimeZone.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

using pim::ui::parsePosixZone;
using pim::ui::PosixZone;
using pim::ui::ZoneTime;
using pim::ui::zoneOffsetAt;

namespace {

int64_t utc(const uint32_t date, const int hour, const int minute) {
  return static_cast<int64_t>(pim::dayNumber(date)) * 86400 + hour * 3600 + minute * 60;
}

ZoneTime zoneOf(const char* text) {
  PosixZone zone;
  EXPECT_TRUE(parsePosixZone(text, zone)) << text;
  return ZoneTime(zone);
}

struct TableEntry {
  std::string name;
  std::string tz;
  int quarterHours;
};

// The zones of src/util/Timezones.cpp, read from the source: the table
// file itself needs the firmware's settings.
std::vector<TableEntry> tableEntries() {
  std::ifstream file(PIM_TIMEZONES_SOURCE);
  std::stringstream text;
  text << file.rdbuf();
  const std::string source = text.str();
  const std::regex entry(R"re(\{"([^"]+)",\s*"([^"]+)",\s*(-?\d+)\})re");
  std::vector<TableEntry> entries;
  for (auto it = std::sregex_iterator(source.begin(), source.end(), entry); it != std::sregex_iterator(); ++it) {
    entries.push_back({(*it)[1], (*it)[2], std::stoi((*it)[3])});
  }
  return entries;
}

// Checks a change at `at` (UTC seconds) from offset `before` to `after`.
void expectChange(const char* tz, const int64_t at, const int32_t before, const int32_t after) {
  PosixZone zone;
  ASSERT_TRUE(parsePosixZone(tz, zone)) << tz;
  EXPECT_EQ(zoneOffsetAt(zone, at - 1), before) << tz << " just before " << at;
  EXPECT_EQ(zoneOffsetAt(zone, at), after) << tz << " at " << at;
  // One minute either side, as local clock readings.
  const ZoneTime time(zone);
  uint32_t date = 0;
  uint16_t minute = 0;
  time.split((at - 60) * 1000, date, minute);
  const int64_t localBefore = at - 60 + before;
  EXPECT_EQ(date, pim::dateFromDay(static_cast<int32_t>(localBefore / 86400))) << tz;
  EXPECT_EQ(minute, (localBefore % 86400) / 60) << tz;
  time.split(at * 1000, date, minute);
  const int64_t localAfter = at + after;
  EXPECT_EQ(date, pim::dateFromDay(static_cast<int32_t>(localAfter / 86400))) << tz;
  EXPECT_EQ(minute, (localAfter % 86400) / 60) << tz;
}

}  // namespace

TEST(PimTimeZone, EveryTableZoneParses) {
  const std::vector<TableEntry> entries = tableEntries();
  ASSERT_GT(entries.size(), 90u);
  for (const TableEntry& entry : entries) {
    PosixZone zone;
    ASSERT_TRUE(parsePosixZone(entry.tz.c_str(), zone)) << entry.name << ": " << entry.tz;
    EXPECT_EQ(zone.stdOffset, entry.quarterHours * 900) << entry.name;
  }
}

// Every table zone against the C library's own reading of the same rule,
// each half hour of 2026 and 2027.
TEST(PimTimeZone, AgreesWithTheCLibrary) {
  const char* saved = std::getenv("TZ");
  const std::string restore = saved != nullptr ? saved : "";
  const int64_t first = utc(20260101, 0, 0) - 86400;
  const int64_t last = utc(20280101, 0, 0) + 86400;
  const std::vector<TableEntry> entries = tableEntries();
  EXPECT_GT(entries.size(), 90u);  // not ASSERT: TZ is restored below
  for (const TableEntry& entry : entries) {
    PosixZone zone;
    if (!parsePosixZone(entry.tz.c_str(), zone)) {
      ADD_FAILURE() << entry.name << ": " << entry.tz;
      continue;
    }
    setenv("TZ", entry.tz.c_str(), 1);
    tzset();
    int mismatches = 0;
    for (int64_t t = first; t <= last && mismatches < 3; t += 1800) {
      const time_t at = static_cast<time_t>(t);
      tm local{};
      localtime_r(&at, &local);
      bool dst = false;
      const int32_t offset = zoneOffsetAt(zone, t, &dst);
      if (offset != local.tm_gmtoff || dst != (local.tm_isdst > 0)) {
        ++mismatches;
        ADD_FAILURE() << entry.name << " at " << t << ": " << offset << " vs " << local.tm_gmtoff;
      }
    }
  }
  if (saved != nullptr) {
    setenv("TZ", restore.c_str(), 1);
  } else {
    unsetenv("TZ");
  }
  tzset();
}

TEST(PimTimeZone, KnownChanges) {
  const char* london = "GMT0BST,M3.5.0/1,M10.5.0";
  const char* berlin = "CET-1CEST,M3.5.0,M10.5.0/3";
  const char* newYork = "EST5EDT,M3.2.0,M11.1.0";
  const char* losAngeles = "PST8PDT,M3.2.0,M11.1.0";
  const char* sydney = "AEST-10AEDT,M10.1.0,M4.1.0/3";
  const char* auckland = "NZST-12NZDT,M9.5.0,M4.1.0/3";
  const char* stJohns = "NST3:30NDT,M3.2.0,M11.1.0";
  // Europe changes at 01:00 UTC on the last Sundays of March and October.
  // Jerusalem: the Friday before the last Sunday of March, written as the
  // fourth Thursday at 26:00 standard time.
  expectChange("IST-2IDT,M3.4.4/26,M10.5.0", utc(20260327, 0, 0), 7200, 10800);
  expectChange("IST-2IDT,M3.4.4/26,M10.5.0", utc(20261024, 23, 0), 10800, 7200);
  // Negative rule times: 23:00 the day before, in standard then summer time.
  expectChange("AAA3BBB,M3.2.0/-1,M11.1.0/-1", utc(20260308, 2, 0), -10800, -7200);
  expectChange("AAA3BBB,M3.2.0/-1,M11.1.0/-1", utc(20261101, 1, 0), -7200, -10800);
  expectChange(london, utc(20260329, 1, 0), 0, 3600);
  expectChange(london, utc(20261025, 1, 0), 3600, 0);
  expectChange(london, utc(20270328, 1, 0), 0, 3600);
  expectChange(london, utc(20271031, 1, 0), 3600, 0);
  expectChange(berlin, utc(20260329, 1, 0), 3600, 7200);
  expectChange(berlin, utc(20261025, 1, 0), 7200, 3600);
  expectChange(berlin, utc(20270328, 1, 0), 3600, 7200);
  expectChange(berlin, utc(20271031, 1, 0), 7200, 3600);
  // North America at 02:00 local on the second Sunday of March and the first
  // of November.
  expectChange(newYork, utc(20260308, 7, 0), -18000, -14400);
  expectChange(newYork, utc(20261101, 6, 0), -14400, -18000);
  expectChange(newYork, utc(20270314, 7, 0), -18000, -14400);
  expectChange(newYork, utc(20271107, 6, 0), -14400, -18000);
  expectChange(losAngeles, utc(20260308, 10, 0), -28800, -25200);
  expectChange(losAngeles, utc(20261101, 9, 0), -25200, -28800);
  expectChange(losAngeles, utc(20270314, 10, 0), -28800, -25200);
  expectChange(losAngeles, utc(20271107, 9, 0), -25200, -28800);
  // Half-hour offset with daylight saving.
  expectChange(stJohns, utc(20260308, 5, 30), -12600, -9000);
  expectChange(stJohns, utc(20261101, 4, 30), -9000, -12600);
  // Southern hemisphere: summer time ends in April and starts in Sept/Oct,
  // on the Saturday in UTC.
  expectChange(sydney, utc(20260404, 16, 0), 39600, 36000);
  expectChange(sydney, utc(20261003, 16, 0), 36000, 39600);
  expectChange(sydney, utc(20270403, 16, 0), 39600, 36000);
  expectChange(sydney, utc(20271002, 16, 0), 36000, 39600);
  expectChange(auckland, utc(20260404, 14, 0), 46800, 43200);
  expectChange(auckland, utc(20260926, 14, 0), 43200, 46800);
  expectChange(auckland, utc(20270403, 14, 0), 46800, 43200);
  expectChange(auckland, utc(20270925, 14, 0), 43200, 46800);
}

TEST(PimTimeZone, LocalClockAtTheChange) {
  const ZoneTime london = zoneOf("GMT0BST,M3.5.0/1,M10.5.0");
  uint32_t date = 0;
  uint16_t minute = 0;
  london.split(utc(20260329, 0, 59) * 1000, date, minute);
  EXPECT_EQ(date, 20260329u);
  EXPECT_EQ(minute, 59);  // 00:59 GMT
  london.split(utc(20260329, 1, 0) * 1000, date, minute);
  EXPECT_EQ(minute, 2 * 60);  // then 02:00 BST
  EXPECT_STREQ(london.abbreviation(utc(20260329, 1, 0) * 1000), "BST");
  EXPECT_STREQ(london.abbreviation(utc(20260329, 0, 59) * 1000), "GMT");

  const ZoneTime sydney = zoneOf("AEST-10AEDT,M10.1.0,M4.1.0/3");
  sydney.split(utc(20260404, 15, 59) * 1000, date, minute);
  EXPECT_EQ(date, 20260405u);
  EXPECT_EQ(minute, 2 * 60 + 59);  // 02:59 AEDT
  sydney.split(utc(20260404, 16, 0) * 1000, date, minute);
  EXPECT_EQ(date, 20260405u);
  EXPECT_EQ(minute, 2 * 60);  // back to 02:00 AEST
}

TEST(PimTimeZone, FixedZones) {
  const ZoneTime india = zoneOf("IST-5:30");
  const ZoneTime kathmandu = zoneOf("NPT-5:45");
  const ZoneTime utcZone = zoneOf("UTC0");
  for (const uint32_t date : {20260115u, 20260715u, 20271231u}) {
    EXPECT_EQ(india.offsetAt(utc(date, 12, 0) * 1000), 19800);
    EXPECT_EQ(kathmandu.offsetAt(utc(date, 12, 0) * 1000), 20700);
    EXPECT_EQ(utcZone.offsetAt(utc(date, 12, 0) * 1000), 0);
  }
  uint32_t date = 0;
  uint16_t minute = 0;
  kathmandu.split(utc(20261231, 18, 15) * 1000, date, minute);
  EXPECT_EQ(date, 20270101u);  // past local midnight
  EXPECT_EQ(minute, 0);
  EXPECT_EQ(kathmandu.join(20270101, 0), utc(20261231, 18, 15) * 1000);
  EXPECT_STREQ(india.abbreviation(0), "IST");
}

// A time that happens twice gives the first; a skipped one moves on by the gap.
TEST(PimTimeZone, JoinAroundChanges) {
  const ZoneTime london = zoneOf("GMT0BST,M3.5.0/1,M10.5.0");
  EXPECT_EQ(london.join(20260329, 60 + 30), utc(20260329, 1, 30) * 1000);  // skipped 01:30 is 02:30 BST
  EXPECT_EQ(london.join(20261025, 60 + 30), utc(20261025, 0, 30) * 1000);  // first 01:30, in BST
  EXPECT_EQ(london.join(20260701, 12 * 60), utc(20260701, 11, 0) * 1000);
  EXPECT_EQ(london.join(20260101, 12 * 60), utc(20260101, 12, 0) * 1000);

  const ZoneTime sydney = zoneOf("AEST-10AEDT,M10.1.0,M4.1.0/3");
  EXPECT_EQ(sydney.join(20261004, 2 * 60 + 30), utc(20261003, 16, 30) * 1000);  // skipped: 03:30 AEDT
  EXPECT_EQ(sydney.join(20260405, 2 * 60 + 30), utc(20260404, 15, 30) * 1000);  // first, in AEDT

  // join undoes split for every hour of a year, gaps aside.
  const ZoneTime newYork = zoneOf("EST5EDT,M3.2.0,M11.1.0");
  for (int64_t t = utc(20260101, 0, 0); t < utc(20270101, 0, 0); t += 3600) {
    uint32_t date = 0;
    uint16_t minute = 0;
    newYork.split(t * 1000, date, minute);
    const int64_t back = newYork.join(date, minute);
    // In the repeated hour the first reading is returned.
    if (back != t * 1000) {
      EXPECT_EQ(back, (t - 3600) * 1000) << t;
    }
  }
}

TEST(PimTimeZone, RuleForms) {
  PosixZone zone;
  // Julian days skip 29 Feb; zero-based days count it.
  ASSERT_TRUE(parsePosixZone("AAA-1BBB,J60/0,J300/0", zone));
  EXPECT_EQ(zone.start.kind, pim::ui::TzRule::Kind::Julian);
  EXPECT_EQ(zoneOffsetAt(zone, utc(20280301, 0, 0) - 3600), 7200);  // 1 Mar in a leap year
  EXPECT_EQ(zoneOffsetAt(zone, utc(20280229, 12, 0)), 3600);
  ASSERT_TRUE(parsePosixZone("AAA-1BBB,59/0,299/0", zone));
  EXPECT_EQ(zone.start.kind, pim::ui::TzRule::Kind::ZeroBased);
  EXPECT_EQ(zoneOffsetAt(zone, utc(20280229, 12, 0)), 7200);  // day 59 is 29 Feb in 2028
  // Times past 24 hours and negative ones.
  ASSERT_TRUE(parsePosixZone("IST-2IDT,M3.4.4/26,M10.5.0", zone));
  EXPECT_EQ(zone.start.time, 26 * 3600);
  ASSERT_TRUE(parsePosixZone("AAA3BBB,M3.2.0/-1,M11.1.0/-1:30", zone));
  EXPECT_EQ(zone.start.time, -3600);
  EXPECT_EQ(zone.end.time, -5400);
  // Quoted names; no dst offset means an hour ahead; no rules means the US ones.
  ASSERT_TRUE(parsePosixZone("<+03>-3", zone));
  EXPECT_STREQ(zone.stdName, "+03");
  EXPECT_EQ(zone.stdOffset, 10800);
  ASSERT_TRUE(parsePosixZone("EST5EDT", zone));
  EXPECT_EQ(zone.dstOffset, -14400);
  EXPECT_EQ(zoneOffsetAt(zone, utc(20260308, 7, 0)), -14400);
}

TEST(PimTimeZone, RejectsBadText) {
  PosixZone zone;
  for (const char* bad : {"", "GM0", "GMT", "GMT+", "GMT25", "EST5EDT,M3.2.0", "CET-1CEST,M13.1.0,M10.5.0",
                          "CET-1CEST,M3.6.0,M10.5.0", "CET-1CEST,M3.5.7,M10.5.0", "CET-1CEST,J0,M10.5.0",
                          "CET-1CEST,M3.5.0/200,M10.5.0", "<+03-3", "UTC0 extra"}) {
    EXPECT_FALSE(parsePosixZone(bad, zone)) << bad;
  }
  EXPECT_FALSE(parsePosixZone(nullptr, zone));
}
