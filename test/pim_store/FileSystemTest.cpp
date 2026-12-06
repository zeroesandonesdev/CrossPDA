#include <gtest/gtest.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "MemoryFileSystem.h"

namespace {

constexpr const char* kDir = "/CrossPDA";
constexpr const char* kLog = "/CrossPDA/records-1.log";

struct CollectSink final : pim::ReadSink {
  std::vector<uint8_t> data;
  size_t chunks = 0;
  size_t stopAfterChunks = SIZE_MAX;
  bool onData(const uint8_t* bytes, size_t len) override {
    data.insert(data.end(), bytes, bytes + len);
    return ++chunks < stopAfterChunks;
  }
};

std::vector<uint8_t> bytesOf(const std::string& s) { return {s.begin(), s.end()}; }

bool appendText(MemoryFileSystem& fs, const char* path, const std::string& s) {
  return fs.append(path, reinterpret_cast<const uint8_t*>(s.data()), s.size());
}

class FileSystemTest : public ::testing::Test {
 protected:
  void SetUp() override { ASSERT_TRUE(fs.makeDirs(kDir)); }
  MemoryFileSystem fs;
  uint8_t buf[4] = {};
};

}  // namespace

TEST_F(FileSystemTest, AppendCreatesAndGrowsFile) {
  EXPECT_FALSE(fs.exists(kLog));
  ASSERT_TRUE(appendText(fs, kLog, "abc"));
  ASSERT_TRUE(appendText(fs, kLog, "defg"));
  uint64_t size = 0;
  ASSERT_TRUE(fs.fileSize(kLog, size));
  EXPECT_EQ(size, 7u);
  EXPECT_EQ(fs.contents(kLog), bytesOf("abcdefg"));
}

TEST_F(FileSystemTest, AppendFailsWithoutParentDirectory) {
  EXPECT_FALSE(appendText(fs, "/Missing/records-1.log", "x"));
}

TEST_F(FileSystemTest, ReadRangeStreamsInChunksFromOffset) {
  ASSERT_TRUE(appendText(fs, kLog, "0123456789"));
  CollectSink sink;
  ASSERT_TRUE(fs.readRange(kLog, 2, 6, buf, sizeof(buf), sink));
  EXPECT_EQ(sink.data, bytesOf("234567"));
  EXPECT_EQ(sink.chunks, 2u);  // 4 + 2 bytes with a 4-byte buffer
}

TEST_F(FileSystemTest, ReadRangeStopsAtEndOfFile) {
  ASSERT_TRUE(appendText(fs, kLog, "0123456789"));
  CollectSink sink;
  ASSERT_TRUE(fs.readRange(kLog, 7, UINT64_MAX, buf, sizeof(buf), sink));
  EXPECT_EQ(sink.data, bytesOf("789"));
}

TEST_F(FileSystemTest, ReadRangeAtEndReadsNothing) {
  ASSERT_TRUE(appendText(fs, kLog, "abc"));
  CollectSink sink;
  EXPECT_TRUE(fs.readRange(kLog, 3, 10, buf, sizeof(buf), sink));
  EXPECT_TRUE(sink.data.empty());
}

TEST_F(FileSystemTest, ReadRangePastEndOrMissingFileFails) {
  ASSERT_TRUE(appendText(fs, kLog, "abc"));
  CollectSink sink;
  EXPECT_FALSE(fs.readRange(kLog, 4, 1, buf, sizeof(buf), sink));
  EXPECT_FALSE(fs.readRange("/CrossPDA/none.log", 0, 1, buf, sizeof(buf), sink));
}

TEST_F(FileSystemTest, SinkCanStopReading) {
  ASSERT_TRUE(appendText(fs, kLog, "0123456789"));
  CollectSink sink;
  sink.stopAfterChunks = 1;
  EXPECT_TRUE(fs.readRange(kLog, 0, UINT64_MAX, buf, sizeof(buf), sink));
  EXPECT_EQ(sink.data, bytesOf("0123"));
}

TEST_F(FileSystemTest, TruncateShrinksButNeverGrows) {
  ASSERT_TRUE(appendText(fs, kLog, "abcdef"));
  EXPECT_FALSE(fs.truncate(kLog, 7));
  ASSERT_TRUE(fs.truncate(kLog, 4));
  EXPECT_EQ(fs.contents(kLog), bytesOf("abcd"));
  ASSERT_TRUE(fs.truncate(kLog, 0));
  EXPECT_TRUE(fs.contents(kLog).empty());
  EXPECT_FALSE(fs.truncate("/CrossPDA/none.log", 0));
}

TEST_F(FileSystemTest, MakeDirsAcceptsExistingDirectoryButNotFile) {
  EXPECT_TRUE(fs.makeDirs(kDir));
  EXPECT_TRUE(fs.makeDirs("/CrossPDA/backups/old"));
  EXPECT_TRUE(fs.exists("/CrossPDA/backups"));
  ASSERT_TRUE(appendText(fs, kLog, "x"));
  EXPECT_FALSE(fs.makeDirs(kLog));
}

TEST_F(FileSystemTest, RemoveDeletesFile) {
  ASSERT_TRUE(appendText(fs, kLog, "abc"));
  EXPECT_TRUE(fs.remove(kLog));
  EXPECT_FALSE(fs.exists(kLog));
  EXPECT_FALSE(fs.remove(kLog));
  EXPECT_THROW(fs.contents(kLog), std::out_of_range);
}

// The power-loss model: cut at every byte of an append and check that exactly
// that prefix reached the card, the append reported failure, and nothing works
// until power returns.
TEST_F(FileSystemTest, TornWriteKeepsOnlyThePrefixAtEveryByte) {
  const std::string first = "committed|";
  const std::string second = "0123456789";
  for (size_t cut = 0; cut < second.size(); ++cut) {
    MemoryFileSystem card;
    ASSERT_TRUE(card.makeDirs(kDir));
    ASSERT_TRUE(appendText(card, kLog, first));
    card.cutPowerAfter(cut);
    EXPECT_FALSE(appendText(card, kLog, second)) << "cut " << cut;
    EXPECT_TRUE(card.powerIsOff());
    EXPECT_FALSE(appendText(card, kLog, "more"));
    uint64_t size = 0;
    EXPECT_FALSE(card.fileSize(kLog, size));

    card.restorePower();
    EXPECT_EQ(card.contents(kLog), bytesOf(first + second.substr(0, cut))) << "cut " << cut;
  }
}

TEST_F(FileSystemTest, CutCountsBytesAcrossAppends) {
  fs.cutPowerAfter(5);
  EXPECT_TRUE(appendText(fs, kLog, "abc"));  // 3 of 5
  EXPECT_FALSE(appendText(fs, kLog, "defg"));
  fs.restorePower();
  EXPECT_EQ(fs.contents(kLog), bytesOf("abcde"));
}

TEST_F(FileSystemTest, AppendThatExactlyReachesTheCutSucceeds) {
  fs.cutPowerAfter(3);
  EXPECT_TRUE(appendText(fs, kLog, "abc"));
  EXPECT_FALSE(fs.powerIsOff());
  EXPECT_FALSE(appendText(fs, kLog, "d"));
  fs.restorePower();
  EXPECT_EQ(fs.contents(kLog), bytesOf("abc"));
}

// A failed write with the power still on (card full, write error) leaves a
// prefix in the file; truncating back to the old size makes the next append
// land directly after the last good data.
TEST_F(FileSystemTest, FailedAppendWithPowerOnCanBeRolledBack) {
  ASSERT_TRUE(appendText(fs, kLog, "good|"));
  uint64_t goodSize = 0;
  ASSERT_TRUE(fs.fileSize(kLog, goodSize));

  fs.failNextAppendAfter(3);
  EXPECT_FALSE(appendText(fs, kLog, "torn"));
  EXPECT_FALSE(fs.powerIsOff());
  EXPECT_EQ(fs.contents(kLog), bytesOf("good|tor"));

  ASSERT_TRUE(fs.truncate(kLog, goodSize));
  ASSERT_TRUE(appendText(fs, kLog, "next"));
  EXPECT_EQ(fs.contents(kLog), bytesOf("good|next"));
}
