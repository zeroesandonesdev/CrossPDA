// The store's side of a sync session (hub-sync design D3, D8, D16, D17;
// docs/pim-sync-protocol.md). The device never merges: a received entry is
// written as it is when it wins over the one held.
#include <algorithm>
#include <cstring>

#include "PimStore.h"

namespace pim {

namespace {

constexpr uint64_t kAheadLimitMs = 86400000;  // 24 h (protocol "Clocks")
constexpr size_t kMaxVectorEntries = 256;     // protocol "Common encodings"

bool hasArea(const PVector<uint8_t>& areas, uint8_t area) {
  return std::find(areas.begin(), areas.end(), area) != areas.end();
}

// Records the protocol syncs: items to links, and settings of shared areas.
bool synced(const RecordId& id, uint8_t type, const PVector<uint8_t>& areas) {
  if (type == kTypeSettings) return id == settingsId(id[15]) && hasArea(areas, id[15]);
  return type >= kTypeItem && type < kTypeSettings;
}

}  // namespace

PVector<RecordId> PimStore::idsToSend(const KnowledgeVector& vector, const PVector<uint8_t>& areas,
                                      const PVector<uint8_t>& previousAreas) const {
  struct Pick {
    uint64_t version;
    CopyId origin;
    RecordId id;
  };
  PVector<Pick> picks;
  picks.reserve(log.slots().size());  // one block, not repeated growth
  for (const auto& e : log.slots()) {
    const LogSlot& slot = e.second;
    if (!synced(e.first, slot.type, areas)) continue;
    const bool newlyShared = slot.type == kTypeSettings && !hasArea(previousAreas, e.first[15]);
    if (newlyShared || slot.version > vectorGet(vector, slot.origin))
      picks.push_back({slot.version, slot.origin, e.first});
  }
  std::sort(picks.begin(), picks.end(), [](const Pick& a, const Pick& b) {
    return a.version != b.version ? a.version < b.version : originAbove(b.origin, a.origin);
  });
  PVector<RecordId> ids;
  ids.reserve(picks.size());
  for (const Pick& p : picks) ids.push_back(p.id);
  return ids;
}

uint32_t PimStore::recordSize(const RecordId& id) const {
  const LogSlot* slot = log.find(id);
  return slot == nullptr ? 0 : slot->size;
}

bool PimStore::recordVersion(const RecordId& id, uint64_t& version, CopyId& origin) const {
  const LogSlot* slot = log.find(id);
  if (slot == nullptr) return false;
  version = slot->version;
  origin = slot->origin;
  return true;
}

bool PimStore::readRecord(const RecordId& id, uint8_t* dest) {
  const LogSlot* slot = log.find(id);
  return slot != nullptr && log.readRaw(*slot, dest);
}

bool PimStore::clockAhead(const uint8_t* entries, size_t len, int64_t trustedMs) {
  if (trustedMs <= 0) return false;
  EntryHeader h;
  for (size_t pos = 0; pos < len; pos += h.size) {
    if (checkEntry(entries + pos, len - pos, h) != DecodeResult::Ok) return false;
    if ((h.version >> 16) > static_cast<uint64_t>(trustedMs) + kAheadLimitMs) return true;
  }
  return false;
}

PimStore::ApplyStatus PimStore::applyBatch(const uint8_t* entries, size_t len, int64_t trustedMs,
                                           const PVector<uint8_t>& areas, KnowledgeVector& vector,
                                           ApplyReport* report) {
  ApplyReport done;
  if (report != nullptr) *report = done;
  if (!writable()) return ApplyStatus::Failed;
  // Each entry is checked once; later passes use what this one keeps.
  struct Seen {
    uint32_t offset;
    EntryHeader header;
  };
  PVector<Seen> seen;
  PVector<CopyId> newOrigins;
  bool ahead = false;
  EntryHeader h;
  for (size_t pos = 0; pos < len; pos += h.size) {
    if (checkEntry(entries + pos, len - pos, h) != DecodeResult::Ok || h.type <= 0x0F) return ApplyStatus::Damaged;
    if (h.type == kTypeSettings && !synced(h.id, h.type, areas)) return ApplyStatus::Damaged;
    ahead = ahead || (trustedMs > 0 && (h.version >> 16) > static_cast<uint64_t>(trustedMs) + kAheadLimitMs);
    if (h.origin != log.copyId() && vectorGet(vector, h.origin) == 0 &&
        std::find(newOrigins.begin(), newOrigins.end(), h.origin) == newOrigins.end()) {
      newOrigins.push_back(h.origin);
    }
    seen.push_back({static_cast<uint32_t>(pos), h});
  }
  if (vector.size() + newOrigins.size() > kMaxVectorEntries) return ApplyStatus::Damaged;
  if (ahead) return ApplyStatus::ClockAhead;
  // The newer entries go to the card together; the rest are only counted.
  PsramBuffer kept(std::max<size_t>(len, 1));
  if (!kept.ok()) return ApplyStatus::Failed;
  size_t fill = 0;
  PVector<Seen> written;
  for (const Seen& e : seen) {
    versions.observe(e.header.version);  // above every received version first (D17)
    const LogSlot* held = log.find(e.header.id);
    if (held == nullptr || wins(e.header.version, e.header.origin, held->version, held->origin)) {
      std::memcpy(kept.data() + fill, entries + e.offset, e.header.size);
      written.push_back({static_cast<uint32_t>(fill), e.header});
      fill += e.header.size;
    }
  }
  PVector<uint8_t> pinBefore;
  const bool hadPin = pinField(pinBefore);
  if (fill > 0) {
    if (!log.appendBytes(kept.data(), fill, true)) return ApplyStatus::Failed;
    ++contentWrites;
    loading = true;
    for (const Seen& e : written) {
      const LogSlot* slot = log.find(e.header.id);
      if (slot != nullptr && slot->version == e.header.version && slot->origin == e.header.origin) {
        loadRecord(*slot, e.header.id, kept.data() + e.offset);
        done.settingsChanged = done.settingsChanged || e.header.type == kTypeSettings;
      }
    }
    loading = false;
    rebuildTimeIndex();
  }
  for (const Seen& e : seen) {
    if (e.header.origin != log.copyId()) vectorRaise(vector, e.header.origin, e.header.version);
  }
  PVector<uint8_t> pinAfter;
  const bool hasPin = pinField(pinAfter);
  if (hadPin != hasPin || pinBefore != pinAfter) {
    setPrivateShown(false);  // the new PIN is needed to see them (D13)
    done.pinChanged = true;
  }
  done.written = static_cast<uint32_t>(written.size());
  if (report != nullptr) *report = done;
  return ApplyStatus::Ok;
}

bool PimStore::dropUnlisted(RecordId* listed, size_t count, const KnowledgeVector& hubVector,
                            const PVector<uint8_t>& areas) {
  if (!writable()) return false;
  std::sort(listed, listed + count);  // std::array compares as unsigned bytes
  PVector<RecordId> drop;
  PVector<LogSlot> slots;
  for (const auto& e : log.slots()) {
    const LogSlot& slot = e.second;
    if (!synced(e.first, slot.type, areas) || slot.version > vectorGet(hubVector, slot.origin) ||
        std::binary_search(listed, listed + count, e.first)) {
      continue;
    }
    drop.push_back(e.first);
    slots.push_back(slot);
  }
  if (drop.empty()) return true;
  if (!log.compact(&drop)) return false;
  ++contentWrites;
  loading = true;
  for (size_t i = 0; i < drop.size(); ++i) {
    slots[i].flags = kFlagDeleted;
    loadRecord(slots[i], drop[i], nullptr);
  }
  loading = false;
  rebuildTimeIndex();
  return true;
}

bool PimStore::resetSyncIdentity() {
  if (!writable() || !log.compact(nullptr, true)) return false;
  return peers.reset(log.copyId());
}

}  // namespace pim
