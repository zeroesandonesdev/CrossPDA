#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <random>
#include <regex>
#include <set>
#include <vector>

#include "PimIds.h"

namespace {

class SeededRandom final : public pim::RandomSource {
 public:
  explicit SeededRandom(uint64_t seed) : engine(seed) {}
  void fill(uint8_t* buf, size_t len) override {
    for (size_t i = 0; i < len; ++i) buf[i] = static_cast<uint8_t>(engine());
  }

 private:
  std::mt19937_64 engine;
};

// Plays back fixed bytes, then repeats the last one.
class ScriptedRandom final : public pim::RandomSource {
 public:
  explicit ScriptedRandom(std::vector<uint8_t> bytes) : bytes(std::move(bytes)) {}
  void fill(uint8_t* buf, size_t len) override {
    for (size_t i = 0; i < len; ++i) buf[i] = pos < bytes.size() ? bytes[pos++] : bytes.back();
  }

 private:
  std::vector<uint8_t> bytes;
  size_t pos = 0;
};

class ManualClock final : public pim::WallClock {
 public:
  int64_t nowMs() override { return now; }
  int64_t now = 0;
};

constexpr int64_t kNoon = 1798804800000;  // 2027-01-01 12:00 UTC

}  // namespace

TEST(Ids, RecordIdTextMatchesFormat) {
  SeededRandom random(1);
  const std::regex format("^[0-9a-f]{32}$");
  for (int i = 0; i < 100; ++i) {
    const pim::RecordIdText text = pim::toHex(pim::newRecordId(random));
    EXPECT_TRUE(std::regex_match(text.data(), format)) << text.data();
  }
}

TEST(Ids, HexRoundTripsAndRejectsBadText) {
  SeededRandom random(2);
  const pim::RecordId id = pim::newRecordId(random);
  pim::RecordId back{};
  ASSERT_TRUE(pim::parseHex(pim::toHex(id).data(), back));
  EXPECT_EQ(back, id);

  pim::RecordId untouched{};
  untouched[0] = 0x5A;
  const pim::RecordId before = untouched;
  EXPECT_FALSE(pim::parseHex("0123456789ABCDEF0123456789abcdef", untouched));   // upper case
  EXPECT_FALSE(pim::parseHex("0123456789abcdef0123456789abcde", untouched));    // 31 characters
  EXPECT_FALSE(pim::parseHex("0123456789abcdef0123456789abcdef0", untouched));  // 33 characters
  EXPECT_FALSE(pim::parseHex("0123456789abcdef0123456789abcdeg", untouched));
  EXPECT_FALSE(pim::parseHex(nullptr, untouched));
  EXPECT_EQ(untouched, before);
}

TEST(Ids, TenThousandIdsAreAllDifferent) {
  SeededRandom random(3);
  std::set<pim::RecordId> seen;
  for (int i = 0; i < 10000; ++i) EXPECT_TRUE(seen.insert(pim::newRecordId(random)).second);
}

// All zeros means "none" in the format, so a zero draw is replaced.
TEST(Ids, NeverAllZeros) {
  std::vector<uint8_t> bytes(16, 0);
  bytes.push_back(0x42);
  ScriptedRandom random(bytes);
  const pim::RecordId id = pim::newRecordId(random);
  EXPECT_NE(id, pim::RecordId{});

  ScriptedRandom copyRandom(std::vector<uint8_t>{0, 0, 0, 0, 0, 0, 0, 0, 7});
  EXPECT_NE(pim::newCopyId(copyRandom), 0u);
}

TEST(VersionClock, UsesMillisecondsInTheHighBits) {
  ManualClock clock;
  clock.now = kNoon;
  pim::VersionClock versions(clock);
  const uint64_t v = versions.next();
  EXPECT_EQ(v >> 16, static_cast<uint64_t>(kNoon));
  EXPECT_EQ(v & 0xFFFF, 0u);
}

TEST(VersionClock, IncreasesWithinTheSameMillisecond) {
  ManualClock clock;
  clock.now = kNoon;
  pim::VersionClock versions(clock);
  const uint64_t a = versions.next();
  const uint64_t b = versions.next();
  EXPECT_EQ(b, a + 1);
}

// Spec pim-store, scenario "Clock set back".
TEST(VersionClock, IncreasesWhenTheClockIsSetBack) {
  ManualClock clock;
  clock.now = kNoon;
  pim::VersionClock versions(clock);
  const uint64_t atNoon = versions.next();
  clock.now = kNoon - 3600 * 1000;  // 11:00
  const uint64_t atEleven = versions.next();
  EXPECT_GT(atEleven, atNoon);
  clock.now = kNoon + 1;
  EXPECT_GT(versions.next(), atEleven);
}

TEST(VersionClock, KeepsCountingWhileTheTimeIsUnknown) {
  ManualClock clock;
  pim::VersionClock versions(clock);
  const uint64_t a = versions.next();
  const uint64_t b = versions.next();
  EXPECT_GT(b, a);
  clock.now = kNoon;
  EXPECT_GT(versions.next(), b);
}

// Design D7: the last version is recovered from the log at open.
TEST(VersionClock, StartsAboveObservedVersions) {
  ManualClock clock;
  clock.now = kNoon;
  pim::VersionClock versions(clock);
  const uint64_t fromLog = (static_cast<uint64_t>(kNoon) + 5000) << 16 | 3;
  versions.observe(fromLog);
  versions.observe(1);  // lower ones don't lower the floor
  EXPECT_GT(versions.next(), fromLog);
}

// A corrupt version at the top of the range must not make the counter wrap.
TEST(VersionClock, IgnoresVersionsAtTheTopOfTheRange) {
  ManualClock clock;
  clock.now = kNoon;
  pim::VersionClock versions(clock);
  const uint64_t before = versions.next();
  versions.observe(UINT64_MAX);
  EXPECT_GT(versions.next(), before);
  EXPECT_LT(versions.last(), uint64_t{1} << 63);
}

TEST(VersionClock, FullCounterMovesTimeOnByOneMillisecond) {
  ManualClock clock;
  clock.now = kNoon;
  pim::VersionClock versions(clock);
  versions.observe(static_cast<uint64_t>(kNoon) << 16 | 0xFFFF);
  const uint64_t v = versions.next();
  EXPECT_EQ(v >> 16, static_cast<uint64_t>(kNoon) + 1);
  EXPECT_EQ(v & 0xFFFF, 0u);
}
