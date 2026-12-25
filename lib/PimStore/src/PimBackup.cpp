// Whole-store backups (spec pim-store, design D14, task 7.4).
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "PimRecurrence.h"
#include "PimStore.h"

namespace pim {

namespace {

// YYYY-MM-DD-HHMMSS.log, or YYYY-MM-DD-HHMMSS-update.log before an install.
constexpr size_t kBackupNameLength = 21;
constexpr const char* kUpdateSuffix = "-update.log";
constexpr size_t kUpdateNameLength = 17 + 11;  // YYYY-MM-DD-HHMMSS + kUpdateSuffix

bool isUpdateBackup(const char* name) {
  return std::strlen(name) == kUpdateNameLength && std::strcmp(name + 17, kUpdateSuffix) == 0;
}

bool isBackupName(const char* name) {
  const bool plain = std::strlen(name) == kBackupNameLength && std::strcmp(name + 17, ".log") == 0;
  if (!plain && !isUpdateBackup(name)) return false;
  for (size_t i = 0; i < 17; ++i) {
    const bool dash = i == 4 || i == 7 || i == 10;
    if (dash ? name[i] != '-' : (name[i] < '0' || name[i] > '9')) return false;
  }
  return true;
}

// The YYYYMMDD date of a backup name.
uint32_t backupDate(const PString& name) {
  uint32_t date = 0;
  for (size_t i = 0; i < 10; ++i) {
    if (name[i] != '-') date = date * 10 + static_cast<uint32_t>(name[i] - '0');
  }
  return date;
}

struct BackupSink final : DirSink {
  void onEntry(const char* name, bool isDirectory) override {
    if (!isDirectory && isBackupName(name)) names.emplace_back(name);
  }
  PVector<PString> names;
};

}  // namespace

PVector<PString> PimStore::backupFiles(bool completeOnly) {
  BackupSink found;
  const std::string dir = log.directory() + "/backups";
  if (fs.exists(dir.c_str())) fs.listDir(dir.c_str(), found);
  PVector<PString> names;
  for (PString& name : found.names) {
    // A power cut can leave a partial file under a backup name.
    if (!completeOnly || log.endsWithMarker(dir + "/" + name.c_str())) names.push_back(std::move(name));
  }
  std::sort(names.begin(), names.end(), [](const PString& a, const PString& b) { return a > b; });
  return names;
}

PVector<PString> PimStore::backups() { return backupFiles(true); }

bool PimStore::backupSize(const PString& name, uint64_t& bytes) {
  const std::string path = log.directory() + "/backups/" + name.c_str();
  return fs.fileSize(path.c_str(), bytes);
}

bool PimStore::writeBackupFile(uint32_t localDate, uint32_t localSeconds, const BackupKind kind, PString& name) {
  if (!isValidDate(localDate) || localSeconds >= 24 * 60 * 60) return false;
  const std::string dir = log.directory() + "/backups";
  if (!fs.makeDirs(dir.c_str())) return false;
  char text[kUpdateNameLength + 1];
  std::snprintf(text, sizeof(text), "%04u-%02u-%02u-%02u%02u%02u%s", static_cast<unsigned>(localDate / 10000),
                static_cast<unsigned>(localDate / 100 % 100), static_cast<unsigned>(localDate % 100),
                static_cast<unsigned>(localSeconds / 3600), static_cast<unsigned>(localSeconds / 60 % 60),
                static_cast<unsigned>(localSeconds % 60), kind == BackupKind::BeforeUpdate ? kUpdateSuffix : ".log");
  name = text;
  return log.writeBackup(dir + "/" + text);
}

// Names sort by date, but a clock set back can make the newest backup sort
// oldest, so the ones just written or being restored are always kept. A
// failed delete leaves an extra file, nothing worse.
void PimStore::pruneBackups(const PString& keepA, const PString& keepB) {
  const std::string dir = log.directory() + "/backups/";
  size_t kept[2] = {0, 0};  // regular, before update
  if (!keepA.empty()) ++kept[isUpdateBackup(keepA.c_str()) ? 1 : 0];
  if (!keepB.empty() && keepB != keepA) ++kept[isUpdateBackup(keepB.c_str()) ? 1 : 0];
  for (const PString& name : backupFiles(false)) {
    if (name == keepA || name == keepB) continue;
    const size_t kind = isUpdateBackup(name.c_str()) ? 1 : 0;
    if (kept[kind] < (kind == 1 ? kMaxUpdateBackups : kMaxBackups) && log.endsWithMarker(dir + name.c_str())) {
      ++kept[kind];
    } else {
      fs.remove((dir + name.c_str()).c_str());
    }
  }
}

bool PimStore::backupNow(uint32_t localDate, uint32_t localSeconds, const BackupKind kind) {
  PString name;
  if (!writeBackupFile(localDate, localSeconds, kind, name)) return false;
  pruneBackups(name, PString());
  return true;
}

bool PimStore::backupIfDue(uint32_t localDate, uint32_t localSeconds) {
  if (!isValidDate(localDate)) return false;
  // The newest regular backup; one dated after today (a clock set back) also
  // counts as recent.
  for (const PString& name : backups()) {
    if (isUpdateBackup(name.c_str())) continue;
    if (dayNumber(localDate) - dayNumber(backupDate(name)) < 7) return true;
    break;
  }
  return backupNow(localDate, localSeconds);
}

// Streams a backup into the live log as new versions from this copy (design
// D15), batching appends so the card is synced about once per 64 KB.
struct PimStore::Restorer final : RecordVisitor {
  Restorer(PimStore& store, RestoreMode mode) : store(store), mode(mode), batch(kBatchBytes) {}

  void onRecord(const LogSlot& slot, const RecordId& id, const uint8_t* entry) override {
    if (!ok || isZeroId(id)) return;
    if (mode == RestoreMode::FromBackup) seen.push_back(id);
    const bool deleted = (slot.flags & kFlagDeleted) != 0;
    const LogSlot* current = store.log.find(id);
    const bool gone = current == nullptr || (current->flags & kFlagDeleted) != 0;
    if (mode == RestoreMode::Latest && (deleted || !gone)) return;
    Entry e;
    e.type = slot.type;
    e.flags = slot.flags;
    e.id = id;
    e.origin = store.log.copyId();
    e.version = store.versions.next();
    if (!deleted) {
      FieldReader reader(entry, slot.size);
      FieldRef ref;
      while (reader.next(ref)) {
        if (ref.tag == kStampsTag) continue;
        Field f;
        f.tag = ref.tag;
        f.value.assign(entry + ref.offset, entry + ref.offset + ref.length);
        e.fields.push_back(std::move(f));
      }
      if (slot.type == kTypeItem || slot.type == kTypeSettings) {
        Stamps stamps;
        stamps.base = e.version;
        stamps.body = BodyStamp{e.version, e.origin, 0, 0};
        if (slot.type == kTypeItem) bodyBasis(gone ? nullptr : current, slot, id, entry, stamps.body);
        writeStamps(e, stamps);
      }
    }
    add(e);
  }

  // Based like a local edit of the current body when that is this copy's
  // own; otherwise as if the backup's text were typed again on its own body.
  void bodyBasis(const LogSlot* current, const LogSlot& slot, const RecordId& id, const uint8_t* entry,
                 BodyStamp& body) {
    Stamps now;
    if (current != nullptr && current->type == kTypeItem) {
      PsramBuffer bytes(current->size);
      if (!bytes.ok() || !store.log.readRaw(*current, bytes.data())) {
        ok = false;
        return;
      }
      EntryHeader h = headerOf(*current, id);
      readStamps(bytes.data(), h, now);
      if (now.body.origin == body.origin) {
        body.basedVersion = now.body.basedVersion;
        body.basedOrigin = now.body.basedOrigin;
        return;
      }
    }
    Stamps old;
    readStamps(entry, headerOf(slot, id), old);
    const bool own = old.body.origin == body.origin;
    body.basedVersion = own ? old.body.basedVersion : old.body.version;
    body.basedOrigin = own ? old.body.basedOrigin : old.body.origin;
  }

  void add(const Entry& e) {
    std::vector<uint8_t> bytes;
    if (!encodeEntry(e, bytes)) {
      ok = false;
      return;
    }
    if (fill + bytes.size() > batch.size()) flush();
    if (bytes.size() > batch.size()) {
      append(bytes.data(), bytes.size());
    } else {
      std::memcpy(batch.data() + fill, bytes.data(), bytes.size());
      fill += bytes.size();
    }
  }

  void flush() {
    if (fill > 0) {
      append(batch.data(), fill);
    }
    fill = 0;
  }

  void append(const uint8_t* data, size_t len) {
    if (!ok) return;
    ok = store.log.appendBytes(data, len, true);
    // A failed append is cut off again unless that failed too (read-only).
    wrote = wrote || ok || !store.log.writable();
  }

  static constexpr size_t kBatchBytes = 64 * 1024;
  PimStore& store;
  RestoreMode mode;
  PsramBuffer batch;
  size_t fill = 0;
  PVector<RecordId> seen;  // FromBackup only: 16 B per record in the backup
  bool ok = true;
  bool wrote = false;
};

PimStore::RestoreStatus PimStore::restoreBackup(const PString& name, uint32_t localDate, uint32_t localSeconds,
                                                RestoreMode mode) {
  if (!writable()) return RestoreStatus::Refused;
  const PVector<PString> names = backups();
  if (std::find(names.begin(), names.end(), name) == names.end()) return RestoreStatus::Refused;
  const std::string path = log.directory() + "/backups/" + name.c_str();
  // Damaged: restoring it would silently do nothing.
  if (!log.isCompleteSnapshot(path)) return RestoreStatus::Refused;
  PString safety;
  if (!writeBackupFile(localDate, localSeconds, BackupKind::Regular, safety)) return RestoreStatus::Refused;
  // Marks the store as part restored until every record is written.
  const std::string marker = restoreMarkerPath();
  fs.remove(marker.c_str());
  if (!fs.append(marker.c_str(), reinterpret_cast<const uint8_t*>(name.c_str()), name.size())) {
    fs.remove(marker.c_str());
    pruneBackups(safety, name);
    return RestoreStatus::Refused;
  }
  Restorer restorer(*this, mode);
  // A read that fails part way (the card, after the check above) must not
  // turn the records it skipped into deletions.
  bool ok = restorer.batch.ok() && log.forEachRecord(path, restorer);
  if (ok) restorer.flush();  // else what is still buffered is dropped
  ok = ok && restorer.ok;
  if (ok && mode == RestoreMode::FromBackup) {
    // What the backup lacks is deleted. IDs first: appends change the index.
    std::sort(restorer.seen.begin(), restorer.seen.end());
    PVector<std::pair<RecordId, uint8_t>> extra;
    for (const auto& e : log.slots()) {
      if (e.second.flags == 0 && !std::binary_search(restorer.seen.begin(), restorer.seen.end(), e.first)) {
        extra.emplace_back(e.first, e.second.type);
      }
    }
    for (const auto& r : extra) {
      Entry e;
      e.type = r.second;
      e.flags = kFlagDeleted;
      e.id = r.first;
      e.origin = log.copyId();
      e.version = versions.next();
      restorer.add(e);
    }
    restorer.flush();
    ok = restorer.ok;
  }
  // Each written record is whole: restoring again finishes a cut restore.
  if (ok || !restorer.wrote) fs.remove(marker.c_str());
  const OpenResult opened = open();
  RestoreStatus status = RestoreStatus::Done;
  if (opened.restoreUnfinished) {
    status = restorer.wrote ? RestoreStatus::Unfinished : RestoreStatus::Refused;
  } else if (opened.log.status == Log::OpenStatus::Failed || !compactNow()) {
    status = RestoreStatus::Uncompacted;
  }
  if (!ok && !restorer.wrote) status = RestoreStatus::Refused;
  pruneBackups(safety, status == RestoreStatus::Done ? PString() : name);  // keep the chosen one if it didn't take
  return status;
}

}  // namespace pim
