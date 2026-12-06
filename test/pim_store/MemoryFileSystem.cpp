#include "MemoryFileSystem.h"

#include <algorithm>

bool MemoryFileSystem::parentExists(const std::string& path) const {
  const size_t slash = path.find_last_of('/');
  if (slash == std::string::npos) return false;
  return dirs.count(slash == 0 ? "/" : path.substr(0, slash)) > 0;
}

bool MemoryFileSystem::exists(const char* path) {
  if (powerOff) return false;
  return files.count(path) > 0 || dirs.count(path) > 0;
}

bool MemoryFileSystem::makeDirs(const char* path) {
  if (powerOff) return false;
  std::string p(path);
  if (files.count(p)) return false;
  for (size_t i = 1; i <= p.size(); ++i) {
    if (i == p.size() || p[i] == '/') {
      const std::string prefix = p.substr(0, i);
      if (files.count(prefix)) return false;
      dirs.insert(prefix);
    }
  }
  return true;
}

bool MemoryFileSystem::remove(const char* path) {
  if (powerOff) return false;
  return files.erase(path) > 0;
}

bool MemoryFileSystem::fileSize(const char* path, uint64_t& size) {
  if (powerOff) return false;
  auto it = files.find(path);
  if (it == files.end()) return false;
  size = it->second.size();
  return true;
}

bool MemoryFileSystem::append(const char* path, const uint8_t* data, size_t len) {
  if (powerOff || !parentExists(path) || dirs.count(path)) return false;
  std::vector<uint8_t>& file = files[path];
  size_t keep = len;
  if (cutArmed && bytesUntilCut < keep) keep = static_cast<size_t>(bytesUntilCut);
  if (failArmed && failKeepBytes < keep) keep = failKeepBytes;
  file.insert(file.end(), data, data + keep);
  if (cutArmed) {
    bytesUntilCut -= keep;
    if (bytesUntilCut == 0 && keep < len) powerOff = true;
  }
  if (failArmed) failArmed = false;
  return keep == len && !powerOff;
}

bool MemoryFileSystem::truncate(const char* path, uint64_t size) {
  if (powerOff) return false;
  auto it = files.find(path);
  if (it == files.end() || size > it->second.size()) return false;
  it->second.resize(static_cast<size_t>(size));
  return true;
}

bool MemoryFileSystem::readRange(const char* path, uint64_t offset, uint64_t length, uint8_t* buf, size_t bufLen,
                                 pim::ReadSink& sink) {
  if (powerOff || buf == nullptr || bufLen == 0) return false;
  auto it = files.find(path);
  if (it == files.end() || offset > it->second.size()) return false;
  const std::vector<uint8_t>& file = it->second;
  uint64_t pos = offset;
  const uint64_t end = std::min<uint64_t>(file.size(), offset + std::min<uint64_t>(length, file.size()));
  while (pos < end) {
    const size_t chunk = static_cast<size_t>(std::min<uint64_t>(bufLen, end - pos));
    std::copy(file.begin() + static_cast<std::ptrdiff_t>(pos), file.begin() + static_cast<std::ptrdiff_t>(pos + chunk),
              buf);
    pos += chunk;
    if (!sink.onData(buf, chunk)) break;
  }
  return true;
}

void MemoryFileSystem::cutPowerAfter(uint64_t bytes) {
  cutArmed = true;
  bytesUntilCut = bytes;
}

void MemoryFileSystem::failNextAppendAfter(size_t bytes) {
  failArmed = true;
  failKeepBytes = bytes;
}

void MemoryFileSystem::restorePower() {
  cutArmed = false;
  powerOff = false;
}
