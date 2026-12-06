#include "PimSdFileSystem.h"

#include <HalStorage.h>

namespace pim {

bool SdFileSystem::exists(const char* path) { return Storage.exists(path); }

bool SdFileSystem::makeDirs(const char* path) {
  if (Storage.exists(path)) {
    HalFile entry = Storage.open(path, O_RDONLY);
    return entry && entry.isDirectory();
  }
  return Storage.mkdir(path, true);
}

bool SdFileSystem::remove(const char* path) { return Storage.remove(path); }

bool SdFileSystem::fileSize(const char* path, uint64_t& size) {
  HalFile file = Storage.open(path, O_RDONLY);
  if (!file) return false;
  size = file.fileSize64();
  return true;
}

bool SdFileSystem::listDir(const char* path, DirSink& sink) {
  HalFile dir = Storage.open(path, O_RDONLY);
  if (!dir || !dir.isDirectory()) return false;
  char name[64];  // store names are much shorter
  for (HalFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    const size_t length = entry.getName(name, sizeof(name));
    if (length == 0 || length >= sizeof(name)) continue;  // longer names are never store files
    sink.onEntry(name, entry.isDirectory());
  }
  return true;
}

// close() syncs the data, FAT and directory entry, and reports any failure.
bool SdFileSystem::append(const char* path, const uint8_t* data, size_t len) {
  HalFile file = Storage.open(path, O_WRONLY | O_CREAT | O_APPEND);
  if (!file) return false;
  if (len > 0 && file.write(data, len) != len) return false;
  return file.close();
}

bool SdFileSystem::copyFile(const char* from, const char* to, uint8_t* buf, size_t bufLen) {
  if (buf == nullptr || bufLen == 0 || Storage.exists(to)) return false;
  HalFile in = Storage.open(from, O_RDONLY);
  if (!in) return false;
  HalFile out = Storage.open(to, O_WRONLY | O_CREAT | O_EXCL);
  if (!out) return false;
  bool ok = true;
  for (;;) {
    const int got = in.read(buf, bufLen);
    if (got < 0) ok = false;
    if (got <= 0) break;
    if (out.write(buf, static_cast<size_t>(got)) != static_cast<size_t>(got)) {
      ok = false;
      break;
    }
  }
  return out.close() && ok;  // on false the caller removes the partial copy
}

bool SdFileSystem::truncate(const char* path, uint64_t size) {
  HalFile file = Storage.open(path, O_RDWR);
  if (!file || size > file.fileSize64()) return false;
  if (!file.truncate(size)) return false;
  return file.close();
}

bool SdFileSystem::readRange(const char* path, uint64_t offset, uint64_t length, uint8_t* buf, size_t bufLen,
                             ReadSink& sink) {
  if (buf == nullptr || bufLen == 0) return false;
  HalFile file = Storage.open(path, O_RDONLY);
  if (!file) return false;
  if (offset > file.fileSize64() || !file.seek64(offset)) return false;
  while (length > 0) {
    const size_t want = length < bufLen ? static_cast<size_t>(length) : bufLen;
    const int got = file.read(buf, want);
    if (got < 0) return false;
    if (got == 0) break;
    length -= static_cast<uint64_t>(got);
    if (!sink.onData(buf, static_cast<size_t>(got))) break;
  }
  return true;
}

}  // namespace pim
