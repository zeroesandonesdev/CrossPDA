#include <gtest/gtest.h>

#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "MemoryFileSystem.h"
#include "PimLog.h"

using pim::Entry;
using pim::Field;
using pim::Log;

namespace {

constexpr const char* kDir = "/CrossPDA";
constexpr const char* kGen1 = "/CrossPDA/records-1.log";
constexpr uint8_t kItem = 0x10;

class SeededRandom final : public pim::RandomSource {
 public:
  explicit SeededRandom(uint64_t seed) : engine(seed) {}
  void fill(uint8_t* buf, size_t len) override {
    for (size_t i = 0; i < len; ++i) buf[i] = static_cast<uint8_t>(engine());
  }

 private:
  std::mt19937_64 engine;
};

class StepClock final : public pim::WallClock {
 public:
  int64_t nowMs() override { return now += 1000; }
  int64_t now = 1798804800000;  // 2027-01-01
};

Field text(uint16_t tag, const std::string& s) { return Field{tag, {s.begin(), s.end()}}; }

std::string textOf(const Entry& e, uint16_t tag) {
  for (const Field& f : e.fields) {
    if (f.tag == tag) return std::string(f.value.begin(), f.value.end());
  }
  return "";
}

pim::RecordId idFor(int n) {
  pim::RecordId id{};
  id[0] = 0x11;
  id[14] = static_cast<uint8_t>(n >> 8);
  id[15] = static_cast<uint8_t>(n);
  return id;
}

Entry item(int n, const std::string& title) {
  Entry e;
  e.type = kItem;
  e.id = idFor(n);
  e.fields.push_back(text(1, title));
  return e;
}

// One device: a card, a clock and a random source that outlive each Log.
struct Device {
  MemoryFileSystem card;
  StepClock wall;
  SeededRandom random{42};

  // A fresh Log as after a restart; the version clock restarts too.
  struct Session {
    pim::VersionClock versions;
    Log log;
    Log::OpenReport report;
    Session(Device& d) : versions(d.wall), log(d.card, versions, d.random) { report = log.open(); }
  };
};

std::string titleOf(Log& log, int n) {
  const pim::LogSlot* slot = log.find(idFor(n));
  if (slot == nullptr) return "<missing>";
  Entry e;
  if (!log.readEntry(*slot, e)) return "<unreadable>";
  return textOf(e, 1);
}

// Entry bytes as a file would hold them, for planting hand-made logs.
std::vector<uint8_t> encoded(const Entry& e) {
  std::vector<uint8_t> out;
  EXPECT_TRUE(pim::encodeEntry(e, out));
  return out;
}

Entry logHeader(uint16_t format, uint32_t generation, pim::CopyId origin, uint64_t version) {
  Entry h;
  h.type = pim::kTypeLogHeader;
  h.origin = origin;
  h.version = version;
  h.fields.push_back(Field{1, {static_cast<uint8_t>(format), static_cast<uint8_t>(format >> 8)}});
  h.fields.push_back(Field{2,
                           {static_cast<uint8_t>(generation), static_cast<uint8_t>(generation >> 8),
                            static_cast<uint8_t>(generation >> 16), static_cast<uint8_t>(generation >> 24)}});
  return h;
}

Entry stamped(Entry e, pim::CopyId origin, uint64_t version) {
  e.origin = origin;
  e.version = version;
  return e;
}

void appendBytes(std::vector<uint8_t>& file, const std::vector<uint8_t>& bytes) {
  file.insert(file.end(), bytes.begin(), bytes.end());
}

void appendMarker(std::vector<uint8_t>& file, uint32_t count, uint64_t version) {
  const uint32_t crc = pim::crc32(file.data(), file.size());
  Entry m;
  m.type = pim::kTypeCompactionComplete;
  m.version = version;
  m.fields.push_back(Field{1, {static_cast<uint8_t>(count), 0, 0, 0}});
  m.fields.push_back(Field{2,
                           {static_cast<uint8_t>(crc), static_cast<uint8_t>(crc >> 8), static_cast<uint8_t>(crc >> 16),
                            static_cast<uint8_t>(crc >> 24)}});
  appendBytes(file, encoded(m));
}

}  // namespace

TEST(Log, NewStoreIsCreatedWithAHeader) {
  Device d;
  Device::Session s(d);
  EXPECT_EQ(s.report.status, Log::OpenStatus::Created);
  EXPECT_TRUE(s.log.writable());
  EXPECT_EQ(s.log.generation(), 1u);
  EXPECT_NE(s.log.copyId(), 0u);
  EXPECT_TRUE(d.card.exists(kGen1));
  EXPECT_TRUE(s.log.slots().empty());

  Device::Session again(d);
  EXPECT_EQ(again.report.status, Log::OpenStatus::Ok);
  EXPECT_EQ(again.log.copyId(), s.log.copyId());  // copy ID kept in the header
}

TEST(Log, AppendedRecordsSurviveReopen) {
  Device d;
  {
    Device::Session s(d);
    for (int n = 0; n < 5; ++n) {
      Entry e = item(n, "Item " + std::to_string(n));
      ASSERT_TRUE(s.log.append(e));
      EXPECT_EQ(e.origin, s.log.copyId());
    }
  }
  Device::Session s(d);
  EXPECT_EQ(s.report.status, Log::OpenStatus::Ok);
  EXPECT_EQ(s.report.damagedRegions, 0u);
  EXPECT_EQ(s.log.slots().size(), 5u);
  EXPECT_EQ(titleOf(s.log, 3), "Item 3");
}

TEST(Log, LatestVersionWinsAndDeletionMarkersCount) {
  Device d;
  {
    Device::Session s(d);
    Entry a = item(1, "First");
    Entry b = item(1, "Second");
    Entry gone = item(2, "Gone");
    ASSERT_TRUE(s.log.append(a));
    ASSERT_TRUE(s.log.append(b));
    ASSERT_TRUE(s.log.append(gone));
    Entry marker;
    marker.type = kItem;
    marker.flags = pim::kFlagDeleted;
    marker.id = idFor(2);
    ASSERT_TRUE(s.log.append(marker));
    EXPECT_EQ(titleOf(s.log, 1), "Second");
  }
  Device::Session s(d);
  EXPECT_EQ(titleOf(s.log, 1), "Second");
  const pim::LogSlot* slot = s.log.find(idFor(2));
  ASSERT_NE(slot, nullptr);
  EXPECT_EQ(slot->flags & pim::kFlagDeleted, pim::kFlagDeleted);
}

// Design D7: after a restart, new versions still sort after the log's.
TEST(Log, NewVersionsFollowTheLogAfterRestartEvenIfTheClockWentBack) {
  Device d;
  uint64_t before = 0;
  {
    Device::Session s(d);
    Entry e = item(1, "Before");
    ASSERT_TRUE(s.log.append(e));
    before = e.version;
  }
  d.wall.now -= 3600 * 1000;
  Device::Session s(d);
  Entry e = item(1, "After");
  ASSERT_TRUE(s.log.append(e));
  EXPECT_GT(e.version, before);
  EXPECT_EQ(titleOf(s.log, 1), "After");
}

// Spec pim-store, "Power cut mid-save", at every byte of the 101st save.
TEST(Log, PowerCutAtAnyByteKeepsEarlierSavesAndTheNextSaveWorks) {
  Device base;
  {
    Device::Session s(base);
    for (int n = 0; n < 100; ++n) {
      Entry e = item(n, "Saved " + std::to_string(n));
      ASSERT_TRUE(s.log.append(e));
    }
  }
  const std::vector<uint8_t> savedFile = base.card.contents(kGen1);
  const size_t entrySize = encoded(stamped(item(100, "Number 101"), 1, 1)).size();

  for (size_t cut = 0; cut <= entrySize; ++cut) {
    Device d;
    ASSERT_TRUE(d.card.makeDirs(kDir));
    d.card.putFile(kGen1, savedFile);
    {
      Device::Session s(d);
      Entry e = item(100, "Number 101");
      d.card.cutPowerAfter(cut);
      const bool saved = s.log.append(e);
      EXPECT_EQ(saved, cut == entrySize) << "cut " << cut;
    }
    d.card.restorePower();

    Device::Session s(d);
    ASSERT_EQ(s.report.status, Log::OpenStatus::Ok) << "cut " << cut;
    EXPECT_EQ(s.report.damagedRegions, 0u) << "cut " << cut;
    EXPECT_TRUE(s.report.damagedCopies.empty());
    EXPECT_EQ(s.report.tornTail, cut > 0 && cut < entrySize) << "cut " << cut;
    for (int n = 0; n < 100; n += 33) EXPECT_EQ(titleOf(s.log, n), "Saved " + std::to_string(n));
    const std::string last = titleOf(s.log, 100);
    EXPECT_TRUE(cut == entrySize ? last == "Number 101" : last == "<missing>") << "cut " << cut << ": " << last;

    Entry next = item(101, "After the cut");
    ASSERT_TRUE(s.log.append(next)) << "cut " << cut;
    Device::Session reopened(d);
    EXPECT_EQ(titleOf(reopened.log, 101), "After the cut") << "cut " << cut;
    EXPECT_EQ(reopened.report.damagedRegions, 0u) << "cut " << cut;
  }
}

// A failed write with the power on is rolled back at once, so the next save
// follows the last good one without a reopen.
TEST(Log, FailedSaveWithPowerOnIsRolledBack) {
  Device d;
  Device::Session s(d);
  Entry a = item(1, "Kept");
  ASSERT_TRUE(s.log.append(a));
  d.card.failNextAppendAfter(10);
  Entry b = item(2, "Card full");
  EXPECT_FALSE(s.log.append(b));
  EXPECT_EQ(s.log.find(idFor(2)), nullptr);
  Entry c = item(3, "Next");
  ASSERT_TRUE(s.log.append(c));

  Device::Session reopened(d);
  EXPECT_EQ(reopened.report.damagedRegions, 0u);
  EXPECT_FALSE(reopened.report.tornTail);
  EXPECT_EQ(titleOf(reopened.log, 1), "Kept");
  EXPECT_EQ(titleOf(reopened.log, 3), "Next");
}

// Spec pim-store, "Corrupted record".
TEST(Log, DamagedRecordIsSkippedReportedAndTheFileCopied) {
  Device d;
  {
    Device::Session s(d);
    for (int n = 0; n < 100; ++n) {
      Entry e = item(n, "Item " + std::to_string(n));
      ASSERT_TRUE(s.log.append(e));
    }
  }
  const pim::LogSlot slot = *Device::Session(d).log.find(idFor(50));
  std::vector<uint8_t>& file = d.card.mutableContents(kGen1);
  file[slot.offset + 45] ^= 0xFF;
  const std::vector<uint8_t> damagedBytes = file;

  Device::Session s(d);
  EXPECT_EQ(s.report.status, Log::OpenStatus::Ok);
  EXPECT_EQ(s.report.damagedRegions, 1u);
  EXPECT_EQ(s.log.slots().size(), 99u);
  EXPECT_EQ(titleOf(s.log, 50), "<missing>");
  EXPECT_EQ(titleOf(s.log, 49), "Item 49");
  EXPECT_EQ(titleOf(s.log, 51), "Item 51");
  ASSERT_EQ(s.report.damagedCopies, "/CrossPDA/damaged-1-1.log");
  EXPECT_EQ(d.card.contents("/CrossPDA/damaged-1-1.log"), damagedBytes);
  EXPECT_TRUE(s.log.writable());

  Entry more = item(200, "Still saving");
  ASSERT_TRUE(s.log.append(more));
  Device::Session again(d);
  EXPECT_EQ(titleOf(again.log, 200), "Still saving");
  EXPECT_EQ(again.report.damagedRegions, 1u);       // still there until compaction
  EXPECT_TRUE(again.report.damagedCopies.empty());  // but copied only once
  EXPECT_FALSE(d.card.exists("/CrossPDA/damaged-1-2.log"));
}

// Junk at the end that is not a cut-off save counts as damage.
TEST(Log, JunkAtTheEndIsDamageNotATornSave) {
  Device d;
  {
    Device::Session s(d);
    Entry e = item(1, "Good");
    ASSERT_TRUE(s.log.append(e));
  }
  std::vector<uint8_t>& file = d.card.mutableContents(kGen1);
  file.insert(file.end(), {0x00, 0x11, 0x22, 0x33});
  Device::Session s(d);
  EXPECT_EQ(s.report.damagedRegions, 1u);
  EXPECT_FALSE(s.report.tornTail);
  ASSERT_FALSE(s.report.damagedCopies.empty());
  EXPECT_EQ(titleOf(s.log, 1), "Good");
  uint64_t size = 0;
  ASSERT_TRUE(d.card.fileSize(kGen1, size));
  EXPECT_EQ(size, d.card.contents(s.report.damagedCopies).size() - 4);  // junk dropped after the copy
}

// Spec pim-store, "Newer format".
TEST(Log, NewerFormatOpensReadOnly) {
  Device d;
  ASSERT_TRUE(d.card.makeDirs(kDir));
  std::vector<uint8_t> file = encoded(logHeader(2, 1, 0x77, 1000));
  appendBytes(file, encoded(stamped(item(1, "From the future"), 0x77, 2000)));
  d.card.putFile(kGen1, file);

  Device::Session s(d);
  EXPECT_EQ(s.report.status, Log::OpenStatus::ReadOnlyNewer);
  EXPECT_FALSE(s.log.writable());
  EXPECT_EQ(titleOf(s.log, 1), "From the future");
  Entry e = item(2, "Refused");
  EXPECT_FALSE(s.log.append(e));
  EXPECT_EQ(d.card.contents(kGen1), file);  // nothing written
}

// Design D2: the newest complete generation is used; older ones are ignored.
TEST(Log, OpensTheNewestCompleteGeneration) {
  Device d;
  ASSERT_TRUE(d.card.makeDirs(kDir));
  std::vector<uint8_t> gen1 = encoded(logHeader(1, 1, 0x55, 100));
  appendBytes(gen1, encoded(stamped(item(1, "Old"), 0x55, 200)));
  appendBytes(gen1, encoded(stamped(item(2, "Deleted later"), 0x55, 210)));
  d.card.putFile(kGen1, gen1);

  std::vector<uint8_t> gen2 = encoded(logHeader(1, 2, 0x55, 300));
  appendBytes(gen2, encoded(stamped(item(1, "Compacted"), 0x55, 250)));
  appendMarker(gen2, 1, 310);
  appendBytes(gen2, encoded(stamped(item(3, "After compaction"), 0x55, 400)));
  d.card.putFile("/CrossPDA/records-2.log", gen2);

  Device::Session s(d);
  EXPECT_EQ(s.report.status, Log::OpenStatus::Ok);
  EXPECT_EQ(s.log.generation(), 2u);
  EXPECT_EQ(titleOf(s.log, 1), "Compacted");
  EXPECT_EQ(titleOf(s.log, 2), "<missing>");  // only in the older generation
  EXPECT_EQ(titleOf(s.log, 3), "After compaction");

  Entry e = item(4, "Appended");
  ASSERT_TRUE(s.log.append(e));
  EXPECT_EQ(s.log.find(idFor(4))->generation, 2u);
}

// A compaction cut short, or a newer generation whose marker is damaged, is
// loaded too, so no edit in it is lost; saves still go to the complete one.
TEST(Log, NewerIncompleteGenerationIsLoadedWithTheCompleteOne) {
  Device d;
  ASSERT_TRUE(d.card.makeDirs(kDir));
  std::vector<uint8_t> gen1 = encoded(logHeader(1, 1, 0x55, 100));
  appendBytes(gen1, encoded(stamped(item(1, "Live"), 0x55, 200)));
  d.card.putFile(kGen1, gen1);

  std::vector<uint8_t> gen2 = encoded(logHeader(1, 2, 0x55, 300));
  appendBytes(gen2, encoded(stamped(item(1, "Live"), 0x55, 200)));  // same version, copied
  appendBytes(gen2, encoded(stamped(item(2, "Only here"), 0x55, 350)));
  d.card.putFile("/CrossPDA/records-2.log", gen2);

  Device::Session s(d);
  EXPECT_EQ(s.report.status, Log::OpenStatus::Ok);
  EXPECT_EQ(s.log.generation(), 1u);
  EXPECT_EQ(titleOf(s.log, 1), "Live");
  EXPECT_EQ(titleOf(s.log, 2), "Only here");
}

TEST(Log, IgnoresOtherFilesInTheFolder) {
  Device d;
  ASSERT_TRUE(d.card.makeDirs("/CrossPDA/backups"));
  d.card.putFile("/CrossPDA/records-01.log", {1, 2, 3});
  d.card.putFile("/CrossPDA/records-x.log", {1, 2, 3});
  d.card.putFile("/CrossPDA/notes.txt", {1, 2, 3});
  Device::Session s(d);
  EXPECT_EQ(s.report.status, Log::OpenStatus::Created);
  EXPECT_TRUE(d.card.exists(kGen1));
}

TEST(Log, LargeBodyIsReadBackExactly) {
  Device d;
  Device::Session s(d);
  std::string body;
  for (int i = 0; body.size() < 300 * 1024; ++i) body += "Fence \xC3\xA9 " + std::to_string(i) + "\n";
  Entry e = item(1, "Big");
  e.fields.push_back(text(2, body));
  ASSERT_TRUE(s.log.append(e));
  Device::Session again(d);
  Entry back;
  ASSERT_TRUE(again.log.readEntry(*again.log.find(idFor(1)), back));
  EXPECT_EQ(textOf(back, 2), body);
}

namespace pim {
extern bool hostFailNextTryAlloc;
}

// A complete last entry that was later damaged is a lost record, not a cut-off
// save: it is reported and copied before the end is trimmed.
TEST(Log, DamagedCompleteLastEntryIsCopiedBeforeTrimming) {
  Device d;
  {
    Device::Session s(d);
    Entry a = item(1, "First");
    Entry b = item(2, "Last");
    ASSERT_TRUE(s.log.append(a));
    ASSERT_TRUE(s.log.append(b));
  }
  std::vector<uint8_t>& file = d.card.mutableContents(kGen1);
  file[file.size() - 10] ^= 0x01;
  const std::vector<uint8_t> damaged = file;
  Device::Session s(d);
  EXPECT_EQ(s.report.damagedRegions, 1u);
  EXPECT_FALSE(s.report.tornTail);
  ASSERT_EQ(s.report.damagedCopies, "/CrossPDA/damaged-1-1.log");
  EXPECT_EQ(d.card.contents("/CrossPDA/damaged-1-1.log"), damaged);
  EXPECT_EQ(titleOf(s.log, 1), "First");
  EXPECT_TRUE(s.log.writable());
}

// A read error must never shorten the log: what follows it may be saved data.
TEST(Log, ReadErrorRefusesSavesAndTrimsNothing) {
  Device d;
  {
    Device::Session s(d);
    for (int n = 0; n < 20; ++n) {
      Entry e = item(n, "Item " + std::to_string(n));
      ASSERT_TRUE(s.log.append(e));
    }
  }
  const std::vector<uint8_t> before = d.card.contents(kGen1);
  const pim::LogSlot slot = *Device::Session(d).log.find(idFor(10));
  d.card.failReadsAt(kGen1, slot.offset + 5);

  Device::Session s(d);
  EXPECT_EQ(s.report.status, Log::OpenStatus::Ok);
  EXPECT_TRUE(s.report.savesRefused);
  EXPECT_FALSE(s.log.writable());
  EXPECT_GE(s.report.damagedRegions, 1u);
  EXPECT_EQ(titleOf(s.log, 9), "Item 9");
  EXPECT_EQ(s.log.find(idFor(10)), nullptr);
  Entry e = item(99, "Refused");
  EXPECT_FALSE(s.log.append(e));
  EXPECT_EQ(d.card.contents(kGen1), before);  // not trimmed, not appended to
  ASSERT_FALSE(s.report.damagedCopies.empty());
  EXPECT_EQ(d.card.contents(s.report.damagedCopies).size(), slot.offset + 5);  // what could be read
}

// Spec pim-store, power loss while the store is first created.
TEST(Log, EmptyLogFromACutDuringCreationGetsItsHeaderBack) {
  Device d;
  ASSERT_TRUE(d.card.makeDirs(kDir));
  d.card.putFile(kGen1, {});
  pim::CopyId first = 0;
  {
    Device::Session s(d);
    EXPECT_EQ(s.report.status, Log::OpenStatus::Ok);
    ASSERT_TRUE(s.log.writable());
    first = s.log.copyId();
    EXPECT_NE(first, 0u);
    Entry e = item(1, "First note");
    ASSERT_TRUE(s.log.append(e));
  }
  Device::Session s(d);
  EXPECT_EQ(s.log.copyId(), first);  // the copy ID now stays put
  EXPECT_EQ(titleOf(s.log, 1), "First note");
}

TEST(Log, CutInsideTheHeaderIsRepairedToo) {
  Device d;
  {
    Device::Session s(d);
  }
  std::vector<uint8_t>& file = d.card.mutableContents(kGen1);
  file.resize(20);
  Device::Session s(d);
  EXPECT_TRUE(s.report.tornTail);
  EXPECT_TRUE(s.log.writable());
  Entry e = item(1, "Saved");
  ASSERT_TRUE(s.log.append(e));
  Device::Session again(d);
  EXPECT_EQ(again.report.damagedRegions, 0u);
  EXPECT_EQ(titleOf(again.log, 1), "Saved");
}

TEST(Log, FailedSaveLeavesTheEntryUnstamped) {
  Device d;
  Device::Session s(d);
  Entry e = item(1, "Card full");
  e.origin = 7;
  e.version = 9;
  d.card.failNextAppendAfter(0);
  EXPECT_FALSE(s.log.append(e));
  EXPECT_EQ(e.origin, 7u);
  EXPECT_EQ(e.version, 9u);
}

TEST(Log, OutOfPsramFailsTheOpenInsteadOfCrashing) {
  Device d;
  {
    Device::Session s(d);
    Entry e = item(1, "x");
    ASSERT_TRUE(s.log.append(e));
  }
  pim::hostFailNextTryAlloc = true;
  Device::Session s(d);
  EXPECT_EQ(s.report.status, Log::OpenStatus::Failed);
  EXPECT_FALSE(s.log.writable());
}

namespace {
struct CollectVisitor final : pim::RecordVisitor {
  void onRecord(const pim::LogSlot& slot, const pim::RecordId& id, const uint8_t* entry) override {
    Entry e;
    ASSERT_EQ(pim::decodeEntry(entry, slot.size, e), pim::DecodeResult::Ok);
    ASSERT_EQ(e.id, id);
    titles[id[15]] = textOf(e, 1);
    ++calls;
  }
  std::map<int, std::string> titles;
  int calls = 0;
};
}  // namespace

// The store index is built from the same scan, without reading the card again.
TEST(Log, VisitorSeesEachWinningVersionDuringTheScan) {
  Device d;
  {
    Device::Session s(d);
    Entry a = item(1, "Old");
    Entry b = item(2, "Two");
    Entry c = item(1, "New");
    ASSERT_TRUE(s.log.append(a));
    ASSERT_TRUE(s.log.append(b));
    ASSERT_TRUE(s.log.append(c));
  }
  CollectVisitor visitor;
  pim::VersionClock versions(d.wall);
  Log log(d.card, versions, d.random);
  log.open(&visitor);
  EXPECT_EQ(visitor.titles[1], "New");
  EXPECT_EQ(visitor.titles[2], "Two");
  EXPECT_EQ(visitor.calls, 3);  // "Old" then "New" for item 1
}

// If the copy of a damaged file fails (card full), nothing is trimmed and the
// half-written copy is removed, so a later open tries again.
TEST(Log, FailedDamagedCopyTrimsNothingAndIsRetried) {
  Device d;
  {
    Device::Session s(d);
    Entry a = item(1, "First");
    Entry b = item(2, "Last");
    ASSERT_TRUE(s.log.append(a));
    ASSERT_TRUE(s.log.append(b));
  }
  std::vector<uint8_t>& file = d.card.mutableContents(kGen1);
  file[file.size() - 10] ^= 0x01;
  const std::vector<uint8_t> damaged = file;

  d.card.failNextCopyAfter(20);
  {
    Device::Session s(d);
    EXPECT_TRUE(s.report.savesRefused);
    EXPECT_FALSE(s.log.writable());
    EXPECT_FALSE(d.card.exists("/CrossPDA/damaged-1-1.log"));
    EXPECT_EQ(d.card.contents(kGen1), damaged);
  }
  Device::Session s(d);
  EXPECT_FALSE(s.report.savesRefused);
  ASSERT_EQ(s.report.damagedCopies, "/CrossPDA/damaged-1-1.log");
  EXPECT_EQ(d.card.contents("/CrossPDA/damaged-1-1.log"), damaged);
}

namespace {

// A store whose log holds old versions and deletions: items 0-29 saved,
// 0-9 edited twice, 20-24 deleted.
void fillWithHistory(Device& d) {
  Device::Session s(d);
  for (int n = 0; n < 30; ++n) {
    Entry e = item(n, "v1 " + std::to_string(n));
    ASSERT_TRUE(s.log.append(e));
  }
  for (int round = 2; round <= 3; ++round) {
    for (int n = 0; n < 10; ++n) {
      Entry e = item(n, "v" + std::to_string(round) + " " + std::to_string(n));
      ASSERT_TRUE(s.log.append(e));
    }
  }
  for (int n = 20; n < 25; ++n) {
    Entry marker;
    marker.type = kItem;
    marker.flags = pim::kFlagDeleted;
    marker.id = idFor(n);
    ASSERT_TRUE(s.log.append(marker));
  }
}

std::string expectedTitle(int n) {
  if (n < 10) return "v3 " + std::to_string(n);
  if (n >= 20 && n < 25) return "<deleted>";
  return "v1 " + std::to_string(n);
}

void expectHistoryIntact(Log& log, const std::string& where, size_t extraRecords = 0) {
  ASSERT_EQ(log.slots().size(), 30u + extraRecords) << where;
  for (int n = 0; n < 30; ++n) {
    const pim::LogSlot* slot = log.find(idFor(n));
    ASSERT_NE(slot, nullptr) << where << " item " << n;
    if (slot->flags & pim::kFlagDeleted) {
      EXPECT_EQ(expectedTitle(n), "<deleted>") << where << " item " << n;
    } else {
      EXPECT_EQ(titleOf(log, n), expectedTitle(n)) << where << " item " << n;
    }
  }
}

}  // namespace

TEST(Compaction, KeepsTheLatestVersionsAndDeletionMarkers) {
  Device d;
  fillWithHistory(d);
  Device::Session s(d);
  const uint64_t before = s.log.loadedBytes();
  ASSERT_TRUE(s.log.compact());
  EXPECT_EQ(s.log.generation(), 2u);
  EXPECT_LT(s.log.loadedBytes(), before);
  expectHistoryIntact(s.log, "after compact");
  EXPECT_TRUE(d.card.exists(kGen1));  // kept as the backup
  EXPECT_TRUE(d.card.exists("/CrossPDA/records-2.log"));

  Entry e = item(40, "After compaction");
  ASSERT_TRUE(s.log.append(e));

  Device::Session again(d);
  EXPECT_EQ(again.report.damagedRegions, 0u);
  EXPECT_EQ(again.log.generation(), 2u);
  EXPECT_EQ(again.log.copyId(), s.log.copyId());
  EXPECT_EQ(titleOf(again.log, 40), "After compaction");
  ASSERT_EQ(again.log.slots().size(), 31u);
}

TEST(Compaction, KeepsOnlyTheNewAndThePreviousGeneration) {
  Device d;
  fillWithHistory(d);
  {
    Device::Session s(d);
    ASSERT_TRUE(s.log.compact());
    ASSERT_TRUE(s.log.compact());
    EXPECT_EQ(s.log.generation(), 3u);
  }
  EXPECT_FALSE(d.card.exists(kGen1));
  EXPECT_TRUE(d.card.exists("/CrossPDA/records-2.log"));
  EXPECT_TRUE(d.card.exists("/CrossPDA/records-3.log"));
  Device::Session s(d);
  expectHistoryIntact(s.log, "two compactions");
}

// A cut at any byte of the compaction write, or during the deletes,
// reopens with every record intact, and saving still works.
TEST(Compaction, PowerCutAtAnyStepLosesNothing) {
  Device base;
  fillWithHistory(base);
  // Measure how many bytes a compaction writes.
  uint64_t compactBytes = 0;
  {
    Device probe;
    ASSERT_TRUE(probe.card.makeDirs(kDir));
    probe.card.putFile(kGen1, base.card.contents(kGen1));
    Device::Session s(probe);
    ASSERT_TRUE(s.log.compact());
    ASSERT_TRUE(probe.card.fileSize("/CrossPDA/records-2.log", compactBytes));
  }

  for (uint64_t cut = 0; cut <= compactBytes; ++cut) {
    Device d;
    ASSERT_TRUE(d.card.makeDirs(kDir));
    d.card.putFile(kGen1, base.card.contents(kGen1));
    {
      Device::Session s(d);
      d.card.cutPowerAfter(cut);
      s.log.compact();
    }
    d.card.restorePower();
    const std::string where = "cut " + std::to_string(cut);
    Device::Session s(d);
    ASSERT_EQ(s.report.status, Log::OpenStatus::Ok) << where;
    EXPECT_EQ(s.report.damagedRegions, 0u) << where;
    ASSERT_TRUE(s.log.writable()) << where;
    expectHistoryIntact(s.log, where);
    Entry e = item(50, "After the cut");
    ASSERT_TRUE(s.log.append(e)) << where;
    Device::Session again(d);
    EXPECT_EQ(titleOf(again.log, 50), "After the cut") << where;

    // And the next compaction tidies up whatever the cut left behind.
    ASSERT_TRUE(again.log.compact()) << where;
    Device::Session last(d);
    expectHistoryIntact(last.log, where + " then compacted", 1);
    EXPECT_EQ(titleOf(last.log, 50), "After the cut") << where;
  }
}

// Edits saved to a newer incomplete generation (no compaction-complete entry) survive
// compaction, and the new generation number skips past it.
TEST(Compaction, IncludesNewerIncompleteGenerations) {
  Device d;
  ASSERT_TRUE(d.card.makeDirs(kDir));
  std::vector<uint8_t> gen1 = encoded(logHeader(1, 1, 0x55, 100));
  appendBytes(gen1, encoded(stamped(item(1, "Old"), 0x55, 200)));
  d.card.putFile(kGen1, gen1);
  std::vector<uint8_t> gen2 = encoded(logHeader(1, 2, 0x55, 300));
  appendBytes(gen2, encoded(stamped(item(1, "Newer"), 0x55, 350)));
  d.card.putFile("/CrossPDA/records-2.log", gen2);

  {
    Device::Session s(d);
    EXPECT_EQ(s.log.generation(), 1u);
    ASSERT_TRUE(s.log.compact());
    EXPECT_EQ(s.log.generation(), 3u);
  }
  EXPECT_TRUE(d.card.exists(kGen1));
  EXPECT_FALSE(d.card.exists("/CrossPDA/records-2.log"));
  Device::Session s(d);
  EXPECT_EQ(s.log.generation(), 3u);
  EXPECT_EQ(titleOf(s.log, 1), "Newer");
}

TEST(Compaction, FailedWriteLeavesTheLogAsItWas) {
  Device d;
  fillWithHistory(d);
  Device::Session s(d);
  d.card.failNextAppendAfter(10);
  EXPECT_FALSE(s.log.compact());
  EXPECT_EQ(s.log.generation(), 1u);
  EXPECT_FALSE(d.card.exists("/CrossPDA/records-2.log"));
  expectHistoryIntact(s.log, "failed compaction");
  Entry e = item(60, "Still saving");
  EXPECT_TRUE(s.log.append(e));
}

TEST(Compaction, ReadOnlyStoreIsNotCompacted) {
  Device d;
  ASSERT_TRUE(d.card.makeDirs(kDir));
  std::vector<uint8_t> file = encoded(logHeader(2, 1, 0x77, 1000));
  d.card.putFile(kGen1, file);
  Device::Session s(d);
  EXPECT_FALSE(s.log.compact());
  EXPECT_FALSE(s.log.shouldCompact());
}

// Design D2: compact when dead entries exceed both half the file and 1 MiB.
TEST(Compaction, ShouldCompactFollowsTheThresholds) {
  Device d;
  Device::Session s(d);
  const std::string body(20 * 1024, 'x');
  for (int round = 0; round < 40; ++round) {  // ~800 KB dead after this
    Entry e = item(1, "Note");
    e.fields.push_back(text(2, body));
    ASSERT_TRUE(s.log.append(e));
  }
  EXPECT_FALSE(s.log.shouldCompact());  // under 1 MiB dead
  for (int round = 0; round < 20; ++round) {
    Entry e = item(1, "Note");
    e.fields.push_back(text(2, body));
    ASSERT_TRUE(s.log.append(e));
  }
  EXPECT_TRUE(s.log.shouldCompact());
  ASSERT_TRUE(s.log.compact());
  EXPECT_FALSE(s.log.shouldCompact());

  Device::Session live(d);
  for (int n = 2; n < 80; ++n) {  // lots of live data, little dead
    Entry e = item(n, "Note");
    e.fields.push_back(text(2, body));
    ASSERT_TRUE(live.log.append(e));
  }
  for (int round = 0; round < 60; ++round) {
    Entry e = item(1, "Note");
    e.fields.push_back(text(2, body));
    ASSERT_TRUE(live.log.append(e));
  }
  EXPECT_GT(live.log.loadedBytes() - live.log.liveRecordBytes(), 1024u * 1024);
  EXPECT_FALSE(live.log.shouldCompact());  // dead is over 1 MiB but under half
}

// The last write reaches the card but reports an error, and the half-done file
// can't be removed: it is emptied so it can't hide later saves at the next open.
TEST(Compaction, MisreportedFinalWriteCannotHideLaterSaves) {
  Device d;
  fillWithHistory(d);
  {
    Device::Session s(d);
    d.card.misreportNextAppend();  // the only batch: header, records and marker
    d.card.failNextRemove();
    EXPECT_FALSE(s.log.compact());
    EXPECT_TRUE(s.log.writable());
    Entry e = item(70, "Saved after the failed compaction");
    ASSERT_TRUE(s.log.append(e));
  }
  Device::Session s(d);
  EXPECT_EQ(s.log.generation(), 1u);
  EXPECT_EQ(titleOf(s.log, 70), "Saved after the failed compaction");
  expectHistoryIntact(s.log, "after misreported write", 1);
}

// Generation numbers are never reused, even for a file that appeared later.
TEST(Compaction, SkipsPastExistingGenerationNumbers) {
  Device d;
  fillWithHistory(d);
  Device::Session s(d);
  d.card.putFile("/CrossPDA/records-2.log", {});  // appeared after the open
  ASSERT_TRUE(s.log.compact());
  EXPECT_EQ(s.log.generation(), 3u);
  Device::Session again(d);
  EXPECT_EQ(again.log.generation(), 3u);
  expectHistoryIntact(again.log, "skipped number");
}
