#pragma once

#include <cstdint>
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
  bool append(const char* path, const uint8_t* data, size_t len) override;
  bool truncate(const char* path, uint64_t size) override;
  bool readRange(const char* path, uint64_t offset, uint64_t length, uint8_t* buf, size_t bufLen,
                 pim::ReadSink& sink) override;

  void cutPowerAfter(uint64_t bytes);
  void restorePower();
  bool powerIsOff() const { return powerOff; }
  void failNextAppendAfter(size_t bytes);

  // Stored bytes of an existing file; throws std::out_of_range if missing.
  const std::vector<uint8_t>& contents(const std::string& path) const { return files.at(path); }

 private:
  bool parentExists(const std::string& path) const;

  std::map<std::string, std::vector<uint8_t>> files;
  std::set<std::string> dirs{"/"};
  bool cutArmed = false;
  uint64_t bytesUntilCut = 0;
  bool powerOff = false;
  bool failArmed = false;
  size_t failKeepBytes = 0;
};
