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
  if (removeFailArmed) {
    removeFailArmed = false;
    return false;
  }
  return files.erase(path) > 0;
}

bool MemoryFileSystem::fileSize(const char* path, uint64_t& size) {
  if (powerOff || failSizePath == path) return false;
  auto it = files.find(path);
  if (it == files.end()) return false;
  size = it->second.size();
  return true;
}

bool MemoryFileSystem::listDir(const char* path, pim::DirSink& sink) {
  if (powerOff || !dirs.count(path)) return false;
  const std::string prefix = std::string(path) == "/" ? "/" : std::string(path) + "/";
  auto childName = [&](const std::string& full, std::string& name) {
    if (full.size() <= prefix.size() || full.compare(0, prefix.size(), prefix) != 0) return false;
    name = full.substr(prefix.size());
    return name.find('/') == std::string::npos;
  };
  std::string name;
  for (const auto& file : files) {
    if (childName(file.first, name)) sink.onEntry(name.c_str(), false);
  }
  for (const std::string& dir : dirs) {
    if (childName(dir, name)) sink.onEntry(name.c_str(), true);
  }
  return true;
}

bool MemoryFileSystem::append(const char* path, const uint8_t* data, size_t len) {
  if (powerOff || !parentExists(path) || dirs.count(path) || failAppendPath == path) return false;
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
  if (misreportArmed) {
    misreportArmed = false;
    return false;
  }
  return keep == len && !powerOff;
}

bool MemoryFileSystem::copyFile(const char* from, const char* to, uint8_t* buf, size_t bufLen) {
  if (powerOff || buf == nullptr || bufLen == 0 || files.count(to) || !parentExists(to)) return false;
  auto it = files.find(from);
  if (it == files.end()) return false;
  std::vector<uint8_t> data = it->second;
  bool ok = true;
  if (badPath == from && badOffset < data.size()) {
    data.resize(static_cast<size_t>(badOffset));
    ok = false;
  }
  if (copyFailArmed) {
    copyFailArmed = false;
    if (copyKeepBytes < data.size()) {
      data.resize(copyKeepBytes);
      ok = false;
    }
  }
  files[to] = std::move(data);
  return ok;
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
  if (beforeRead) beforeRead(path, offset);
  auto it = files.find(path);
  if (it == files.end() || offset > it->second.size()) return false;
  const std::vector<uint8_t>& file = it->second;
  uint64_t pos = offset;
  const uint64_t end = std::min<uint64_t>(file.size(), offset + std::min<uint64_t>(length, file.size()));
  while (pos < end) {
    if (badPath == path && pos >= badOffset) return false;
    uint64_t chunkEnd = std::min<uint64_t>(pos + bufLen, end);
    if (badPath == path && badOffset > pos && badOffset < chunkEnd) chunkEnd = badOffset;
    const size_t chunk = static_cast<size_t>(chunkEnd - pos);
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
