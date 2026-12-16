#include <PimReadingLog.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "../pim_store/MemoryFileSystem.h"

using namespace pim;
using namespace pim::ui;

namespace {

constexpr int64_t kMinute = 60LL * 1000;
constexpr int64_t kDay = 24 * 60 * kMinute;
constexpr int64_t kNow = 1797152400000LL;  // 2026-12-13 09:00 UTC

std::string logText(MemoryFileSystem& fs) {
  if (!fs.exists(kReadingLogPath)) return "";
  const std::vector<uint8_t>& bytes = fs.contents(kReadingLogPath);
  return std::string(bytes.begin(), bytes.end());
}

size_t lineCount(MemoryFileSystem& fs) {
  const std::string text = logText(fs);
  size_t n = 0;
  for (char c : text) n += c == '\n' ? 1 : 0;
  return n;
}

std::vector<ReadingOpen> loaded(MemoryFileSystem& fs, int64_t from = 0, int64_t to = INT64_MAX) {
  PVector<ReadingOpen> out;
  EXPECT_TRUE(loadReading(fs, from, to, out));
  return {out.begin(), out.end()};
}

}  // namespace

TEST(PimReadingLog, LineFormatAndParse) {
  char line[kReadingLineMax + 1];
  const size_t length = formatReadingLine(kNow, "/Books/Persuasion.epub", "Persuasion\tA\nnovel", line, sizeof(line));
  EXPECT_EQ(std::string(line, length), "1797152400000\t/Books/Persuasion.epub\tPersuasion A novel\n");
  ReadingOpen open;
  ASSERT_TRUE(parseReadingLine(line, length - 1, open));
  EXPECT_EQ(open.time, kNow);
  EXPECT_EQ(std::string(open.path.c_str()), "/Books/Persuasion.epub");
  EXPECT_EQ(std::string(open.title.c_str()), "Persuasion A novel");
  // An empty title is kept as empty.
  ASSERT_TRUE(parseReadingLine("5\t/a.epub\t", 10, open));
  EXPECT_EQ(std::string(open.title.c_str()), "");
  // Not reading lines.
  for (const char* bad : {"", "x\t/a\tT", "5\t\tT", "5\t/a", "0\t/a\tT", "5 /a\tT"}) {
    EXPECT_FALSE(parseReadingLine(bad, std::strlen(bad), open)) << bad;
  }
  // Paths with tabs or line breaks, an empty path and no clock are refused.
  EXPECT_EQ(formatReadingLine(kNow, "/a\tb.epub", "T", line, sizeof(line)), 0u);
  EXPECT_EQ(formatReadingLine(kNow, "", "T", line, sizeof(line)), 0u);
  EXPECT_EQ(formatReadingLine(0, "/a.epub", "T", line, sizeof(line)), 0u);
}

TEST(PimReadingLog, LongTitleIsCutAtACharacter) {
  std::string title(kReadingTitleMax - 1, 'a');
  title += "\xC3\xA9tude";  // the é straddles the limit
  char line[kReadingLineMax + 1];
  const size_t length = formatReadingLine(kNow, "/b.epub", title.c_str(), line, sizeof(line));
  ReadingOpen open;
  ASSERT_TRUE(parseReadingLine(line, length - 1, open));
  EXPECT_EQ(std::string(open.title.c_str()), std::string(kReadingTitleMax - 1, 'a'));
}

// Spec "Read in the morning": an opening is recorded with its time and title.
TEST(PimReadingLog, RecordsOpenings) {
  MemoryFileSystem fs;
  ASSERT_TRUE(recordReading(fs, kNow, "/Books/Persuasion.epub", "Persuasion"));
  ASSERT_TRUE(recordReading(fs, kNow + 5 * kMinute, "/Books/Emma.epub", "Emma"));
  const std::vector<ReadingOpen> opens = loaded(fs);
  ASSERT_EQ(opens.size(), 2u);
  EXPECT_EQ(std::string(opens[0].title.c_str()), "Persuasion");
  EXPECT_EQ(opens[0].time, kNow);
  EXPECT_EQ(std::string(opens[1].path.c_str()), "/Books/Emma.epub");
  // The range is [from, to).
  EXPECT_EQ(loaded(fs, kNow + 1, kNow + 5 * kMinute).size(), 0u);
  EXPECT_EQ(loaded(fs, kNow, kNow + 1).size(), 1u);
  EXPECT_FALSE(recordReading(fs, 0, "/Books/Emma.epub", "Emma"));  // no clock
}

// Reopening the same book within 30 minutes of its last line adds nothing;
// another book in between, or a longer gap, starts a new line.
TEST(PimReadingLog, ReopeningWithinHalfAnHourMerges) {
  MemoryFileSystem fs;
  ASSERT_TRUE(recordReading(fs, kNow, "/p.epub", "Persuasion"));
  ASSERT_TRUE(recordReading(fs, kNow + 29 * kMinute, "/p.epub", "Persuasion"));
  EXPECT_EQ(lineCount(fs), 1u);
  ASSERT_TRUE(recordReading(fs, kNow + 30 * kMinute, "/p.epub", "Persuasion"));
  EXPECT_EQ(lineCount(fs), 2u);
  ASSERT_TRUE(recordReading(fs, kNow + 31 * kMinute, "/e.epub", "Emma"));
  ASSERT_TRUE(recordReading(fs, kNow + 32 * kMinute, "/p.epub", "Persuasion"));
  EXPECT_EQ(lineCount(fs), 4u);
  // A clock moved back is not a reopening.
  ASSERT_TRUE(recordReading(fs, kNow, "/p.epub", "Persuasion"));
  EXPECT_EQ(lineCount(fs), 5u);
}

// A line cut by a power failure doesn't swallow the next one, and is not
// read as an opening.
TEST(PimReadingLog, CutLastLineIsEnded) {
  MemoryFileSystem fs;
  ASSERT_TRUE(recordReading(fs, kNow, "/p.epub", "Persuasion"));
  std::vector<uint8_t>& bytes = fs.mutableContents(kReadingLogPath);
  const std::string cut = "1797152500000\t/e.ep";
  bytes.insert(bytes.end(), cut.begin(), cut.end());
  ASSERT_TRUE(recordReading(fs, kNow + kMinute, "/p.epub", "Persuasion"));  // not merged: a cut line follows
  const std::vector<ReadingOpen> opens = loaded(fs);
  ASSERT_EQ(opens.size(), 2u);
  EXPECT_EQ(opens[1].time, kNow + kMinute);
}

// A failed append leaves no half line.
TEST(PimReadingLog, FailedAppendLeavesTheLogWhole) {
  MemoryFileSystem fs;
  ASSERT_TRUE(recordReading(fs, kNow, "/p.epub", "Persuasion"));
  const std::string before = logText(fs);
  fs.failNextAppendAfter(5);
  EXPECT_FALSE(recordReading(fs, kNow + kDay, "/p.epub", "Persuasion"));
  EXPECT_EQ(logText(fs), before);
}

// Passing the size limit drops lines older than the longest reach, then the
// oldest until the file is half the limit at most.
TEST(PimReadingLog, TrimsToTheReach) {
  MemoryFileSystem fs;
  // Twenty days, one opening an hour apart in alternating books.
  const int64_t start = kNow - 20 * kDay;
  int64_t at = start;
  for (int i = 0; i < 400; ++i) {
    char path[32];
    std::snprintf(path, sizeof(path), "/Books/book-%d.epub", i % 2);
    ASSERT_TRUE(recordReading(fs, at, path, "A book with a long enough title"));
    at += 4 * 60 * kMinute;
    if (logText(fs).size() + 80 > kReadingLogTrimBytes) break;
  }
  const size_t before = logText(fs).size();
  ASSERT_GT(before + 80, kReadingLogTrimBytes);
  const int64_t now = at;
  // Over the limit: the next opening trims first.
  for (int i = 0; i < 3 && logText(fs).size() >= before; ++i) {
    ASSERT_TRUE(recordReading(fs, now + i * 60 * kMinute, "/Books/new.epub", "New"));
  }
  const std::string text = logText(fs);
  EXPECT_LE(text.size(), kReadingLogTrimBytes / 2 + kReadingLineMax);
  const std::vector<ReadingOpen> opens = loaded(fs);
  ASSERT_FALSE(opens.empty());
  for (const ReadingOpen& open : opens) EXPECT_GE(open.time, now - kReadingKeepMs);
  EXPECT_EQ(std::string(opens.back().path.c_str()), "/Books/new.epub");
  // Every line survived whole.
  EXPECT_EQ(lineCount(fs), opens.size());
}

TEST(PimReadingLog, MissingLogIsEmpty) {
  MemoryFileSystem fs;
  EXPECT_TRUE(loaded(fs).empty());
}
