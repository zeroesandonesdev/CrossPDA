// Backups: spec pim-store "Whole-store backup and restore" and firmware-updates
// "The store is backed up before an update" (task 7.4, design D14).
#include <gtest/gtest.h>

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
  EXPECT_TRUE(s.store.restoreBackup("2027-01-23-120003-update.log", 20270131, kNoon));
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
    ASSERT_TRUE(s.store.restoreBackup("2027-01-01-120000.log", 20270108, kNoon));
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
  ASSERT_TRUE(s.store.restoreBackup("2027-01-08-120000.log", 20270109, kNoon));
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
  ASSERT_TRUE(s.store.restoreBackup("2027-01-01-120000.log", 20270105, kNoon));
  EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 1u);
  EXPECT_NE(s.store.summary(first), nullptr);
  EXPECT_EQ(s.store.backups().size(), 4u);
}

TEST(Backup, OnlyListedBackupsCanBeRestored) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Note");
  EXPECT_FALSE(s.store.restoreBackup("../records-1.log", 20270101, kNoon));
  EXPECT_FALSE(s.store.restoreBackup("2027-01-01-120000.log", 20270101, kNoon));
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

TEST(Backup, FailedRestoreCopyLeavesTheStore) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Kept");
  ASSERT_TRUE(s.store.backupNow(20270101, kNoon));
  addNote(s.store, "Later");
  d.card.failNextCopyAfter(20);
  EXPECT_FALSE(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon));
  EXPECT_FALSE(d.card.exists("/CrossPDA/restore.pending"));
  EXPECT_EQ(s.store.itemsWithRole(pim::kRoleNote).size(), 2u);
  Device::Session again(d);
  EXPECT_EQ(again.store.itemsWithRole(pim::kRoleNote).size(), 2u);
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
  EXPECT_FALSE(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon));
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
  EXPECT_FALSE(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon));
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
  d.card.failNextCopyAfter(20);
  EXPECT_FALSE(s.store.restoreBackup("2027-01-01-120000.log", 20270105, kNoon));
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

// The restored copy can't be read at the reopen: neither it nor the old store
// is changed, saves are refused, and the chosen backup (oldest of four) stays.
TEST(Backup, UnreadableRestoredCopyKeepsEverything) {
  Device d;
  Device::Session s(d);
  addNote(s.store, "Note");
  writeBackups(s.store, {20270101, 20270102, 20270103, 20270104});
  d.card.failReadsAt("/CrossPDA/records-2.log", 10);
  EXPECT_FALSE(s.store.restoreBackup("2027-01-01-120000.log", 20270105, kNoon));
  EXPECT_FALSE(s.store.writable());
  EXPECT_TRUE(d.card.exists("/CrossPDA/backups/2027-01-01-120000.log"));
  EXPECT_TRUE(d.card.exists("/CrossPDA/restore.pending"));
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
    ASSERT_TRUE(s.store.restoreBackup("2027-01-01-120000.log", 20270102, kNoon));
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
