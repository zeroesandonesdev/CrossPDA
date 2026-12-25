// Backups: spec pim-store "Whole-store backup and restore" and firmware-updates
// "The store is backed up before an update" (task 7.4, design D14).
#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <iterator>

#include "StoreFixture.h"

namespace {

constexpr uint32_t kNoon = 12 * 60 * 60;

RecordId addNote(PimStore& store, const char* title) {
  Item item = withRoles(title, pim::kRoleNote);
  EXPECT_TRUE(store.createItem(item));
  return item.id;
}

}  // namespace

// Spec "Weekly backup": the last is 8 days old, so a new one is written and
// only the newest four are kept.
TEST(Backup, WeeklyBackup) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Fence");
  for (uint32_t date : {20270101u, 20270108u, 20270115u, 20270122u}) ASSERT_TRUE(s.store.backupNow(date, kNoon));
  EXPECT_TRUE(s.store.backupIfDue(20270128, kNoon));  // 6 days: not due
  EXPECT_EQ(s.store.backups().size(), 4u);
  EXPECT_TRUE(s.store.backupIfDue(20270130, kNoon));  // 8 days: due
  pim::PVector<pim::PString> names = s.store.backups();
  ASSERT_EQ(names.size(), 4u);
  EXPECT_EQ(names[0], "2027-01-30-120000.log");
  EXPECT_EQ(names[3], "2027-01-08-120000.log");
  EXPECT_FALSE(d.card.exists("/CrossPDA/backups/2027-01-01-120000.log"));
  uint64_t bytes = 0;
  ASSERT_TRUE(s.store.backupSize(names[0], bytes));  // shown in the Restore list
  EXPECT_GT(bytes, 0u);
  EXPECT_FALSE(s.store.backupSize("2027-01-01-120000.log", bytes));
}

// Spec "Update backups": install backups keep their own newest two and never
// push out regular ones.
TEST(Backup, UpdateBackupsKeptSeparately) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Fence");
  using Kind = pim::PimStore::BackupKind;
  for (uint32_t date : {20270101u, 20270108u, 20270115u, 20270122u}) ASSERT_TRUE(s.store.backupNow(date, kNoon));
  for (uint32_t seconds : {kNoon + 1, kNoon + 2, kNoon + 3}) {
    ASSERT_TRUE(s.store.backupNow(20270123, seconds, Kind::BeforeUpdate));
  }
  const pim::PVector<pim::PString> names = s.store.backups();
  ASSERT_EQ(names.size(), 6u);
  EXPECT_EQ(names[0], "2027-01-23-120003-update.log");
  EXPECT_EQ(names[1], "2027-01-23-120002-update.log");
  EXPECT_EQ(names[2], "2027-01-22-120000.log");
  EXPECT_EQ(names[5], "2027-01-01-120000.log");
  EXPECT_FALSE(d.card.exists("/CrossPDA/backups/2027-01-23-120001-update.log"));
  // An update backup doesn't count as the weekly one.
  EXPECT_TRUE(s.store.backupIfDue(20270130, kNoon));
  EXPECT_EQ(s.store.backups()[0], "2027-01-30-120000.log");
  EXPECT_FALSE(d.card.exists("/CrossPDA/backups/2027-01-01-120000.log"));
  // An update backup can be restored like any other; the safety copy is regular.
  EXPECT_EQ(s.store.restoreBackup("2027-01-23-120003-update.log", 20270131, kNoon), PimStore::RestoreStatus::Done);
  const pim::PVector<pim::PString> after = s.store.backups();
  ASSERT_EQ(after.size(), 6u);
  EXPECT_EQ(after[0], "2027-01-31-120000.log");
  EXPECT_EQ(after[1], "2027-01-30-120000.log");
  EXPECT_EQ(after[2], "2027-01-23-120003-update.log");
  EXPECT_EQ(after[3], "2027-01-23-120002-update.log");
  EXPECT_FALSE(d.card.exists("/CrossPDA/backups/2027-01-08-120000.log"));
}

TEST(Backup, UpdateBackupsDontCountAsWeekly) {
  Device d;
  Device::Session s(d);
  ASSERT_TRUE(s.store.backupNow(20270101, kNoon, pim::PimStore::BackupKind::BeforeUpdate));
  EXPECT_TRUE(s.store.backupIfDue(20270101, kNoon));  // the same second: no name clash
  const pim::PVector<pim::PString> names = s.store.backups();
  ASSERT_EQ(names.size(), 2u);
  EXPECT_EQ(names[0], "2027-01-01-120000.log");
  EXPECT_EQ(names[1], "2027-01-01-120000-update.log");
}

TEST(Backup, FirstBackupIsDueAtOnceAndNamesMustBeNew) {
  Device d;
  Device::Session s(d);
  EXPECT_TRUE(s.store.backups().empty());
  EXPECT_TRUE(s.store.backupIfDue(20270101, 3661));
  EXPECT_EQ(s.store.backups()[0], "2027-01-01-010101.log");
  EXPECT_FALSE(s.store.backupNow(20270101, 3661));  // a backup never overwrites another
  EXPECT_FALSE(s.store.backupNow(20271301, 0));
  EXPECT_FALSE(s.store.backupNow(20270101, 24 * 60 * 60));
}

// Spec "Restore": the current store is first saved as a backup, then the
// store matches the chosen file.
TEST(Backup, Restore) {
  Device d;
  RecordId kept, later;
  {
    Device::Session s(d);
    kept = addNote(s.store, "Kept");
    ASSERT_TRUE(s.store.backupNow(20270101, kNoon));
    later = addNote(s.store, "Added later");
    Item edit = fetch(s.store, kept);
    edit.title = "Kept, renamed";
    ASSERT_TRUE(s.store.saveItem(edit));
    ASSERT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270108, kNoon), PimStore::RestoreStatus::Done);
    EXPECT_EQ(s.store.summary(kept)->title, "Kept");
    EXPECT_EQ(s.store.summary(later), nullptr);
    pim::PVector<pim::PString> names = s.store.backups();
    ASSERT_EQ(names.size(), 2u);
    EXPECT_EQ(names[0], "2027-01-08-120000.log");  // the safety backup
    // New saves after the restore go to the restored store.
    addNote(s.store, "After restore");
  }
  Device::Session s(d);
  EXPECT_EQ(s.store.summary(kept)->title, "Kept");
  EXPECT_EQ(s.store.summary(later), nullptr);
  EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 2u);

  // Restoring the safety backup brings the later state back.
  ASSERT_EQ(s.store.restoreBackup("2027-01-08-120000.log", 20270109, kNoon), PimStore::RestoreStatus::Done);
  EXPECT_EQ(s.store.summary(kept)->title, "Kept, renamed");
  EXPECT_NE(s.store.summary(later), nullptr);
}

TEST(Backup, RestoringTheOldestOfFourKeepsItUntilCopied) {
  Device d;
  Device::Session s(d);
  RecordId first = addNote(s.store, "First");
  ASSERT_TRUE(s.store.backupNow(20270101, kNoon));
  addNote(s.store, "Second");
  for (uint32_t date : {20270102u, 20270103u, 20270104u}) ASSERT_TRUE(s.store.backupNow(date, kNoon));
  ASSERT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270105, kNoon), PimStore::RestoreStatus::Done);
  EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 1u);
  EXPECT_NE(s.store.summary(first), nullptr);
  EXPECT_EQ(s.store.backups().size(), 4u);
}

TEST(Backup, OnlyListedBackupsCanBeRestored) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Note");
  EXPECT_EQ(s.store.restoreBackup("../records-1.log", 20270101, kNoon), PimStore::RestoreStatus::Refused);
  EXPECT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270101, kNoon), PimStore::RestoreStatus::Refused);
  EXPECT_TRUE(s.store.backups().empty());  // refused before the safety backup
}

// A power cut part way through copying a backup in: the next open drops the
// partial copy and loads the store as it was.
TEST(Backup, PartialRestoreCopyIsDropped) {
  Device d;
  RecordId kept;
  uint64_t size = 0;
  {
    Device::Session s(d);
    kept = addNote(s.store, "Kept");
    ASSERT_TRUE(s.store.backupNow(20270101, kNoon));
    addNote(s.store, "Later");
    ASSERT_TRUE(d.card.fileSize("/CrossPDA/backups/2027-01-01-120000.log", size));
  }
  // What restoreFrom() leaves after a cut: the marker and a partial copy.
  const uint8_t generation[4] = {9, 0, 0, 0};
  ASSERT_TRUE(d.card.append("/CrossPDA/restore.pending", generation, 4));
  std::vector<uint8_t> bytes(size);
  struct Sink final : pim::ReadSink {
    std::vector<uint8_t>* out;
    size_t at = 0;
    bool onData(const uint8_t* data, size_t len) override {
      std::copy(data, data + len, out->begin() + at);
      at += len;
      return true;
    }
  } sink;
  sink.out = &bytes;
  ASSERT_TRUE(d.card.readRange("/CrossPDA/backups/2027-01-01-120000.log", 0, size, bytes.data(), bytes.size(), sink));
  ASSERT_TRUE(d.card.append("/CrossPDA/records-9.log", bytes.data(), bytes.size() - 10));

  Device::Session s(d);
  EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 2u);
  EXPECT_FALSE(d.card.exists("/CrossPDA/records-9.log"));
  EXPECT_FALSE(d.card.exists("/CrossPDA/restore.pending"));
}

// firmware-updates "Update with data": the update flow writes a backup and
// stops if it fails.
TEST(Backup, PreUpdateBackupFailsOnAFullCard) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Note");
  d.card.failNextAppendAfter(0);
  EXPECT_FALSE(s.store.backupNow(20270101, kNoon));
  EXPECT_TRUE(s.store.backups().empty());  // no partial file is left
  EXPECT_TRUE(s.store.backupNow(20270101, kNoon));
}

// The restore's writes fail: the store is as it was and a second try works.
TEST(Backup, FailedRestoreWriteLeavesTheStore) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Kept");
  ASSERT_TRUE(s.store.backupNow(20270101, kNoon));
  addNote(s.store, "Later");
  const pim::CopyId copy = s.store.copyId();
  d.card.failAppendsTo("/CrossPDA/records-1.log");
  EXPECT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon), PimStore::RestoreStatus::Refused);
  d.card.failAppendsTo("");
  EXPECT_TRUE(s.store.writable());
  EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 2u);
  Device::Session again(d);
  EXPECT_EQ(again.store.itemsWithRole(pim::kRoleNote).size(), 2u);
  EXPECT_EQ(again.store.copyId(), copy);
  EXPECT_EQ(again.store.restoreBackup("2027-01-01-120000.log", 20270103, kNoon), PimStore::RestoreStatus::Done);
  EXPECT_EQ(again.store.itemsWithRole(pim::kRoleNote).size(), 1u);
}

namespace {

const char* const kBackupDir = "/CrossPDA/backups/";

void writeBackups(PimStore& store, std::initializer_list<uint32_t> dates) {
  for (uint32_t date : dates) ASSERT_TRUE(store.backupNow(date, kNoon));
}

}  // namespace

// A power cut while writing a backup leaves a partial file under a backup
// name: it is not listed, doesn't count as recent, and is deleted later.
TEST(Backup, PartialBackupIsIgnored) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Note");
  writeBackups(s.store, {20270101});
  std::vector<uint8_t>& bytes = d.card.mutableContents(std::string(kBackupDir) + "2027-01-01-120000.log");
  bytes.resize(bytes.size() - 3);
  EXPECT_TRUE(s.store.backups().empty());
  EXPECT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon), PimStore::RestoreStatus::Refused);
  EXPECT_TRUE(s.store.backupIfDue(20270102, kNoon));  // due: the partial one doesn't count
  EXPECT_EQ(s.store.backups().size(), 1u);
  EXPECT_FALSE(d.card.exists("/CrossPDA/backups/2027-01-01-120000.log"));
}

// A backup whose middle is damaged still ends with its marker, so it is
// listed, but the full check before a restore refuses it.
TEST(Backup, DamagedBackupIsNotRestored) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Note");
  writeBackups(s.store, {20270101});
  std::vector<uint8_t>& bytes = d.card.mutableContents(std::string(kBackupDir) + "2027-01-01-120000.log");
  bytes[bytes.size() / 2] ^= 0xFF;
  ASSERT_EQ(s.store.backups().size(), 1u);
  EXPECT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon), PimStore::RestoreStatus::Refused);
  EXPECT_EQ(s.store.backups().size(), 1u);  // refused before the safety backup
}

// A clock set back makes the new backup's name sort oldest: it is kept.
TEST(Backup, NewestIsKeptWhenTheClockWentBack) {
  Device d;
  Device::Session s(d);
  writeBackups(s.store, {20270101, 20270108, 20270115, 20270122});
  ASSERT_TRUE(s.store.backupNow(20000101, kNoon));
  EXPECT_TRUE(d.card.exists("/CrossPDA/backups/2000-01-01-120000.log"));
  EXPECT_EQ(s.store.backups().size(), 4u);
  EXPECT_FALSE(d.card.exists("/CrossPDA/backups/2027-01-01-120000.log"));
}

// A failed restore of the oldest of four doesn't prune the chosen backup.
TEST(Backup, FailedRestoreKeepsTheChosenBackup) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Note");
  writeBackups(s.store, {20270101, 20270102, 20270103, 20270104});
  d.card.failAppendsTo("/CrossPDA/records-1.log");
  EXPECT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270105, kNoon), PimStore::RestoreStatus::Refused);
  EXPECT_TRUE(d.card.exists("/CrossPDA/backups/2027-01-01-120000.log"));
  EXPECT_TRUE(d.card.exists("/CrossPDA/backups/2027-01-05-120000.log"));  // the safety backup
}

// A store opened read-only (newer format) is not backed up under this
// version's format number.
TEST(Backup, ReadOnlyStoreIsNotBackedUp) {
  Device d;
  {
    Device::Session s(d);
    addNote(s.store, "Note");
  }
  std::vector<uint8_t>& bytes = d.card.mutableContents("/CrossPDA/records-1.log");
  bytes[46] = 2;  // format version 2; see PimStoreTest
  const uint32_t size = bytes[2] | bytes[3] << 8 | bytes[4] << 16 | bytes[5] << 24;
  const uint32_t crc = pim::crc32(bytes.data(), size - 4);
  for (int i = 0; i < 4; ++i) bytes[size - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
  Device::Session s(d);
  ASSERT_FALSE(s.store.writable());
  EXPECT_FALSE(s.store.backupNow(20270101, kNoon));
}

// If the partial restore copy can't be deleted, it is still not loaded, and
// the marker stays for the next open.
TEST(Backup, PartialRestoreCopyThatCantBeDeletedIsNotLoaded) {
  Device d;
  {
    Device::Session s(d);
    addNote(s.store, "Kept");
  }
  Item ghost = withRoles("Only in the partial copy", pim::kRoleNote);
  {
    // A partial copy: a real log made elsewhere, cut short before its marker.
    Device other;
    other.random = d.random;
    {
      Device::Session o(other);
      ASSERT_TRUE(o.store.createItem(ghost));
      ASSERT_TRUE(o.store.backupNow(20270101, kNoon));
    }
    std::vector<uint8_t> copy = other.card.mutableContents("/CrossPDA/backups/2027-01-01-120000.log");
    copy.resize(copy.size() - 10);
    ASSERT_TRUE(d.card.append("/CrossPDA/records-9.log", copy.data(), copy.size()));
  }
  const uint8_t generation[4] = {9, 0, 0, 0};
  ASSERT_TRUE(d.card.append("/CrossPDA/restore.pending", generation, 4));
  d.card.failNextRemove();
  {
    Device::Session s(d);
    EXPECT_EQ(s.store.summary(ghost.id), nullptr);
    EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 1u);
    EXPECT_TRUE(d.card.exists("/CrossPDA/restore.pending"));
  }
  Device::Session s(d);
  EXPECT_FALSE(d.card.exists("/CrossPDA/records-9.log"));
  EXPECT_FALSE(d.card.exists("/CrossPDA/restore.pending"));
}

// The backup is damaged after the check (a card read error): the full
// batches read before it are restored, nothing it skipped becomes a
// deletion, and the store reports the restore as unfinished until one
// completes.
TEST(Backup, DamagedAfterTheCheckDeletesNothing) {
  Device d;
  const std::string path = std::string(kBackupDir) + "2027-01-01-120000.log";
  {
    Device::Session s(d);
    // Two 64 KB write batches: the first is written before the damage.
    for (const char* title : {"One", "Two", "Three", "Four"}) {
      Item item = withRoles(title, pim::kRoleNote);
      item.body = std::string(30000, 'x');
      ASSERT_TRUE(s.store.createItem(item));
    }
    ASSERT_TRUE(s.store.backupNow(20270101, kNoon));
    addNote(s.store, "Later");
    size_t at = 0;
    // Damaged once the restore has started writing, after its check.
    d.card.beforeRead = [&](const std::string& p, uint64_t offset) {
      if (p != path || offset != 0 || at != 0 || !d.card.exists("/CrossPDA/restore.unfinished")) return;
      std::vector<uint8_t>& bytes = d.card.mutableContents(path);
      at = bytes.size() - 1000;  // in the last record, after the others
      bytes[at] ^= 0xFF;
    };
    EXPECT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon), PimStore::RestoreStatus::Unfinished);
    d.card.beforeRead = nullptr;
    ASSERT_NE(at, 0u);
    d.card.mutableContents(path)[at] ^= 0xFF;
    EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 5u);  // "Later" not deleted
    EXPECT_TRUE(d.card.exists(path.c_str()));                     // the chosen backup is kept
  }
  {
    Device::Session s(d);
    EXPECT_TRUE(s.opened.restoreUnfinished);
    EXPECT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270103, kNoon), PimStore::RestoreStatus::Done);
  }
  Device::Session s(d);
  EXPECT_FALSE(s.opened.restoreUnfinished);
  EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 4u);
}

// Only the final compaction fails: everything is written, and the status
// says so.
TEST(Backup, FailedFinalCompactionIsReported) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Kept");
  ASSERT_TRUE(s.store.backupNow(20270101, kNoon));
  addNote(s.store, "Later");
  d.card.failAppendsTo("/CrossPDA/records-2.log");
  EXPECT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon), PimStore::RestoreStatus::Uncompacted);
  d.card.failAppendsTo("");
  EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 1u);
  Device::Session again(d);
  EXPECT_FALSE(again.opened.restoreUnfinished);
  EXPECT_EQ(again.store.itemsWithRole(pim::kRoleNote).size(), 1u);
}

// A backup that can't be read is refused before anything is written.
TEST(Backup, UnreadableBackupIsRefused) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Note");
  writeBackups(s.store, {20270101, 20270102, 20270103, 20270104});
  d.card.failReadsAt("/CrossPDA/backups/2027-01-01-120000.log", 10);
  EXPECT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270105, kNoon), PimStore::RestoreStatus::Refused);
  EXPECT_TRUE(s.store.writable());
  EXPECT_FALSE(d.card.exists("/CrossPDA/backups/2027-01-05-120000.log"));  // no safety backup either
  EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 1u);
}

// hub-sync design D15: Restore latest brings back only what was deleted or
// is missing; everything else stays as it is. The copy ID never changes.
TEST(Backup, RestoreLatestBringsBackOnlyWhatWasLost) {
  Device d;
  Device::Session s(d);
  const RecordId edited = addNote(s.store, "Fence");
  const RecordId deleted = addNote(s.store, "Gate");
  ASSERT_TRUE(s.store.backupNow(20270101, kNoon));
  Item edit = fetch(s.store, edited);
  edit.title = "Fence, north";
  ASSERT_TRUE(s.store.saveItem(edit));
  ASSERT_TRUE(s.store.deleteItem(deleted));
  const RecordId added = addNote(s.store, "Hedge");
  const pim::CopyId copy = s.store.copyId();
  ASSERT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon, PimStore::RestoreMode::Latest),
            PimStore::RestoreStatus::Done);
  EXPECT_EQ(s.store.summary(edited)->title, "Fence, north");
  ASSERT_NE(s.store.summary(deleted), nullptr);
  EXPECT_EQ(s.store.summary(deleted)->title, "Gate");
  EXPECT_NE(s.store.summary(added), nullptr);
  EXPECT_EQ(s.store.copyId(), copy);
  Device::Session again(d);
  EXPECT_EQ(again.store.copyId(), copy);
  EXPECT_EQ(again.store.itemsWithRole(pim::kRoleNote).size(), 3u);
}

// Restore from backup writes each record as a new version of this copy,
// every field stamped at it.
TEST(Backup, RestoredRecordsAreNewVersionsStampedAtThem) {
  Device d;
  Device::Session s(d);
  const RecordId id = addNote(s.store, "Fence");
  ASSERT_TRUE(s.store.backupNow(20270101, kNoon));
  Item edit = fetch(s.store, id);
  edit.title = "Fence, north";
  ASSERT_TRUE(s.store.saveItem(edit));
  ASSERT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon), PimStore::RestoreStatus::Done);
  std::vector<uint8_t> entry(s.store.recordSize(id));
  ASSERT_TRUE(s.store.readRecord(id, entry.data()));
  pim::EntryHeader h;
  ASSERT_EQ(pim::checkEntry(entry.data(), entry.size(), h), pim::DecodeResult::Ok);
  pim::Stamps stamps;
  ASSERT_TRUE(pim::readStamps(entry.data(), h, stamps));
  EXPECT_EQ(h.origin, s.store.copyId());
  EXPECT_EQ(stamps.base, h.version);
  EXPECT_TRUE(stamps.fields.empty());
  EXPECT_EQ(s.store.summary(id)->title, "Fence");
}

// A backup written before field stamps (and by a byte-copy firmware)
// restores in both modes.
TEST(Backup, OldBackupRestoresInBothModes) {
  Device d;
  Device::Session s(d);
  const RecordId kept = addNote(s.store, "Kept");
  // An unstamped backup, as older firmware wrote it: the Log alone stamps nothing.
  MemoryFileSystem oldCard;
  pim::VersionClock oldClock(d.clock);
  SeededRandom oldRandom;
  pim::Log oldLog(oldCard, oldClock, oldRandom);
  ASSERT_NE(oldLog.open().status, pim::Log::OpenStatus::Failed);
  Item old = withRoles("From an old backup", pim::kRoleNote);
  old.id = pim::RecordId{9, 9, 9};
  old.created = old.changed = d.clock.now - kDay;
  pim::Entry entry;
  ASSERT_TRUE(pim::encodeItem(old, entry));
  ASSERT_TRUE(oldLog.append(entry));
  ASSERT_TRUE(oldCard.makeDirs("/b"));
  ASSERT_TRUE(oldLog.writeBackup("/b/old.log"));
  ASSERT_TRUE(d.card.makeDirs("/CrossPDA/backups"));
  d.card.putFile("/CrossPDA/backups/2026-01-01-120000.log", oldCard.contents("/b/old.log"));

  ASSERT_EQ(s.store.restoreBackup("2026-01-01-120000.log", 20270102, kNoon, PimStore::RestoreMode::Latest),
            PimStore::RestoreStatus::Done);
  ASSERT_NE(s.store.summary(old.id), nullptr);
  EXPECT_NE(s.store.summary(kept), nullptr);  // Latest leaves the rest alone
  ASSERT_EQ(s.store.restoreBackup("2026-01-01-120000.log", 20270103, kNoon), PimStore::RestoreStatus::Done);
  EXPECT_NE(s.store.summary(old.id), nullptr);
  EXPECT_EQ(s.store.summary(kept), nullptr);  // not in the backup: deleted
}

// After a restore whose marker couldn't be deleted, saves follow and the last
// is torn by a power cut: the restored store and its saves stay.
TEST(Backup, LeftoverMarkerDoesNotDropARestoredStore) {
  Device d;
  RecordId after;
  {
    Device::Session s(d);
    addNote(s.store, "Old");
    writeBackups(s.store, {20270101});
    addNote(s.store, "Gone after the restore");
    ASSERT_EQ(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon), PimStore::RestoreStatus::Done);
  }
  ASSERT_TRUE(d.card.exists("/CrossPDA/records-2.log"));
  const uint8_t generation[4] = {2, 0, 0, 0};  // the restored generation
  ASSERT_TRUE(d.card.append("/CrossPDA/restore.pending", generation, 4));
  {
    Device::Session s(d);
    after = addNote(s.store, "Saved after the restore");
    d.card.cutPowerAfter(20);
    Item torn = withRoles("Torn", pim::kRoleNote);
    EXPECT_FALSE(s.store.createItem(torn));
  }
  d.card.restorePower();
  Device::Session s(d);
  EXPECT_NE(s.store.summary(after), nullptr);
  EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 2u);
  EXPECT_FALSE(d.card.exists("/CrossPDA/restore.pending"));
}

// hub-sync task 4.6: a backup the firmware writes of the shared `basic` store
// is test/pim_fixtures/backup/device-basic.log, which the desktop restores in
// both modes (RestoreTest.kt). PIM_FIXTURES_REGENERATE=1 rewrites it.
TEST(Backup, SharedDeviceBackupFixture) {
  const std::string dir = PIM_FIXTURES_DIR;
  std::ifstream logIn(dir + "/logs/basic.log", std::ios::binary);
  std::vector<uint8_t> log((std::istreambuf_iterator<char>(logIn)), std::istreambuf_iterator<char>());
  ASSERT_FALSE(log.empty());
  Device d;
  ASSERT_TRUE(d.card.makeDirs("/CrossPDA"));
  d.card.putFile("/CrossPDA/records-1.log", log);
  d.clock.now = 1799323200000;  // 2027-01-07 12:00 UTC
  Device::Session s(d);
  ASSERT_TRUE(s.store.backupNow(20270107, kNoon));
  const std::vector<uint8_t>& written = d.card.contents("/CrossPDA/backups/2027-01-07-120000.log");
  const std::string path = dir + "/backup/device-basic.log";
  if (std::getenv("PIM_FIXTURES_REGENERATE") != nullptr)
    std::ofstream(path, std::ios::binary)
        .write(reinterpret_cast<const char*>(written.data()), static_cast<std::streamsize>(written.size()));
  std::ifstream in(path, std::ios::binary);
  ASSERT_TRUE(in.good()) << path << " missing; run with PIM_FIXTURES_REGENERATE=1";
  const std::vector<uint8_t> stored((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  EXPECT_TRUE(stored == written) << "the firmware's backup of basic.log changed; regenerate after review";
}

// hub-sync task 10.1: a backup the desktop writes (test/pim_fixtures/backup/hub-written.log,
// made by BackupTest.theSharedHubBackupFixture in Kotlin) restores on the device in both
// modes. In it, under the desktop's copy ID, `basic` has its task renamed, its note
// deleted and a note added.
TEST(Backup, SharedHubBackupFixture) {
  const std::string dir = PIM_FIXTURES_DIR;
  std::ifstream logIn(dir + "/logs/basic.log", std::ios::binary);
  const std::vector<uint8_t> log((std::istreambuf_iterator<char>(logIn)), std::istreambuf_iterator<char>());
  std::ifstream hubIn(dir + "/backup/hub-written.log", std::ios::binary);
  ASSERT_TRUE(hubIn.good()) << "hub-written.log missing; run the Kotlin BackupTest with PIM_FIXTURES_REGENERATE=1";
  const std::vector<uint8_t> hub((std::istreambuf_iterator<char>(hubIn)), std::istreambuf_iterator<char>());
  ASSERT_FALSE(log.empty());
  const auto id = [](const char* hex) {
    RecordId out{};
    for (size_t i = 0; i < out.size(); ++i) {
      out[i] = static_cast<uint8_t>(std::stoi(std::string(hex + 2 * i, 2), nullptr, 16));
    }
    return out;
  };
  const RecordId task = id("7d3dba489c44dcceaaea756dc3f90117");
  const RecordId note = id("4a281c9e93f6a1f4b4db3284c009ef04");
  for (const auto mode : {PimStore::RestoreMode::FromBackup, PimStore::RestoreMode::Latest}) {
    SCOPED_TRACE(mode == PimStore::RestoreMode::FromBackup ? "from backup" : "latest");
    Device d;
    ASSERT_TRUE(d.card.makeDirs("/CrossPDA/backups"));
    d.card.putFile("/CrossPDA/records-1.log", log);
    d.card.putFile("/CrossPDA/backups/2027-01-07-120200.log", hub);
    d.clock.now = 1799409600000;  // 2027-01-08 12:00 UTC
    Device::Session s(d);
    ASSERT_EQ(s.store.restoreBackup("2027-01-07-120200.log", 20270108, kNoon, mode), PimStore::RestoreStatus::Done);
    // Missing here: back in both modes.
    RecordId added{};
    for (const RecordId& n : s.store.itemsWithRole(pim::kRoleNote)) {
      if (s.store.summary(n)->title == "Written on the desktop") added = n;
    }
    ASSERT_NE(s.store.summary(added), nullptr);
    EXPECT_EQ(fetch(s.store, added).body, "Hub text");
    // Written under the desktop's copy ID: based on the desktop's body, as if typed again on it.
    std::vector<uint8_t> entry(s.store.recordSize(added));
    ASSERT_TRUE(s.store.readRecord(added, entry.data()));
    pim::EntryHeader h;
    ASSERT_EQ(pim::checkEntry(entry.data(), entry.size(), h), pim::DecodeResult::Ok);
    pim::Stamps stamps;
    ASSERT_TRUE(pim::readStamps(entry.data(), h, stamps));
    EXPECT_EQ(stamps.body.origin, s.store.copyId());
    EXPECT_NE(stamps.body.basedOrigin, s.store.copyId());
    EXPECT_NE(stamps.body.basedOrigin, 0u);
    EXPECT_NE(stamps.body.basedVersion, 0u);
    if (mode == PimStore::RestoreMode::FromBackup) {
      EXPECT_EQ(s.store.summary(task)->title, "Order more gravel");  // the backup wins
      EXPECT_EQ(s.store.summary(note), nullptr);                     // deleted in the backup
    } else {
      EXPECT_EQ(s.store.summary(task)->title, "Order gravel");  // live here: left alone
      ASSERT_NE(s.store.summary(note), nullptr);
    }
  }
}
