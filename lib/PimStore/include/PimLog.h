#pragma once

#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "PimEntry.h"
#include "PimFileSystem.h"
#include "PimIds.h"
#include "PimItem.h"
#include "PimMemory.h"

namespace pim {

constexpr uint8_t kTypeLogHeader = 0x01;
constexpr uint8_t kTypeCompactionComplete = 0x02;
constexpr uint16_t kFormatVersion = 1;

// Where the winning version of one record is (docs/pim-record-format.md).
struct LogSlot {
  uint64_t offset = 0;
  uint64_t version = 0;
  CopyId origin = 0;
  uint32_t generation = 0;
  uint32_t size = 0;
  uint8_t type = 0;
  uint8_t flags = 0;
};

// N from "<prefix>N.log" (N from 1, no leading zeros, at most 2^32 - 1).
bool generationNumber(const char* name, const char* prefix, uint32_t& out);

struct RecordIdHash {
  size_t operator()(const RecordId& id) const noexcept {
    size_t h;
    std::memcpy(&h, id.data(), sizeof(h));
    return h;
  }
};

using SlotMap = std::unordered_map<RecordId, LogSlot, RecordIdHash, std::equal_to<RecordId>,
                                   PsramAllocator<std::pair<const RecordId, LogSlot>>>;

inline EntryHeader headerOf(const LogSlot& slot, const RecordId& id) {
  EntryHeader h;
  h.size = slot.size;
  h.type = slot.type;
  h.flags = slot.flags;
  h.id = id;
  h.origin = slot.origin;
  h.version = slot.version;
  return h;
}

// Told about each record version that becomes the winner for its ID while
// the log is opened. `entry` is the whole checked entry, valid only during the
// call; an ID may be reported again when a newer version is found. Slots move
// when the log is compacted, so keep IDs and look slots up with Log::find().
class RecordVisitor {
 public:
  virtual void onRecord(const LogSlot& slot, const RecordId& id, const uint8_t* entry) = 0;

 protected:
  ~RecordVisitor() = default;
};

// The append-only log of design D1-D2: finds the live generation, loads the
// latest version of every record into an index, and appends new versions.
class Log {
 public:
  enum class OpenStatus : uint8_t {
    Ok,
    Created,        // no log existed; a new store was made
    ReadOnlyNewer,  // written by a newer format: readable, saves refused
    Failed,         // can't open, size or create a log file, or out of PSRAM
  };

  struct OpenReport {
    OpenStatus status = OpenStatus::Failed;
    uint32_t damagedRegions = 0;  // damage found, not counting a torn last save
    bool tornTail = false;        // the last save was cut off and dropped
    std::string damagedCopies;    // paths of copies made by this open, separated by ';'
    bool savesRefused = false;    // damage could not be made safe; see writable()
  };

  Log(FileSystem& fs, VersionClock& clock, RandomSource& random, std::string dir = "/CrossPDA");
  Log(const Log&) = delete;
  Log& operator=(const Log&) = delete;

  OpenReport open(RecordVisitor* visitor = nullptr);

  // Stamps `entry` with this copy's origin and a new version (or `version`,
  // taken from the clock by the caller), then appends it durably. On failure
  // `entry` and the log are as before; if the log can't be rolled back, it
  // refuses further saves until reopened.
  bool append(Entry& entry, uint64_t version = 0);
  // Appends whole encoded entries as they are (received ones keep their origin
  // and version) with one card sync, after moving the clock above them.
  // Refuses bytes that aren't a run of good record entries, unless the caller
  // has `checked` them already.
  bool appendBytes(const uint8_t* data, size_t len, bool checked = false);

  // Writes the latest version of every record (deletion markers included) to a
  // new generation, then deletes older ones except the one it replaced, which
  // stays as a backup (design D2). Slots move to the new file. On failure the
  // log is unchanged; a power cut at any point loses nothing. Only records are
  // kept: meta entries other than the header and marker are dropped.
  // `drop` records are left out (no marker kept) and leave the index once the
  // new generation is complete; `newIdentity` writes it under a new copy ID
  // (design D16).
  bool compact(const PVector<RecordId>* drop = nullptr, bool newIdentity = false);
  // Writes the same content as compact() to `path` (a backup, design D14),
  // leaving the log as it is. Refused while read-only: the header would claim
  // this version's format for a newer version's records. A failed write
  // removes the file; a power cut can leave a partial one (see below).
  bool writeBackup(const std::string& path);
  // Cheap check for listing: the file ends with a "compaction complete" entry.
  bool endsWithMarker(const std::string& path);
  // Full check before a restore: reads the whole file and checks every entry
  // and the marker's checksum.
  bool isCompleteSnapshot(const std::string& path);
  // Calls `visitor` for every record entry in the file at `path` (a backup),
  // with a slot giving its type, flags, origin, version and size only. True
  // only if the whole file was read and is a complete snapshot, as
  // isCompleteSnapshot() checks.
  bool forEachRecord(const std::string& path, RecordVisitor& visitor);
  // True when dead entries exceed both half the loaded log and 1 MiB (D2).
  bool shouldCompact() const;
  uint64_t loadedBytes() const { return totalBytes; }
  uint64_t liveRecordBytes() const { return recordBytes; }

  // Reads the raw bytes of the entry `slot` points to into `dest` (slot.size
  // bytes) and checks them.
  bool readRaw(const LogSlot& slot, uint8_t* dest);

  // Reads and decodes the stored version that `slot` points to.
  bool readEntry(const LogSlot& slot, Entry& out);

  const LogSlot* find(const RecordId& id) const;
  const SlotMap& slots() const { return index; }

  CopyId copyId() const { return copy; }
  uint32_t generation() const { return liveGeneration; }
  bool writable() const { return isOpen && !readOnly && !failed; }

  std::string generationPath(uint32_t generation) const;
  const std::string& directory() const { return dir; }

 private:
  struct ScanResult;

  bool scanFile(uint32_t generation, ScanResult& result, RecordVisitor* visitor);
  // Generation 0 checks a file without adding its records to the index.
  bool scanPath(const std::string& path, uint32_t generation, ScanResult& result, RecordVisitor* visitor);
  bool indexEntry(const EntryHeader& header, uint32_t generation, uint64_t offset);
  bool hasDamagedCopy(uint32_t generation);
  bool keepDamagedCopy(uint32_t generation, bool allowPartial, std::string& copyPath);
  bool encodeHeader(uint32_t generation, std::vector<uint8_t>& bytes);
  bool writeHeader(uint32_t generation);
  bool removeOldGenerations(uint32_t keepA, uint32_t keepB);
  // One record's place in a snapshot: its slot and its offset in the new file.
  struct Move {
    LogSlot* slot;
    uint32_t offsetLow;  // two halves: PSRAM blocks are only 4-byte aligned
    uint32_t offsetHigh;
  };
  // Writes header, every record in file order and the marker to `path`.
  // `order` (index.size() entries) gets each record's new offset.
  // `drop` (sorted) records are left out; `count` gets the number written.
  bool writeSnapshot(const std::string& path, uint32_t headerGeneration, Move* order, uint64_t& written,
                     const PVector<RecordId>* drop, size_t& count);
  bool nextGeneration(uint32_t& next);
  bool writeRaw(const uint8_t* data, size_t len);
  // A byte-copy restore by firmware before hub-sync, cut by a power cut.
  void finishPendingRestore(std::vector<uint32_t>& generations);
  std::string pendingPath() const { return dir + "/restore.pending"; }

  FileSystem& fs;
  VersionClock& clock;
  RandomSource& random;
  std::string dir;
  SlotMap index;
  CopyId copy = 0;
  uint32_t liveGeneration = 0;
  uint64_t liveSize = 0;
  uint64_t totalBytes = 0;   // all loaded log files
  uint64_t recordBytes = 0;  // the winning version of every record
  bool isOpen = false;
  bool readOnly = false;
  bool failed = false;
};

}  // namespace pim
