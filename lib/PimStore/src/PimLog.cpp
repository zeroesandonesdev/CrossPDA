#include "PimLog.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace pim {

namespace {

constexpr size_t kReadChunk = 32 * 1024;  // a multiple of the 512-byte SD sector
// Holds the largest entry plus as much again, so the window is moved at most
// once per megabyte scanned.
constexpr size_t kWindowSize = 2 * size_t{kEntryMaxSize};
constexpr size_t kTypicalEntrySize = 256;  // only sizes the index up front

// Copies streamed data into a destination buffer.
struct CopySink final : ReadSink {
  CopySink(uint8_t* dest, size_t cap) : dest(dest), cap(cap) {}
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

// Collects N from each records-<N>.log (N from 1, no leading zeros).
struct GenerationSink final : DirSink {
  void onEntry(const char* name, bool isDirectory) override {
    if (isDirectory || std::strncmp(name, "records-", 8) != 0) return;
    const char* p = name + 8;
    if (*p < '1' || *p > '9') return;
    uint64_t n = 0;
    for (; *p >= '0' && *p <= '9'; ++p) {
      n = n * 10 + static_cast<uint64_t>(*p - '0');
      if (n > UINT32_MAX) return;
    }
    if (std::strcmp(p, ".log") != 0) return;
    generations.push_back(static_cast<uint32_t>(n));
  }
  std::vector<uint32_t> generations;
};

bool isZero(const RecordId& id) {
  for (uint8_t b : id) {
    if (b != 0) return false;
  }
  return true;
}

// Value of a fixed-size unsigned field of a checked entry; false if absent or
// of the wrong size.
bool fieldUint(const uint8_t* entry, uint32_t size, uint16_t tag, uint32_t width, uint32_t& out) {
  FieldReader reader(entry, size);
  FieldRef ref;
  bool found = false;
  while (reader.next(ref)) {
    if (ref.tag != tag || ref.length != width) continue;
    out = 0;
    for (uint32_t i = 0; i < width; ++i) out |= static_cast<uint32_t>(entry[ref.offset + i]) << (8 * i);
    found = true;
  }
  return found;
}

void addPath(std::string& list, const std::string& path) {
  if (list.find(path) != std::string::npos) return;
  if (!list.empty()) list += ';';
  list += path;
}

}  // namespace

struct Log::ScanResult {
  uint64_t fileSize = 0;  // real size on the card
  uint64_t goodEnd = 0;   // end of the last good entry
  uint32_t damaged = 0;
  CopyId headerOrigin = 0;
  uint16_t format = 0;
  bool haveHeader = false;
  bool complete = false;
  bool tornTail = false;
  bool readError = false;
};

Log::Log(FileSystem& fs, VersionClock& clock, RandomSource& random, std::string dir)
    : fs(fs), clock(clock), random(random), dir(std::move(dir)) {}

std::string Log::generationPath(uint32_t generation) const {
  char name[32];
  std::snprintf(name, sizeof(name), "/records-%lu.log", static_cast<unsigned long>(generation));
  return dir + name;
}

Log::OpenReport Log::open(RecordVisitor* visitor) {
  index.clear();
  copy = 0;
  liveGeneration = 0;
  liveSize = 0;
  isOpen = readOnly = failed = false;

  OpenReport report;
  if (!fs.makeDirs(dir.c_str())) return report;

  GenerationSink found;
  if (!fs.listDir(dir.c_str(), found)) return report;
  if (found.generations.empty()) {
    copy = newCopyId(random);
    if (!writeHeader(1)) return report;
    liveGeneration = 1;
    isOpen = true;
    report.status = OpenStatus::Created;
    return report;
  }

  // Load the newest complete generation and any newer ones (a compaction cut
  // short, or one whose marker is damaged). The latest version of each record
  // wins, so loading them all never loses an edit.
  std::sort(found.generations.rbegin(), found.generations.rend());
  std::vector<std::pair<uint32_t, ScanResult>> scanned;
  for (uint32_t generation : found.generations) {
    ScanResult result;
    if (!scanFile(generation, result, visitor)) {
      index.clear();  // the visitor may have seen part of the store
      return report;
    }
    scanned.emplace_back(generation, result);
    if (generation == 1 || result.complete) break;
  }
  const uint32_t live = scanned.back().first;
  const ScanResult& liveScan = scanned.back().second;

  for (const auto& s : scanned) {
    report.damagedRegions += s.second.damaged;
    if (s.second.format > kFormatVersion) readOnly = true;
  }
  report.tornTail = liveScan.tornTail;
  liveGeneration = live;
  liveSize = liveScan.fileSize;
  copy = liveScan.haveHeader ? liveScan.headerOrigin : 0;
  isOpen = true;

  if (readOnly) {
    report.status = OpenStatus::ReadOnlyNewer;
    return report;
  }
  report.status = OpenStatus::Ok;

  // Keep one copy of each damaged file, the first time its damage is found.
  bool liveCopied = false;
  for (const auto& s : scanned) {
    if (s.second.damaged == 0 || hasDamagedCopy(s.first)) continue;
    std::string copyPath;
    if (keepDamagedCopy(s.first, s.second.readError, copyPath)) {
      addPath(report.damagedCopies, copyPath);
      liveCopied = liveCopied || s.first == live;
    } else {
      failed = true;
    }
  }

  // Unread bytes after a read error might hold saved records: never trim them.
  if (liveScan.readError) failed = true;

  // Trim a torn or damaged end so the next save follows the last good entry.
  // A damaged end needs a copy from this open: an older one may predate it.
  if (!failed && liveScan.goodEnd < liveScan.fileSize) {
    std::string copyPath;
    const bool damagedEnd = !liveScan.tornTail && !liveCopied;
    if (damagedEnd && !keepDamagedCopy(live, false, copyPath)) {
      failed = true;
    } else if (fs.truncate(generationPath(live).c_str(), liveScan.goodEnd)) {
      liveSize = liveScan.goodEnd;
      if (damagedEnd) addPath(report.damagedCopies, copyPath);
    } else {
      failed = true;
    }
  }

  // A log left empty by a power cut while it was being created gets its
  // header again. A non-empty log without one refuses saves.
  if (!failed && !liveScan.haveHeader) {
    if (liveSize == 0) {
      copy = newCopyId(random);
      if (!writeHeader(live)) failed = true;
    } else {
      failed = true;
    }
  }

  report.savesRefused = failed;
  return report;
}

bool Log::writeHeader(uint32_t generation) {
  Entry header;
  header.type = kTypeLogHeader;
  header.origin = copy;
  header.version = clock.next();
  header.fields.push_back(Field{1, {static_cast<uint8_t>(kFormatVersion), static_cast<uint8_t>(kFormatVersion >> 8)}});
  header.fields.push_back(Field{2,
                                {static_cast<uint8_t>(generation), static_cast<uint8_t>(generation >> 8),
                                 static_cast<uint8_t>(generation >> 16), static_cast<uint8_t>(generation >> 24)}});
  std::vector<uint8_t> bytes;
  if (!encodeEntry(header, bytes)) return false;
  const std::string path = generationPath(generation);
  if (!fs.append(path.c_str(), bytes.data(), bytes.size())) {
    fs.truncate(path.c_str(), 0);
    return false;
  }
  liveSize = bytes.size();
  return true;
}

bool Log::scanFile(uint32_t generation, ScanResult& result, RecordVisitor* visitor) {
  const std::string path = generationPath(generation);
  if (!fs.fileSize(path.c_str(), result.fileSize)) return false;
  PsramBuffer window(kWindowSize);
  PsramBuffer chunk(kReadChunk);
  if (!window.ok() || !chunk.ok()) return false;
  index.reserve(index.size() + static_cast<size_t>(result.fileSize / kTypicalEntrySize));

  uint64_t end = result.fileSize;  // moves back to a read error
  uint64_t pos = 0;                // file offset of window[0]
  size_t have = 0;
  size_t i = 0;
  uint32_t crcBefore = 0;  // CRC32 of the file up to pos + i
  bool inDamage = false;
  bool regionTorn = false;  // starts at the last good end with an entry that runs past the end of the file
  uint64_t regionStart = 0;

  for (;;) {
    if (have - i < kEntryMaxSize && pos + have < end) {
      if (i > 0) {
        std::memmove(window.data(), window.data() + i, have - i);
        pos += i;
        have -= i;
        i = 0;
      }
      const uint64_t want = std::min<uint64_t>(window.size() - have, end - (pos + have));
      CopySink sink(window.data() + have, static_cast<size_t>(want));
      const bool readOk = fs.readRange(path.c_str(), pos + have, want, chunk.data(), chunk.size(), sink);
      have += sink.count;
      if (!readOk || sink.count < want) {
        result.readError = true;
        end = pos + have;
      }
    }
    if (i >= have) break;

    const uint8_t* p = window.data() + i;
    const size_t avail = have - i;
    const uint64_t offset = pos + i;
    EntryHeader header;
    const DecodeResult decoded = checkEntry(p, avail, header);
    if (decoded == DecodeResult::Ok) {
      inDamage = false;
      clock.observe(header.version);
      if (header.type == kTypeLogHeader && offset == 0) {
        uint32_t format = 0;
        if (fieldUint(p, header.size, 1, 2, format)) {
          result.haveHeader = true;
          result.format = static_cast<uint16_t>(format);
          result.headerOrigin = header.origin;
        }
      } else if (header.type == kTypeCompactionComplete) {
        uint32_t checksum = 0;
        if (fieldUint(p, header.size, 2, 4, checksum) && checksum == crcBefore) result.complete = true;
      } else if (header.type > 0x0F && indexEntry(header, generation, offset) && visitor != nullptr) {
        visitor->onRecord(*find(header.id), header.id, p);
      }
      crcBefore = crc32(p, header.size, crcBefore);
      i += header.size;
      result.goodEnd = offset + header.size;
      continue;
    }

    // Damage: skip to the next byte that could start an entry.
    if (!inDamage) {
      inDamage = true;
      regionStart = offset;
      regionTorn = offset == result.goodEnd && decoded == DecodeResult::Truncated && !result.readError;
      ++result.damaged;
    }
    const void* next = std::memchr(p + 1, kEntryMagic0, avail - 1);
    const size_t skip = next != nullptr ? static_cast<size_t>(static_cast<const uint8_t*>(next) - p) : avail;
    crcBefore = crc32(p, skip, crcBefore);
    i += skip;
  }

  // An entry cut off by the end of the file, right after the last good one,
  // is a save interrupted by power loss, not damage.
  if (inDamage && regionTorn && regionStart == result.goodEnd && !result.readError) {
    result.tornTail = true;
    --result.damaged;
  }
  if (result.readError) ++result.damaged;
  return true;
}

bool Log::indexEntry(const EntryHeader& header, uint32_t generation, uint64_t offset) {
  if (isZero(header.id)) return false;
  auto it = index.find(header.id);
  if (it != index.end()) {
    const LogSlot& old = it->second;
    const bool newer = header.version > old.version || (header.version == old.version && header.origin > old.origin);
    if (!newer) return false;
  }
  LogSlot& slot = index[header.id];
  slot.offset = offset;
  slot.version = header.version;
  slot.origin = header.origin;
  slot.generation = generation;
  slot.size = header.size;
  slot.type = header.type;
  slot.flags = header.flags;
  return true;
}

bool Log::hasDamagedCopy(uint32_t generation) {
  char name[32];
  std::snprintf(name, sizeof(name), "/damaged-%lu-1.log", static_cast<unsigned long>(generation));
  return fs.exists((dir + name).c_str());
}

// A partial copy is accepted only after a read error, where it holds all that
// can be read; any other failure removes it, so a later open tries again.
bool Log::keepDamagedCopy(uint32_t generation, bool allowPartial, std::string& copyPath) {
  PsramBuffer chunk(kReadChunk);
  if (!chunk.ok()) return false;
  const std::string source = generationPath(generation);
  for (unsigned k = 1; k < 1000; ++k) {
    char name[48];
    std::snprintf(name, sizeof(name), "/damaged-%lu-%u.log", static_cast<unsigned long>(generation), k);
    copyPath = dir + name;
    if (fs.exists(copyPath.c_str())) continue;
    if (fs.copyFile(source.c_str(), copyPath.c_str(), chunk.data(), chunk.size())) return true;
    if (allowPartial && fs.exists(copyPath.c_str())) return true;
    fs.remove(copyPath.c_str());
    return false;
  }
  return false;
}

bool Log::append(Entry& entry) {
  if (!writable()) return false;
  const CopyId oldOrigin = entry.origin;
  const uint64_t oldVersion = entry.version;
  entry.origin = copy;
  entry.version = clock.next();
  std::vector<uint8_t> bytes;
  const std::string path = generationPath(liveGeneration);
  if (!encodeEntry(entry, bytes) || !fs.append(path.c_str(), bytes.data(), bytes.size())) {
    if (!bytes.empty() && !fs.truncate(path.c_str(), liveSize)) failed = true;
    entry.origin = oldOrigin;
    entry.version = oldVersion;
    return false;
  }
  if (entry.type > 0x0F) {
    EntryHeader header;
    header.size = static_cast<uint32_t>(bytes.size());
    header.type = entry.type;
    header.flags = entry.flags;
    header.id = entry.id;
    header.origin = entry.origin;
    header.version = entry.version;
    indexEntry(header, liveGeneration, liveSize);
  }
  liveSize += bytes.size();
  return true;
}

bool Log::readEntry(const LogSlot& slot, Entry& out) {
  PsramBuffer bytes(slot.size);
  PsramBuffer chunk(std::min<size_t>(kReadChunk, slot.size));
  if (!bytes.ok() || !chunk.ok()) return false;
  CopySink sink(bytes.data(), bytes.size());
  const std::string path = generationPath(slot.generation);
  if (!fs.readRange(path.c_str(), slot.offset, slot.size, chunk.data(), chunk.size(), sink)) return false;
  if (sink.count != slot.size) return false;
  return decodeEntry(bytes.data(), bytes.size(), out) == DecodeResult::Ok;
}

const LogSlot* Log::find(const RecordId& id) const {
  auto it = index.find(id);
  return it == index.end() ? nullptr : &it->second;
}

}  // namespace pim
