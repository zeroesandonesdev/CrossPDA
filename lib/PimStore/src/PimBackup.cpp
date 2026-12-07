// Whole-store backups (spec pim-store, design D14, task 7.4).
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "PimRecurrence.h"
#include "PimStore.h"

namespace pim {

namespace {

// YYYY-MM-DD-HHMMSS.log
constexpr size_t kBackupNameLength = 21;

bool isBackupName(const char* name) {
  if (std::strlen(name) != kBackupNameLength || std::strcmp(name + 17, ".log") != 0) return false;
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

bool PimStore::writeBackupFile(uint32_t localDate, uint32_t localSeconds, PString& name) {
  if (!isValidDate(localDate) || localSeconds >= 24 * 60 * 60) return false;
  const std::string dir = log.directory() + "/backups";
  if (!fs.makeDirs(dir.c_str())) return false;
  char text[kBackupNameLength + 1];
  std::snprintf(text, sizeof(text), "%04u-%02u-%02u-%02u%02u%02u.log", static_cast<unsigned>(localDate / 10000),
                static_cast<unsigned>(localDate / 100 % 100), static_cast<unsigned>(localDate % 100),
                static_cast<unsigned>(localSeconds / 3600), static_cast<unsigned>(localSeconds / 60 % 60),
                static_cast<unsigned>(localSeconds % 60));
  name = text;
  return log.writeBackup(dir + "/" + text);
}

// Names sort by date, but a clock set back can make the newest backup sort
// oldest, so the ones just written or being restored are always kept. A
// failed delete leaves an extra file, nothing worse.
void PimStore::pruneBackups(const PString& keepA, const PString& keepB) {
  const std::string dir = log.directory() + "/backups/";
  size_t kept = (keepA.empty() ? 0 : 1) + (keepB.empty() || keepB == keepA ? 0 : 1);
  for (const PString& name : backupFiles(false)) {
    if (name == keepA || name == keepB) continue;
    if (kept < kMaxBackups && log.endsWithMarker(dir + name.c_str())) {
      ++kept;
    } else {
      fs.remove((dir + name.c_str()).c_str());
    }
  }
}

bool PimStore::backupNow(uint32_t localDate, uint32_t localSeconds) {
  PString name;
  if (!writeBackupFile(localDate, localSeconds, name)) return false;
  pruneBackups(name, PString());
  return true;
}

bool PimStore::backupIfDue(uint32_t localDate, uint32_t localSeconds) {
  if (!isValidDate(localDate)) return false;
  PVector<PString> names = backups();
  // A newest backup dated after today (a clock set back) also counts as recent.
  if (!names.empty() && dayNumber(localDate) - dayNumber(backupDate(names[0])) < 7) return true;
  return backupNow(localDate, localSeconds);
}

bool PimStore::restoreBackup(const PString& name, uint32_t localDate, uint32_t localSeconds) {
  if (!writable()) return false;
  const PVector<PString> names = backups();
  if (std::find(names.begin(), names.end(), name) == names.end()) return false;
  const std::string path = log.directory() + "/backups/" + name.c_str();
  if (!log.isCompleteSnapshot(path)) return false;  // damaged: restoring it would silently do nothing
  // The safety backup comes first; pruning waits until `name` is copied in.
  PString safety;
  if (!writeBackupFile(localDate, localSeconds, safety)) return false;
  uint32_t target = 0;
  if (!log.restoreFrom(path, target)) {
    pruneBackups(safety, name);
    return false;
  }
  const OpenResult opened = open();
  const bool ok = opened.log.status != Log::OpenStatus::Failed && log.generation() == target;
  pruneBackups(safety, ok ? PString() : name);  // keep the chosen backup if the restore didn't take
  return ok;
}

}  // namespace pim
