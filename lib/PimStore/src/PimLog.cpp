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
// Compaction appends in large batches: each append syncs, and only the final
// sync matters, since the marker is what makes a generation valid.
constexpr size_t kWriteBatch = 256 * 1024;
constexpr uint64_t kCompactMinDeadBytes = 1024 * 1024;

void putLe(std::vector<uint8_t>& out, uint32_t v, int bytes) {
  for (int i = 0; i < bytes; ++i) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

Field uintField(uint16_t tag, uint32_t v, int bytes) {
  Field f;
  f.tag = tag;
  putLe(f.value, v, bytes);
  return f;
}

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

// Collects N from each records-<N>.log.
struct GenerationSink final : DirSink {
  void onEntry(const char* name, bool isDirectory) override {
    uint32_t n = 0;
    if (!isDirectory && generationNumber(name, "records-", n)) generations.push_back(n);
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

bool generationNumber(const char* name, const char* prefix, uint32_t& out) {
  const size_t len = std::strlen(prefix);
  if (std::strncmp(name, prefix, len) != 0) return false;
  const char* p = name + len;
  if (*p < '1' || *p > '9') return false;
  uint64_t n = 0;
  for (; *p >= '0' && *p <= '9'; ++p) {
    n = n * 10 + static_cast<uint64_t>(*p - '0');
    if (n > UINT32_MAX) return false;
  }
  if (std::strcmp(p, ".log") != 0) return false;
  out = static_cast<uint32_t>(n);
  return true;
}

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
  // Every byte read and good, ending in a "compaction complete" entry.
  bool whole() const {
    return haveHeader && complete && damaged == 0 && !tornTail && !readError && goodEnd == fileSize;
  }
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
  totalBytes = 0;
  recordBytes = 0;
  isOpen = readOnly = failed = false;

  OpenReport report;
  if (!fs.makeDirs(dir.c_str())) return report;

  GenerationSink found;
  if (!fs.listDir(dir.c_str(), found)) return report;
  finishPendingRestore(found.generations);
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
    for (const auto& s : scanned) totalBytes += s.second.fileSize;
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

  for (const auto& s : scanned) totalBytes += s.first == live ? liveSize : s.second.fileSize;
  report.savesRefused = failed;
  return report;
}

bool Log::encodeHeader(uint32_t generation, std::vector<uint8_t>& bytes) {
  Entry header;
  header.type = kTypeLogHeader;
  header.origin = copy;
  header.version = clock.next();
  header.fields.push_back(uintField(1, kFormatVersion, 2));
  header.fields.push_back(uintField(2, generation, 4));
  return encodeEntry(header, bytes);
}

bool Log::writeHeader(uint32_t generation) {
  std::vector<uint8_t> bytes;
  if (!encodeHeader(generation, bytes)) return false;
  const std::string path = generationPath(generation);
  if (!fs.append(path.c_str(), bytes.data(), bytes.size())) {
    fs.truncate(path.c_str(), 0);
    return false;
  }
  liveSize = bytes.size();
  totalBytes = liveSize;
  return true;
}

bool Log::scanFile(uint32_t generation, ScanResult& result, RecordVisitor* visitor) {
  return scanPath(generationPath(generation), generation, result, visitor);
}

bool Log::scanPath(const std::string& path, uint32_t generation, ScanResult& result, RecordVisitor* visitor) {
  if (!fs.fileSize(path.c_str(), result.fileSize)) return false;
  PsramBuffer window(kWindowSize);
  PsramBuffer chunk(kReadChunk);
  if (!window.ok() || !chunk.ok()) return false;
  if (generation != 0) index.reserve(index.size() + static_cast<size_t>(result.fileSize / kTypicalEntrySize));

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
      } else if (header.type > 0x0F && generation == 0) {
        if (visitor != nullptr) {
          LogSlot slot;
          slot.version = header.version;
          slot.origin = header.origin;
          slot.size = header.size;
          slot.type = header.type;
          slot.flags = header.flags;
          visitor->onRecord(slot, header.id, p);
        }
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
    if (!wins(header.version, header.origin, old.version, old.origin)) return false;
    recordBytes -= old.size;
  }
  recordBytes += header.size;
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

bool Log::writeRaw(const uint8_t* data, size_t len) {
  const std::string path = generationPath(liveGeneration);
  if (fs.append(path.c_str(), data, len)) return true;
  if (!fs.truncate(path.c_str(), liveSize)) failed = true;
  return false;
}

bool Log::appendBytes(const uint8_t* data, size_t len, const bool checked) {
  if (!writable() || len == 0) return false;
  EntryHeader header;
  for (size_t pos = 0; pos < len; pos += header.size) {
    if (checked) {
      peekHeader(data + pos, header);
    } else if (checkEntry(data + pos, len - pos, header) != DecodeResult::Ok || header.type <= 0x0F) {
      return false;
    }
    clock.observe(header.version);
  }
  if (!writeRaw(data, len)) return false;
  for (size_t pos = 0; pos < len; pos += header.size) {
    peekHeader(data + pos, header);
    indexEntry(header, liveGeneration, liveSize + pos);
  }
  liveSize += len;
  totalBytes += len;
  return true;
}

bool Log::append(Entry& entry, uint64_t version) {
  if (!writable()) return false;
  const CopyId oldOrigin = entry.origin;
  const uint64_t oldVersion = entry.version;
  entry.origin = copy;
  entry.version = version != 0 ? version : clock.next();
  std::vector<uint8_t> bytes;
  if (!encodeEntry(entry, bytes) || !writeRaw(bytes.data(), bytes.size())) {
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
  totalBytes += bytes.size();
  return true;
}

bool Log::shouldCompact() const {
  const uint64_t dead = totalBytes > recordBytes ? totalBytes - recordBytes : 0;
  return writable() && dead > kCompactMinDeadBytes && dead * 2 > totalBytes;
}

bool Log::nextGeneration(uint32_t& next) {
  GenerationSink found;
  if (!fs.listDir(dir.c_str(), found)) return false;
  uint32_t highest = liveGeneration;
  for (uint32_t g : found.generations) highest = std::max(highest, g);
  if (highest == UINT32_MAX) return false;
  next = highest + 1;  // numbers are never reused (D2)
  return !fs.exists(generationPath(next).c_str());
}

bool Log::writeSnapshot(const std::string& path, uint32_t headerGeneration, Move* order, uint64_t& written,
                        const PVector<RecordId>* drop, size_t& count) {
  // Copy records in file order, reading spans of up to 1 MiB at a time.
  PsramBuffer span(kEntryMaxSize);
  PsramBuffer chunk(kReadChunk);
  PsramBuffer batch(kWriteBatch);
  if (!span.ok() || !chunk.ok() || !batch.ok()) return false;
  size_t filled = 0;
  for (auto& entry : index) {
    if (drop == nullptr || !std::binary_search(drop->begin(), drop->end(), entry.first)) {
      order[filled++] = Move{&entry.second, 0, 0};
    }
  }
  const size_t n = filled;
  count = n;
  std::sort(order, order + n, [](const Move& a, const Move& b) {
    return a.slot->generation != b.slot->generation ? a.slot->generation < b.slot->generation
                                                    : a.slot->offset < b.slot->offset;
  });

  bool ok = true;
  written = 0;
  uint32_t crc = 0;
  size_t batchFill = 0;
  auto flush = [&]() {
    if (batchFill > 0) ok = ok && fs.append(path.c_str(), batch.data(), batchFill);
    batchFill = 0;
  };
  auto emit = [&](const uint8_t* data, size_t len) {
    crc = crc32(data, len, crc);
    written += len;
    if (batchFill + len > batch.size()) flush();
    if (len > batch.size()) {
      ok = ok && fs.append(path.c_str(), data, len);
    } else {
      std::memcpy(batch.data() + batchFill, data, len);
      batchFill += len;
    }
  };

  std::vector<uint8_t> meta;
  ok = encodeHeader(headerGeneration, meta);
  if (ok) emit(meta.data(), meta.size());
  for (size_t k = 0; ok && k < n;) {
    const uint32_t generation = order[k].slot->generation;
    const uint64_t start = order[k].slot->offset;
    uint64_t end = start;
    size_t j = k;
    while (j < n && order[j].slot->generation == generation &&
           order[j].slot->offset + order[j].slot->size - start <= span.size()) {
      end = std::max<uint64_t>(end, order[j].slot->offset + order[j].slot->size);
      ++j;
    }
    const std::string source = generationPath(generation);
    CopySink sink(span.data(), static_cast<size_t>(end - start));
    if (!fs.readRange(source.c_str(), start, end - start, chunk.data(), chunk.size(), sink) ||
        sink.count != end - start) {
      ok = false;
      break;
    }
    for (; k < j; ++k) {
      order[k].offsetLow = static_cast<uint32_t>(written);
      order[k].offsetHigh = static_cast<uint32_t>(written >> 32);
      emit(span.data() + (order[k].slot->offset - start), order[k].slot->size);
    }
  }

  if (ok) {
    Entry marker;
    marker.type = kTypeCompactionComplete;
    marker.origin = copy;
    marker.version = clock.next();
    marker.fields.push_back(uintField(1, static_cast<uint32_t>(n), 4));
    marker.fields.push_back(uintField(2, crc, 4));
    meta.clear();
    ok = encodeEntry(marker, meta);
    if (ok) emit(meta.data(), meta.size());
    flush();
  }
  return ok;
}

bool Log::compact(const PVector<RecordId>* drop, const bool newIdentity) {
  if (!writable()) return false;
  uint32_t next = 0;
  if (!nextGeneration(next)) return false;
  const std::string path = generationPath(next);
  PVector<RecordId> sorted;
  if (drop != nullptr) {
    sorted = *drop;
    std::sort(sorted.begin(), sorted.end());
  }
  PsramBuffer orderBuf(std::max<size_t>(1, index.size()) * sizeof(Move));
  if (!orderBuf.ok()) return false;
  Move* order = reinterpret_cast<Move*>(orderBuf.data());
  uint64_t written = 0;
  size_t count = 0;
  const CopyId oldCopy = copy;
  if (newIdentity) copy = newCopyId(random);
  if (!writeSnapshot(path, next, order, written, drop != nullptr ? &sorted : nullptr, count)) {
    copy = oldCopy;
    // The marker may have reached the card even though the write reported an
    // error. A complete-looking file would hide later saves at the next open,
    // so remove it, or at least empty it; failing both, refuse saves.
    if (fs.exists(path.c_str()) && !fs.remove(path.c_str()) && !fs.truncate(path.c_str(), 0)) failed = true;
    return false;
  }

  const uint32_t replaced = liveGeneration;
  for (size_t k = 0; k < count; ++k) {
    order[k].slot->generation = next;
    order[k].slot->offset = (static_cast<uint64_t>(order[k].offsetHigh) << 32) | order[k].offsetLow;
  }
  for (const RecordId& id : sorted) {
    auto it = index.find(id);
    if (it == index.end()) continue;
    recordBytes -= it->second.size;
    index.erase(it);
  }
  liveGeneration = next;
  liveSize = written;
  totalBytes = written;
  removeOldGenerations(next, replaced);
  return true;
}

bool Log::writeBackup(const std::string& path) {
  if (!isOpen || readOnly || fs.exists(path.c_str())) return false;
  PsramBuffer orderBuf(std::max<size_t>(1, index.size()) * sizeof(Move));
  if (!orderBuf.ok()) return false;
  uint64_t written = 0;
  size_t count = 0;
  // A backup's header says generation 0 (docs/pim-record-format.md).
  if (writeSnapshot(path, 0, reinterpret_cast<Move*>(orderBuf.data()), written, nullptr, count)) return true;
  fs.remove(path.c_str());
  return false;
}

bool Log::endsWithMarker(const std::string& path) {
  // A marker's size doesn't depend on its values, so encode one to learn it.
  Entry marker;
  marker.type = kTypeCompactionComplete;
  marker.fields.push_back(uintField(1, 0, 4));
  marker.fields.push_back(uintField(2, 0, 4));
  std::vector<uint8_t> bytes;
  uint64_t size = 0;
  if (!encodeEntry(marker, bytes) || !fs.fileSize(path.c_str(), size) || size < bytes.size()) return false;
  std::vector<uint8_t> chunk(bytes.size());
  CopySink sink(bytes.data(), bytes.size());
  if (!fs.readRange(path.c_str(), size - bytes.size(), bytes.size(), chunk.data(), chunk.size(), sink) ||
      sink.count != bytes.size()) {
    return false;
  }
  EntryHeader header;
  return checkEntry(bytes.data(), bytes.size(), header) == DecodeResult::Ok && header.type == kTypeCompactionComplete &&
         header.size == bytes.size();
}

bool Log::isCompleteSnapshot(const std::string& path) {
  ScanResult result;
  return scanPath(path, 0, result, nullptr) && result.whole();
}

bool Log::forEachRecord(const std::string& path, RecordVisitor& visitor) {
  ScanResult result;
  return scanPath(path, 0, result, &visitor) && result.whole();
}

// A restore copy that a power cut left partial must not be merged with the
// store as a "newer incomplete generation": drop it before loading. A marker
// shorter than 4 bytes was cut before the copy began, so it names nothing.
void Log::finishPendingRestore(std::vector<uint32_t>& generations) {
  const std::string pending = pendingPath();
  if (!fs.exists(pending.c_str())) return;
  uint8_t bytes[4] = {};
  CopySink sink(bytes, sizeof(bytes));
  uint64_t size = 0;
  uint32_t target = 0;
  if (fs.fileSize(pending.c_str(), size) && size == sizeof(bytes) &&
      fs.readRange(pending.c_str(), 0, sizeof(bytes), bytes, sizeof(bytes), sink) && sink.count == sizeof(bytes)) {
    target = bytes[0] | bytes[1] << 8 | bytes[2] << 16 | static_cast<uint32_t>(bytes[3]) << 24;
  }
  auto it = std::find(generations.begin(), generations.end(), target);
  if (target != 0 && it != generations.end()) {
    // Only a complete copy ends with the backup's marker. Saves after the
    // restore may follow it (and may be torn), so don't ask for more.
    ScanResult result;
    if (!scanPath(generationPath(target), 0, result, nullptr) || result.readError) {
      // Can't tell: load neither and refuse saves, so nothing is lost; retry.
      generations.erase(it);
      failed = true;
      return;
    }
    if (!result.haveHeader || !result.complete) {
      generations.erase(it);                                   // never load it, even if the delete fails
      if (!fs.remove(generationPath(target).c_str())) return;  // keep the marker; retry at the next open
    }
  }
  fs.remove(pending.c_str());
}

// Other generations are redundant once the new one is complete. Damaged ones
// were copied by the open that found the damage (or saves were refused). A
// failed delete leaves a file the next open ignores or reloads harmlessly.
bool Log::removeOldGenerations(uint32_t keepA, uint32_t keepB) {
  GenerationSink found;
  if (!fs.listDir(dir.c_str(), found)) return false;
  bool ok = true;
  for (uint32_t g : found.generations) {
    if (g == keepA || g == keepB) continue;
    ok = fs.remove(generationPath(g).c_str()) && ok;
  }
  return ok;
}

bool Log::readRaw(const LogSlot& slot, uint8_t* dest) {
  PsramBuffer chunk(std::min<size_t>(kReadChunk, slot.size));
  if (!chunk.ok()) return false;
  CopySink sink(dest, slot.size);
  const std::string path = generationPath(slot.generation);
  if (!fs.readRange(path.c_str(), slot.offset, slot.size, chunk.data(), chunk.size(), sink)) return false;
  EntryHeader header;
  return sink.count == slot.size && checkEntry(dest, slot.size, header) == DecodeResult::Ok;
}

bool Log::readEntry(const LogSlot& slot, Entry& out) {
  PsramBuffer bytes(slot.size);
  if (!bytes.ok() || !readRaw(slot, bytes.data())) return false;
  return decodeEntry(bytes.data(), bytes.size(), out) == DecodeResult::Ok;
}

const LogSlot* Log::find(const RecordId& id) const {
  auto it = index.find(id);
  return it == index.end() ? nullptr : &it->second;
}

}  // namespace pim
