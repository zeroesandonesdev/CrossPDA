// The sync file (hub-sync design D11; record format "Sync file").
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "PimLog.h"
#include "PimSync.h"

namespace pim {

namespace {

constexpr uint8_t kTypeHeader = 0x01;
constexpr uint8_t kTypeComplete = 0x02;
constexpr uint8_t kTypePairing = 0x30;
constexpr uint8_t kTypeVector = 0x31;
constexpr uint64_t kMaxFileBytes = 1024 * 1024;

constexpr size_t kReadChunk = 4096;

struct PeerFileSink final : DirSink {
  void onEntry(const char* name, bool isDirectory) override {
    uint32_t n = 0;
    if (!isDirectory && generationNumber(name, "sync-peers-", n)) generations.push_back(n);
  }
  std::vector<uint32_t> generations;
};

struct BufferSink final : ReadSink {
  BufferSink(uint8_t* dest, size_t cap) : dest(dest), cap(cap) {}
  bool onData(const uint8_t* data, size_t len) override {
    const size_t n = std::min(len, cap - count);
    std::memcpy(dest + count, data, n);
    count += n;
    return count < cap;
  }
  uint8_t* dest;
  size_t cap;
  size_t count = 0;
};

void addField(Entry& e, uint16_t tag, const void* data, size_t len) {
  Field f;
  f.tag = tag;
  f.value.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + len);
  e.fields.push_back(std::move(f));
}

void addU64(Entry& e, uint16_t tag, uint64_t v) {
  uint8_t b[8];
  for (int i = 0; i < 8; ++i) b[i] = static_cast<uint8_t>(v >> (8 * i));
  addField(e, tag, b, sizeof(b));
}

uint64_t readU64(const std::vector<uint8_t>& v) { return getLe64(v.data()); }

Entry fileHeader(CopyId self, uint64_t version, uint32_t generation) {
  Entry e;
  e.type = kTypeHeader;
  e.origin = self;
  e.version = version;
  const uint8_t format[2] = {1, 0};
  const uint8_t number[4] = {static_cast<uint8_t>(generation), static_cast<uint8_t>(generation >> 8),
                             static_cast<uint8_t>(generation >> 16), static_cast<uint8_t>(generation >> 24)};
  addField(e, 1, format, 2);
  addField(e, 2, number, 4);
  return e;
}

Entry pairingEntry(const Pairing& p) {
  Entry e;
  e.type = kTypePairing;
  e.id = p.id;
  addField(e, 1, p.key, sizeof(p.key));
  addU64(e, 2, p.peer);
  addField(e, 3, p.name.data(), p.name.size());
  if (!p.peerVector.empty()) {
    std::vector<uint8_t> v;
    encodeVector(p.peerVector, v);
    addField(e, 4, v.data(), v.size());
  }
  if (!p.areas.empty()) addField(e, 5, p.areas.data(), p.areas.size());
  if (!p.address.empty()) addField(e, 6, p.address.data(), p.address.size());
  if (p.lastSession != 0) addU64(e, 7, static_cast<uint64_t>(p.lastSession));
  if (p.peerOwnHighest != 0) addU64(e, 8, p.peerOwnHighest);
  return e;
}

Entry vectorEntry(const KnowledgeVector& vector) {
  Entry e;
  e.type = kTypeVector;
  std::vector<uint8_t> v;
  encodeVector(vector, v);
  addField(e, 1, v.data(), v.size());
  return e;
}

}  // namespace

SyncPeers::SyncPeers(FileSystem& fs, VersionClock& clock, const std::string& dir) : fs(fs), clock(clock), dir(dir) {}

std::string SyncPeers::path(uint32_t generation) const {
  char name[32];
  std::snprintf(name, sizeof(name), "/sync-peers-%lu.log", static_cast<unsigned long>(generation));
  return dir + name;
}

void SyncPeers::apply(const Entry& e) {
  if (e.type == kTypeVector) {
    for (const Field& f : e.fields) {
      if (f.tag == 1) decodeVector(f.value.data(), f.value.size(), known);
    }
    return;
  }
  if (e.type != kTypePairing) return;
  auto it = std::find_if(list.begin(), list.end(), [&](const Pairing& p) { return p.id == e.id; });
  if (it != list.end()) list.erase(it);
  if ((e.flags & kFlagDeleted) != 0) return;
  Pairing p;
  p.id = e.id;
  bool keyed = false;
  for (const Field& f : e.fields) {
    const auto& v = f.value;
    if (f.tag == 1 && v.size() == sizeof(p.key)) {
      std::copy(v.begin(), v.end(), p.key);
      keyed = true;
    } else if (f.tag == 2 && v.size() == 8) {
      p.peer = readU64(v);
    } else if (f.tag == 3) {
      p.name.assign(v.begin(), v.end());
    } else if (f.tag == 4) {
      decodeVector(v.data(), v.size(), p.peerVector);
    } else if (f.tag == 5) {
      p.areas.assign(v.begin(), v.end());
    } else if (f.tag == 6) {
      p.address.assign(v.begin(), v.end());
    } else if (f.tag == 7 && v.size() == 8) {
      p.lastSession = static_cast<int64_t>(readU64(v));
    } else if (f.tag == 8 && v.size() == 8) {
      p.peerOwnHighest = readU64(v);
    }
  }
  if (keyed) list.push_back(std::move(p));  // no key: no use as a pairing
}

bool SyncPeers::open(CopyId copy) {
  self = copy;
  list.clear();
  known.clear();
  live = 0;
  size = 0;
  usable = false;
  PeerFileSink found;
  if (!fs.listDir(dir.c_str(), found)) return false;
  std::sort(found.generations.rbegin(), found.generations.rend());
  bool stale = false;
  for (uint32_t g : found.generations) {
    const std::string file = path(g);
    if (live != 0) {
      fs.remove(file.c_str());  // older than the one in use
      continue;
    }
    // Can't read it: keep every file and refuse saves.
    uint64_t fileSize = 0;
    if (!fs.fileSize(file.c_str(), fileSize) || fileSize > kMaxFileBytes) return false;
    PsramBuffer bytes(std::max<uint64_t>(fileSize, 1));
    PsramBuffer chunk(kReadChunk);
    if (!bytes.ok() || !chunk.ok()) return false;
    BufferSink sink(bytes.data(), fileSize);
    if (fileSize > 0 &&
        (!fs.readRange(file.c_str(), 0, fileSize, chunk.data(), chunk.size(), sink) || sink.count != fileSize)) {
      return false;
    }
    bool header = false;
    bool complete = false;
    CopyId writer = 0;
    size_t pos = 0;
    EntryHeader h;
    while (pos < fileSize && checkEntry(bytes.data() + pos, fileSize - pos, h) == DecodeResult::Ok) {
      if (pos == 0) {
        header = h.type == kTypeHeader;
        writer = h.origin;
      }
      if (h.type == kTypeComplete) {
        FieldReader reader(bytes.data() + pos, h.size);
        FieldRef ref;
        while (reader.next(ref)) {
          if (ref.tag == 2 && ref.length == 4) {
            uint32_t crc = 0;
            std::memcpy(&crc, bytes.data() + pos + ref.offset, 4);  // little-endian host and device
            complete = complete || crc == crc32(bytes.data(), pos);
          }
        }
      }
      pos += h.size;
    }
    if (!header || (g != 1 && !complete)) {
      fs.remove(file.c_str());  // a cut rewrite: the older generation stays in use
      continue;
    }
    // Written under another copy ID (a Reset cut short): its pairings and
    // vector are not this copy's.
    stale = writer != copy;
    for (size_t at = 0; !stale && at < pos; at += h.size) {
      Entry e;
      decodeEntry(bytes.data() + at, pos - at, e);
      peekHeader(bytes.data() + at, h);
      apply(e);
    }
    // A torn last append is dropped so the next one follows good bytes.
    if (pos < fileSize && !fs.truncate(file.c_str(), pos)) return false;
    live = g;
    size = pos;
  }
  usable = !stale || rewrite();
  return usable;
}

bool SyncPeers::append(Entry& e) {
  if (!usable) return false;
  e.origin = self;
  std::vector<uint8_t> bytes;
  // The first entry starts generation 1, which counts once it has its header.
  if (live == 0) encodeEntry(fileHeader(self, clock.next(), 1), bytes);
  e.version = clock.next();
  if (!encodeEntry(e, bytes)) return false;
  const uint32_t g = live == 0 ? 1 : live;
  if (!fs.append(path(g).c_str(), bytes.data(), bytes.size())) {
    if (live == 0) {
      fs.remove(path(g).c_str());
    } else {
      fs.truncate(path(g).c_str(), size);
    }
    return false;
  }
  live = g;
  size += bytes.size();
  apply(e);
  if (size > kRewriteBytes) rewrite();  // a failed rewrite leaves the file in use
  return true;
}

bool SyncPeers::rewrite() {
  if (live == UINT32_MAX) return false;
  const uint32_t next = live + 1;
  std::vector<uint8_t> bytes;
  encodeEntry(fileHeader(self, clock.next(), next), bytes);
  uint32_t count = 0;
  for (const Pairing& p : list) {
    Entry e = pairingEntry(p);
    e.origin = self;
    e.version = clock.next();
    encodeEntry(e, bytes);
    ++count;
  }
  if (!known.empty()) {
    Entry e = vectorEntry(known);
    e.origin = self;
    e.version = clock.next();
    encodeEntry(e, bytes);
    ++count;
  }
  Entry complete;
  complete.type = kTypeComplete;
  complete.origin = self;
  complete.version = clock.next();
  const uint32_t crc = crc32(bytes.data(), bytes.size());
  addField(complete, 1, &count, 4);  // little-endian host and device
  addField(complete, 2, &crc, 4);
  encodeEntry(complete, bytes);
  if (fs.exists(path(next).c_str()) || !fs.append(path(next).c_str(), bytes.data(), bytes.size())) {
    if (!fs.remove(path(next).c_str())) fs.truncate(path(next).c_str(), 0);
    return false;
  }
  live = next;  // the old generation is deleted at the next open
  size = bytes.size();
  return true;
}

bool SyncPeers::savePairing(const Pairing& pairing) {
  Entry e = pairingEntry(pairing);
  return append(e);
}

bool SyncPeers::removePairing(const RecordId& id) {
  Entry e;
  e.type = kTypePairing;
  e.flags = kFlagDeleted;
  e.id = id;
  return append(e);
}

bool SyncPeers::saveVector(const KnowledgeVector& vector) {
  Entry e = vectorEntry(vector);
  return append(e);
}

bool SyncPeers::reset(CopyId copy) {
  if (!usable) return false;
  self = copy;
  list.clear();
  known.clear();
  if (live == 0) return true;  // no file: nothing to forget
  // On failure the old file stays, written under the old ID, so the next
  // open discards it; until then nothing more is written to it.
  usable = rewrite();
  return usable;
}

}  // namespace pim
