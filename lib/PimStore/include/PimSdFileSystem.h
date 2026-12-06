#pragma once

#include "PimFileSystem.h"

namespace pim {

// Device only (implemented in src/device/): FileSystem on the SD card through
// CrossPoint's Storage. Opens a file per call and holds none between calls, so
// it stays valid across sleep and USB Drive mode (calls just fail meanwhile).
class SdFileSystem final : public FileSystem {
 public:
  bool exists(const char* path) override;
  bool makeDirs(const char* path) override;
  bool remove(const char* path) override;
  bool fileSize(const char* path, uint64_t& size) override;
  bool listDir(const char* path, DirSink& sink) override;
  bool append(const char* path, const uint8_t* data, size_t len) override;
  bool copyFile(const char* from, const char* to, uint8_t* buf, size_t bufLen) override;
  bool truncate(const char* path, uint64_t size) override;
  bool readRange(const char* path, uint64_t offset, uint64_t length, uint8_t* buf, size_t bufLen,
                 ReadSink& sink) override;
};

}  // namespace pim
