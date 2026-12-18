#include <PimAgendaPages.h>
#include <PimRecurrence.h>
#include <gtest/gtest.h>

#include <map>
#include <string>

using namespace pim;
using namespace pim::ui;
using LineKind = AgendaLine::Kind;

namespace {

constexpr uint32_t kToday = 20261213;
constexpr uint16_t kNow = 11 * 60 + 30;

AgendaEntry at(int minute, bool floating = false) {
  AgendaEntry e;
  e.kind = AgendaEntry::Kind::Event;
  e.minute = static_cast<int16_t>(minute);
  e.floating = floating;
  return e;
}

// Days with `count` entries at 8:00, 9:00, ...; and who asked for which day.
struct FakeDays {
  std::map<uint32_t, PVector<AgendaEntry>> days;
  std::vector<uint32_t> asked;
  void set(uint32_t date, int count) {
    PVector<AgendaEntry>& day = days[date];
    day.clear();
    for (int i = 0; i < count; ++i) day.push_back(at((8 + i) * 60));
  }
  AgendaTimeline::DayReader reader() {
    return [this](const uint32_t date, PVector<AgendaEntry>& out) {
      asked.push_back(date);
      const auto found = days.find(date);
      out = found == days.end() ? PVector<AgendaEntry>{} : found->second;
    };
  }
};

// "D13" for a date line ("d13" repeated), "N" for Now, "e<minute>" for an entry.
std::string describe(const PVector<AgendaLine>& lines) {
  std::string text;
  for (const AgendaLine& line : lines) {
    if (!text.empty()) text += ' ';
    switch (line.kind) {
      case LineKind::Day:
        text += (line.repeated ? "d" : "D") + std::to_string(line.date % 100);
        break;
      case LineKind::Now:
        text += "N";
        break;
      case LineKind::Entry:
        text += "e" + std::to_string(line.entry.minute);
        break;
    }
  }
  return text;
}

}  // namespace

TEST(PimAgendaPages, TodaysLinesSplitAtNow) {
  PVector<AgendaEntry> entries;
  entries.push_back(at(-1));          // all day
  entries.push_back(at(9 * 60));      // before now
  entries.push_back(at(kNow, true));  // floating task
  entries.push_back(at(12 * 60));
  PVector<AgendaLine> lines;
  const size_t now = agendaDayLines(entries, kToday, true, kNow, lines);
  EXPECT_EQ(describe(lines), "D13 e540 e-1 N e690 e720");
  EXPECT_EQ(now, 2u);  // the all-day entry starts the now page
  lines.clear();
  EXPECT_EQ(agendaDayLines(entries, kToday, false, kNow, lines), 5u);
  EXPECT_EQ(describe(lines), "D13 e-1 e540 e690 e720");
}

TEST(PimAgendaPages, PagesRunAcrossDays) {
  FakeDays days;
  days.set(kToday, 2);  // 8:00 and 9:00, both before now
  days.set(addDays(kToday, 1), 3);
  days.set(addDays(kToday, 2), 0);  // an empty day: its date line only
  days.set(addDays(kToday, 3), 1);
  days.set(addDays(kToday, -1), 4);
  AgendaTimeline timeline;
  timeline.reset(kToday, kNow, addDays(kToday, -1), addDays(kToday, 3), 4, 4, days.reader());
  EXPECT_EQ(timeline.daysRead(), 1u);  // only today until a page needs more
  PVector<AgendaLine> page;
  // The now page repeats today's date, then Now, then tomorrow.
  EXPECT_EQ(timeline.show(0, page), 0);
  EXPECT_EQ(describe(page), "d13 N D14 e480");
  EXPECT_EQ(timeline.show(1, page), 1);
  EXPECT_EQ(describe(page), "d14 e540 e600 D15");
  EXPECT_EQ(timeline.show(2, page), 2);
  EXPECT_EQ(describe(page), "D16 e480");
  EXPECT_FALSE(timeline.hasPage(3));
  EXPECT_EQ(timeline.show(9, page), 2);  // past the last: the last
  // Earlier: today's own morning, then yesterday.
  EXPECT_EQ(timeline.show(-1, page), -1);
  EXPECT_EQ(describe(page), "D13 e480 e540");
  EXPECT_EQ(timeline.show(-2, page), -2);
  EXPECT_EQ(describe(page), "d12 e540 e600 e660");
  EXPECT_EQ(timeline.show(-3, page), -3);
  EXPECT_EQ(describe(page), "D12 e480");
  EXPECT_FALSE(timeline.hasPage(-4));
  EXPECT_EQ(timeline.show(-9, page), -3);
  // Reading earlier days keeps the later pages where they were.
  EXPECT_EQ(timeline.show(1, page), 1);
  EXPECT_EQ(describe(page), "d14 e540 e600 D15");
}

TEST(PimAgendaPages, NothingBeforeNowStartsAtNow) {
  FakeDays days;
  days.set(kToday, 0);
  days.set(addDays(kToday, -1), 1);
  AgendaTimeline timeline;
  timeline.reset(kToday, kNow, addDays(kToday, -1), kToday, 5, 5, days.reader());
  PVector<AgendaLine> page;
  EXPECT_EQ(timeline.show(0, page), 0);
  EXPECT_EQ(describe(page), "d13 N");
  // Today's date line alone isn't a page: the one before is yesterday.
  EXPECT_EQ(timeline.show(-1, page), -1);
  EXPECT_EQ(describe(page), "D12 e480");
  EXPECT_FALSE(timeline.hasPage(-2));
  EXPECT_FALSE(timeline.hasPage(1));
}

TEST(PimAgendaPages, ReadsOnlyTheDaysItNeeds) {
  FakeDays days;
  for (int d = -7; d <= 7; ++d) days.set(addDays(kToday, d), d == 0 ? 0 : 10);
  AgendaTimeline timeline;
  timeline.reset(kToday, kNow, addDays(kToday, -7), addDays(kToday, 7), 6, 6, days.reader());
  PVector<AgendaLine> page;
  timeline.show(0, page);
  EXPECT_EQ(timeline.daysRead(), 2u);  // today and tomorrow fill the now page
  timeline.show(-1, page);
  EXPECT_EQ(timeline.daysRead(), 3u);  // and yesterday
}

TEST(PimAgendaPages, PastPagesHoldTheirOwnRows) {
  FakeDays days;
  days.set(kToday, 3);  // all before now
  AgendaTimeline timeline;
  // The now page has a weather line above it: one row fewer than the past.
  timeline.reset(kToday, kNow, kToday, kToday, 3, 4, days.reader());
  PVector<AgendaLine> page;
  timeline.show(-1, page);
  EXPECT_EQ(describe(page), "D13 e480 e540 e600");
}

TEST(PimAgendaPages, EntryPassed) {
  FakeDays days;
  days.set(kToday, 5);  // 8:00 to 12:00
  AgendaTimeline timeline;
  timeline.reset(kToday, kNow, kToday, kToday, 6, 6, days.reader());
  EXPECT_FALSE(timeline.entryPassed(kNow, kNow + 10));
  EXPECT_FALSE(timeline.entryPassed(kNow, 12 * 60));  // 12:00 is still after Now
  EXPECT_TRUE(timeline.entryPassed(kNow, 12 * 60 + 1));
  EXPECT_TRUE(timeline.entryPassed(12 * 60, 13 * 60));
  EXPECT_FALSE(timeline.entryPassed(12 * 60 + 1, 13 * 60));
}

// An entry at the current minute is after Now; a minute on, it is before it.
TEST(PimAgendaPages, EntryAtNowPassesNextMinute) {
  FakeDays days;
  days.days[kToday].push_back(at(kNow));
  AgendaTimeline timeline;
  timeline.reset(kToday, kNow, kToday, kToday, 6, 6, days.reader());
  PVector<AgendaLine> page;
  timeline.show(0, page);
  EXPECT_EQ(describe(page), "d13 N e690");
  EXPECT_TRUE(timeline.entryPassed(kNow, kNow + 1));
}

// Many all-day entries never push the Now line off the now page.
TEST(PimAgendaPages, NowPageHoldsNow) {
  FakeDays days;
  for (int i = 0; i < 3; ++i) days.days[kToday].push_back(at(-1));
  days.days[kToday].push_back(at(12 * 60));
  AgendaTimeline timeline;
  timeline.reset(kToday, kNow, kToday, kToday, 3, 3, days.reader());
  PVector<AgendaLine> page;
  EXPECT_EQ(timeline.show(0, page), 0);
  EXPECT_EQ(describe(page), "d13 e-1 N");
  EXPECT_EQ(timeline.show(1, page), 1);
  EXPECT_EQ(describe(page), "d13 e720");
  // The all-day entries left out are on the page before.
  EXPECT_EQ(timeline.show(-1, page), -1);
  EXPECT_EQ(describe(page), "D13 e-1 e-1");
  EXPECT_FALSE(timeline.hasPage(-2));
}

TEST(PimAgendaPages, ClockNotSet) {
  FakeDays days;
  AgendaTimeline timeline;
  timeline.reset(0, 0, 0, 0, 6, 6, days.reader());
  PVector<AgendaLine> page;
  EXPECT_EQ(timeline.show(3, page), 0);
  EXPECT_TRUE(page.empty());
  EXPECT_TRUE(days.asked.empty());
}

TEST(PimAgendaPages, AnchorRoundTrip) {
  uint32_t today = 1;
  int page = 1;
  agendaPlace(0, today, page);
  EXPECT_EQ(today, 0u);
  EXPECT_EQ(page, 0);
  EXPECT_EQ(agendaAnchor(kToday, 0), 0);
  EXPECT_EQ(agendaAnchor(0, 3), 0);
  agendaPlace(agendaAnchor(kToday, -3), today, page);
  EXPECT_EQ(today, kToday);
  EXPECT_EQ(page, -3);
  agendaPlace(agendaAnchor(kToday, 2), today, page);
  EXPECT_EQ(page, 2);
  agendaPlace(agendaAnchor(kToday, 5000), today, page);  // kept as the last the anchor holds
  EXPECT_EQ(page, 511);
}
