#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pim {

// Store memory comes from PSRAM: on the X4 Pro, plain malloc of under 4 KB
// would use scarce internal RAM. Implemented in src/device/ for the firmware
// and by the host tests.

// Returns null when PSRAM is short. Use for every large or one-off buffer.
void* psramTryAlloc(size_t bytes);
void psramFree(void* p);
// For container nodes only, which have no way to report failure with
// exceptions off: aborts when PSRAM is exhausted.
void* psramAlloc(size_t bytes);

// A PSRAM buffer that may fail to allocate; check ok() before use.
class PsramBuffer {
 public:
  explicit PsramBuffer(size_t size) : bytes(static_cast<uint8_t*>(psramTryAlloc(size))), length(size) {}
  ~PsramBuffer() { psramFree(bytes); }
  PsramBuffer(const PsramBuffer&) = delete;
  PsramBuffer& operator=(const PsramBuffer&) = delete;

  bool ok() const { return bytes != nullptr; }
  uint8_t* data() { return bytes; }
  size_t size() const { return length; }

 private:
  uint8_t* bytes;
  size_t length;
};

template <typename T>
struct PsramAllocator {
  using value_type = T;
  PsramAllocator() = default;
  template <typename U>
  PsramAllocator(const PsramAllocator<U>&) {}
  T* allocate(size_t n) { return static_cast<T*>(psramAlloc(n * sizeof(T))); }
  void deallocate(T* p, size_t) { psramFree(p); }
  template <typename U>
  bool operator==(const PsramAllocator<U>&) const {
    return true;
  }
  template <typename U>
  bool operator!=(const PsramAllocator<U>&) const {
    return false;
  }
};

}  // namespace pim
