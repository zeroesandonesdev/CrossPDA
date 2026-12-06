#pragma once

#include <cstddef>
#include <cstdint>

namespace pim {

// Receives file data in chunks; return false to stop reading early.
class ReadSink {
 public:
  virtual bool onData(const uint8_t* data, size_t len) = 0;

 protected:
  ~ReadSink() = default;
};

// All store file access goes through this (design D10), so tests can use a
// fake card. Paths are absolute, e.g. "/CrossPDA/records-1.log". There is no
// rename: on FAT it is not atomic, so the store never relies on it (D2).
// One writer per file: concurrent appends to the same path can lose data.
class FileSystem {
 public:
  virtual ~FileSystem() = default;

  // True for an existing file or directory.
  virtual bool exists(const char* path) = 0;
  // Creates a directory and any missing parents. True if it already exists as
  // a directory; false if the path is a file.
  virtual bool makeDirs(const char* path) = 0;
  // Removes a file.
  virtual bool remove(const char* path) = 0;
  virtual bool fileSize(const char* path, uint64_t& size) = 0;

  // Appends `len` bytes, creating the file if needed. True only once the bytes
  // and the new size are synced to the card. On false, any prefix of the bytes
  // may have been kept (power cut, card full); truncate() back to the old size.
  virtual bool append(const char* path, const uint8_t* data, size_t len) = 0;
  // Shrinks an existing file to `size` bytes and syncs. Fails if `size` is
  // larger than the file.
  virtual bool truncate(const char* path, uint64_t size) = 0;

  // Streams up to `length` bytes from `offset` (stopping at end of file) to
  // `sink`, in chunks of at most `bufLen` using the caller's `buf`; a multiple
  // of 512 reads whole SD sectors. Returns false if the file can't be opened,
  // `offset` is past its end, or a read fails (`sink` may already have data).
  // Stopping early through `sink` returns true.
  virtual bool readRange(const char* path, uint64_t offset, uint64_t length, uint8_t* buf, size_t bufLen,
                         ReadSink& sink) = 0;
};

}  // namespace pim
