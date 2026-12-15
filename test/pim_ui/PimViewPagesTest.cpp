// The record views' pages and the task Details choices (pim-apps-ui 21.4-21.6).
#include <PimEventEdit.h>
#include <PimRecurrence.h>
#include <PimTaskEdit.h>
#include <PimViewPages.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

using namespace pim;
using namespace pim::ui;

namespace {

// Every byte 10 px wide.
int fixedWidth(const char*, const size_t length) { return static_cast<int>(length) * 10; }

std::vector<std::string> wrap(const char* text, const int width, const size_t maxLines = 100) {
  PVector<TextLine> lines;
  wrapLines(text, std::strlen(text), width, fixedWidth, maxLines, lines);
  std::vector<std::string> out;
  for (const TextLine& line : lines) out.emplace_back(text + line.start, line.length);
  return out;
}

}  // namespace

// ---- Pages (19.5's views: notes not cut, subtasks paged on screen) ----

TEST(PimViewPages, NotesWrapToWholeWords) {
  EXPECT_EQ(wrap("call the bank about the loan", 100),
            (std::vector<std::string>{"call the", "bank about", "the loan"}));
  EXPECT_EQ(wrap("one\n\ntwo", 100), (std::vector<std::string>{"one", "", "two"}));
  EXPECT_EQ(wrap("abcdefghijkl", 50), (std::vector<std::string>{"abcde", "fghij", "kl"}));
  EXPECT_EQ(wrap("  lead", 100), (std::vector<std::string>{"lead"}));
  EXPECT_TRUE(wrap("", 100).empty());
}

TEST(PimViewPages, WrappingKeepsCharactersWhole) {
  // "é" is two bytes: never split between them.
  const std::vector<std::string> lines = wrap("\xC3\xA9\xC3\xA9\xC3\xA9", 30);
  ASSERT_EQ(lines.size(), 3u);
  EXPECT_EQ(lines[0], "\xC3\xA9");
}

// A pasted Windows note: "\r\n" and a lone "\r" break lines too.
TEST(PimViewPages, CarriageReturnsBreakLines) {
  PVector<TextLine> out;
  const std::string text = "one\r\ntwo\rthree\r\n\r\nfour";
  ASSERT_TRUE(wrapLines(text.data(), text.size(), 1000, [](const char*, size_t n) { return static_cast<int>(n); },
                        10, out));
  std::vector<std::string> lines;
  for (const TextLine& l : out) lines.emplace_back(text.data() + l.start, l.length);
  EXPECT_EQ(lines, (std::vector<std::string>{"one", "two", "three", "", "four"}));
}

TEST(PimViewPages, WrappingStopsAtTheLimit) {
  PVector<TextLine> lines;
  EXPECT_FALSE(wrapLines("a b c d", 7, 10, fixedWidth, 2, lines));
  EXPECT_EQ(lines.size(), 2u);
  EXPECT_TRUE(wrapLines("a b", 3, 10, fixedWidth, 2, lines));
}

TEST(PimViewPages, LongNotesRunOnToTheNextPage) {
  // 30 note lines of 20 px: 10 on the first page (200 px left under the
  // title), 15 on each later page (300 px).
  std::vector<ViewBlock> blocks(30, ViewBlock{20, 0});
  uint16_t starts[31];
  const uint16_t pages = pageBlocks(blocks.data(), blocks.size(), 200, 300, 2, 24, starts);
  ASSERT_EQ(pages, 3u);
  EXPECT_EQ(starts[1], 10u);
  EXPECT_EQ(starts[2], 25u);
}

TEST(PimViewPages, SubtasksArePagedByTapAreas) {
  // Subtask rows of 10 px take 2 tap areas each: room for many by height,
  // but 24 taps less the title's 2 is 11 rows on the first page, then 12.
  std::vector<ViewBlock> blocks(30, ViewBlock{10, 2});
  uint16_t starts[31];
  const uint16_t pages = pageBlocks(blocks.data(), blocks.size(), 1000, 1000, 2, 24, starts);
  ASSERT_EQ(pages, 3u);
  EXPECT_EQ(starts[1], 11u);
  EXPECT_EQ(starts[2], 23u);
}

// The contact view's old pageStarts cases, now through pageBlocks.
TEST(PimViewPages, BlocksGoWholeToTheNextPage) {
  uint16_t starts[8];
  const ViewBlock lines[] = {{40, 0}, {40, 0}, {40, 0}, {40, 0}, {120, 0}};
  ASSERT_EQ(pageBlocks(lines, 5, 100, 130, 0, 26, starts), 3);  // 2 lines; 3 lines; then the block
  EXPECT_EQ(std::vector<uint16_t>(starts, starts + 3), (std::vector<uint16_t>{0, 2, 4}));
  EXPECT_EQ(pageBlocks(lines, 0, 100, 130, 0, 26, starts), 1);
}

TEST(PimViewPages, OversizedBlockHasAPageOfItsOwn) {
  const ViewBlock blocks[] = {{50, 0}, {500, 0}, {50, 0}};
  uint16_t starts[4];
  EXPECT_EQ(pageBlocks(blocks, 3, 100, 100, 0, 24, starts), 3u);
  EXPECT_EQ(starts[1], 1u);
  EXPECT_EQ(starts[2], 2u);
  EXPECT_EQ(pageBlocks(blocks, 0, 100, 100, 0, 24, starts), 1u);
}

// ---- 21.4 Details choices ----

// Spec "Due a week today".
TEST(PimTaskDetails, DueAWeekToday) {
  EXPECT_EQ(quickDueDate(QuickDue::InAWeek, 20261214), 20261221u);
  EXPECT_EQ(weekdayOf(20261221), weekdayOf(20261214));
}

// Spec "Repeating on chosen days": Every X day, Monday and Thursday.
TEST(PimTaskDetails, RepeatingOnChosenDays) {
  Item task;
  task.roles = kRoleTask;
  const uint8_t monThu = (1u << 0) | (1u << 3);
  ASSERT_TRUE(setRepeatWeekdays(task, monThu, 20261214));
  ASSERT_TRUE(task.dueDate.has_value());
  EXPECT_EQ(*task.dueDate, 20261214u);
  EXPECT_EQ(repeatChoiceOf(task.repeatRule, *task.dueDate), RepeatChoice::Weekdays);
  EXPECT_EQ(repeatWeekdays(task.repeatRule, *task.dueDate), monThu);
  RepeatRule rule;
  ASSERT_TRUE(parseRule(task.repeatRule.data(), task.repeatRule.size(), rule));
  EXPECT_EQ(nextOccurrence(rule, 20261214, 20261215), 20261217u);  // Thursday
  EXPECT_EQ(nextOccurrence(rule, 20261214, 20261218), 20261221u);  // Monday
  char text[32];
  weekdaysText(monThu, kEnglishDateNames.weekdays, text, sizeof(text));
  EXPECT_STREQ(text, "Mon, Thu");
  EXPECT_FALSE(setRepeatWeekdays(task, 0, 20261214));  // no day ticked
}

TEST(PimTaskDetails, OnlyTheDueWeekdayIsStillEveryWeek) {
  PString rule;
  ASSERT_TRUE(weekdaysRuleText(1u << weekdayOf(20261214), 20261214, rule));
  EXPECT_EQ(rule, "FREQ=WEEKLY");  // stored as plain weekly
  ASSERT_TRUE(weekdaysRuleText(1u << weekdayOf(20261214), 0, rule));
  EXPECT_EQ(repeatChoiceOf(rule, 20261214), RepeatChoice::Weekly);
  EXPECT_EQ(repeatWeekdays(rule, 20261214), 0u);
  EXPECT_FALSE(repeatRuleText(RepeatChoice::Weekdays, rule));
}

TEST(PimTaskDetails, EventsRepeatOnChosenDaysToo) {
  Item event;
  event.roles = kRoleEvent;
  event.startDate = 20261214;
  ASSERT_TRUE(setEventRepeatWeekdays(event, (1u << 0) | (1u << 3)));  // Mon, Thu
  EXPECT_EQ(eventRepeat(event), RepeatChoice::Weekdays);
  EXPECT_EQ(event.startDate, 20261214u);  // Monday is ticked: it stays
  EXPECT_FALSE(setEventRepeat(event, RepeatChoice::Weekdays));
}

// Should-fix 2: a start on an unticked day moves to the first ticked day after it.
TEST(PimTaskDetails, EventStartMovesToAChosenDay) {
  Item event;
  event.roles = kRoleEvent;
  event.startDate = 20261214;  // Monday
  event.endDate = 20261215;    // two days
  ASSERT_TRUE(setEventRepeatWeekdays(event, (1u << 1) | (1u << 4)));  // Tue, Fri
  EXPECT_EQ(event.startDate, 20261215u);
  EXPECT_EQ(occurrenceEnd(event, 0), 20261216u);  // keeps its length
  EXPECT_EQ(repeatWeekdays(event.repeatRule, event.startDate), (1u << 1) | (1u << 4));
  // A task's due date moves the same way.
  Item task;
  task.roles = kRoleTask;
  task.dueDate = 20261214;
  ASSERT_TRUE(setRepeatWeekdays(task, 1u << 6, 20261214));  // Sunday
  EXPECT_EQ(*task.dueDate, 20261220u);
}

// Blocking 1: moving a series on chosen days moves the days with it.
TEST(PimTaskDetails, MovingASeriesOnChosenDaysRotatesThem) {
  Item event;
  event.roles = kRoleEvent;
  event.startDate = 20261214;  // Monday
  ASSERT_TRUE(setEventRepeatWeekdays(event, (1u << 0) | (1u << 3)));  // Mon, Thu
  event.excludedDates.push_back(20261217);
  moveSeries(event, seriesShift(event, 20261214, 20261216));  // to Wednesday: +2
  EXPECT_EQ(event.startDate, 20261216u);
  EXPECT_EQ(repeatWeekdays(event.repeatRule, event.startDate), (1u << 2) | (1u << 5));  // Wed, Sat
  EXPECT_EQ(event.excludedDates[0], 20261219u);
  // Backwards across the week's end: Wed, Sat -3 = Sun, Wed.
  moveSeries(event, seriesShift(event, 20261216, 20261213));
  EXPECT_EQ(repeatWeekdays(event.repeatRule, event.startDate), (1u << 6) | (1u << 2));
  EXPECT_EQ(rotateWeekdays(1u << 6, 1), 1u);   // Sunday + 1 = Monday
  EXPECT_EQ(rotateWeekdays(1u, -8), 1u << 6);  // Monday - 8 = Sunday
}
