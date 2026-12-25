#pragma once

// Sync support in the store (hub-sync design D3, D5, D8, D11): field stamps,
// knowledge vectors and the sync file. docs/pim-record-format.md and
// docs/pim-sync-protocol.md define the bytes.
#include <cstdint>
#include <string>
#include <vector>

#include "PimEntry.h"
#include "PimFileSystem.h"
#include "PimIds.h"
#include "PimItem.h"

namespace pim {

constexpr uint16_t kStampsTag = 65520;       // "Field stamps"
constexpr uint16_t kDeletedWithTag = 65521;  // "Labelled deletion markers"
constexpr uint16_t kBodyTag = 2;             // an item's body: its stamp has an origin and based-on

struct BodyStamp {
  uint64_t version = 0;
  CopyId origin = 0;
  uint64_t basedVersion = 0;
  CopyId basedOrigin = 0;
};

struct Stamps {
  struct FieldStamp {
    uint16_t tag;
    uint64_t version;
  };
  uint64_t base = 0;
  PVector<FieldStamp> fields;  // ascending tags; an item's body is in `body`
  BodyStamp body;
  uint64_t of(uint16_t tag) const;
};

// The stamps of a checked item or settings entry. Absent or stale stamps give
// every field the entry's version and the body the entry's origin; returns
// false in that case.
bool readStamps(const uint8_t* entry, const EntryHeader& header, Stamps& out);
// Replaces tag 65520 in `next` (version and origin set) with `stamps`.
void writeStamps(Entry& next, const Stamps& stamps);
// Stamps `next` against `stored` (a checked entry of the same record; null
// for a new one): a field that changed, appeared or went gets next.version.
void stampEntry(Entry& next, const uint8_t* stored, const EntryHeader* storedHeader);

// Per origin, the highest version received or written (design D3), copy IDs
// ascending as unsigned bytes.
struct VectorEntry {
  CopyId copy;
  uint64_t version;
};
using KnowledgeVector = PVector<VectorEntry>;
uint64_t vectorGet(const KnowledgeVector& vector, CopyId copy);
void vectorRaise(KnowledgeVector& vector, CopyId copy, uint64_t version);
void encodeVector(const KnowledgeVector& vector, std::vector<uint8_t>& out);
bool decodeVector(const uint8_t* data, size_t len, KnowledgeVector& out);

// One pairing in the sync file (record format "Sync file", type 0x30).
struct Pairing {
  RecordId id{};
  uint8_t key[32] = {};
  CopyId peer = 0;
  PString name;
  KnowledgeVector peerVector;  // the peer's vector from its last Done
  PVector<uint8_t> areas;      // the peer's area list from its last Done
  PString address;
  int64_t lastSession = 0;  // ms since 1970 UTC; 0 = never
  uint64_t peerOwnHighest = 0;
};

// /CrossPDA/sync-peers-<N>.log: this copy's pairings and knowledge vector.
// Only this copy writes it, so entries are in version order and the last one
// for an ID wins. Not synced and not backed up.
class SyncPeers {
 public:
  SyncPeers(FileSystem& fs, VersionClock& clock, const std::string& dir);
  // Loads the newest complete generation and deletes the others. False if
  // the folder can't be read; saves are then refused.
  bool open(CopyId self);
  const PVector<Pairing>& pairings() const { return list; }
  const KnowledgeVector& vector() const { return known; }
  bool savePairing(const Pairing& pairing);
  bool removePairing(const RecordId& id);
  bool saveVector(const KnowledgeVector& vector);
  // A new generation with no pairings and an empty vector, written as `self`
  // ("Reset sync identity", design D16).
  bool reset(CopyId self);
  uint32_t generation() const { return live; }
  static constexpr uint64_t kRewriteBytes = 16 * 1024;

 private:
  void apply(const Entry& entry);
  bool append(Entry& entry);
  // Writes the header, the winning entries and "complete" as generation
  // live + 1, then uses it.
  bool rewrite();
  std::string path(uint32_t generation) const;

  FileSystem& fs;
  VersionClock& clock;
  std::string dir;
  PVector<Pairing> list;
  KnowledgeVector known;
  CopyId self = 0;
  uint32_t live = 0;  // 0: no file yet
  uint64_t size = 0;
  bool usable = false;
};

}  // namespace pim
