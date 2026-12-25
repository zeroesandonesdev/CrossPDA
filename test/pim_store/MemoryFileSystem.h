#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "PimFileSystem.h"

// In-memory FileSystem for host tests. Two failure modes:
// - cutPowerAfter(n): only the next n appended bytes reach the "card"; the
//   append that crosses the limit keeps its prefix and fails, and every later
//   call fails until restorePower().
// - failNextAppendAfter(n): the next append keeps n bytes and fails, but the
//   card keeps working (card full, write error).
// Not modelled: damage to earlier bytes in the last SD sector, a torn FAT,
// or a torn truncate or remove.
class MemoryFileSystem final : public pim::FileSystem {
 public:
  bool exists(const char* path) override;
  bool makeDirs(const char* path) override;
  bool remove(const char* path) override;
  bool fileSize(const char* path, uint64_t& size) override;
  bool listDir(const char* path, pim::DirSink& sink) override;
  bool append(const char* path, const uint8_t* data, size_t len) override;
  bool copyFile(const char* from, const char* to, uint8_t* buf, size_t bufLen) override;
  bool truncate(const char* path, uint64_t size) override;
  bool readRange(const char* path, uint64_t offset, uint64_t length, uint8_t* buf, size_t bufLen,
                 pim::ReadSink& sink) override;

  void cutPowerAfter(uint64_t bytes);
  void restorePower();
  bool powerIsOff() const { return powerOff; }
  void failNextAppendAfter(size_t bytes);
  // The next append writes everything but still reports failure.
  void misreportNextAppend() { misreportArmed = true; }
  // The next remove fails, with the power on.
  void failNextRemove() { removeFailArmed = true; }
  // The next copyFile writes `bytes` and then fails, with the power on.
  void failNextCopyAfter(size_t bytes) {
    copyFailArmed = true;
    copyKeepBytes = bytes;
  }
  // Every append to `path` fails, writing nothing ("" for none).
  void failAppendsTo(const std::string& path) { failAppendPath = path; }
  // fileSize() of `path` fails (a card error).
  void failFileSizeOf(const std::string& path) { failSizePath = path; }
  // Called at the start of every readRange, to change a file between reads.
  std::function<void(const std::string& path, uint64_t offset)> beforeRead;
  // Reads of `path` fail at and after byte `offset` (a bad sector).
  void failReadsAt(const std::string& path, uint64_t offset) {
    badPath = path;
    badOffset = offset;
  }

  // Stored bytes of an existing file; throws std::out_of_range if missing.
  const std::vector<uint8_t>& contents(const std::string& path) const { return files.at(path); }
  // For tests that damage a file; throws std::out_of_range if it is missing.
  std::vector<uint8_t>& mutableContents(const std::string& path) { return files.at(path); }
  std::vector<std::string> fileNames() const {
    std::vector<std::string> names;
    for (const auto& f : files) names.push_back(f.first);
    return names;
  }
  // For tests that plant a file; the parent directory must exist.
  void putFile(const std::string& path, std::vector<uint8_t> bytes) { files[path] = std::move(bytes); }

 private:
  bool parentExists(const std::string& path) const;

  std::map<std::string, std::vector<uint8_t>> files;
  std::set<std::string> dirs{"/"};
  bool cutArmed = false;
  uint64_t bytesUntilCut = 0;
  bool powerOff = false;
  bool failArmed = false;
  bool misreportArmed = false;
  bool removeFailArmed = false;
  bool copyFailArmed = false;
  size_t copyKeepBytes = 0;
  std::string badPath;
  std::string failAppendPath;
  std::string failSizePath;
  uint64_t badOffset = 0;
  size_t failKeepBytes = 0;
};
