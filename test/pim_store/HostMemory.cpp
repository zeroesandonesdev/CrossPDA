#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <mutex>

#include "PimMemory.h"

namespace pim {

// Tests can make the next checked allocation fail.
bool hostFailNextTryAlloc = false;
// Tests can give "PSRAM" a size: past it psramTryAlloc returns null and
// psramAlloc aborts, as on the device.
size_t hostPsramLimit = SIZE_MAX;
size_t hostPsramInUse = 0;

namespace {

// Sync tests use the store from two threads, as the device does.
std::mutex countLock;

// Each block starts with its size, so frees can be counted.
constexpr size_t kHeader = alignof(std::max_align_t) > sizeof(size_t) ? alignof(std::max_align_t) : sizeof(size_t);

void* allocate(size_t bytes) {
  const std::lock_guard<std::mutex> guard(countLock);
  if (bytes == 0) bytes = 1;
  if (bytes > hostPsramLimit - hostPsramInUse || hostPsramInUse > hostPsramLimit) return nullptr;
  auto* block = static_cast<unsigned char*>(std::malloc(bytes + kHeader));
  if (block == nullptr) return nullptr;
  *reinterpret_cast<size_t*>(block) = bytes;
  hostPsramInUse += bytes;
  return block + kHeader;
}

}  // namespace

void* psramTryAlloc(size_t bytes) {
  if (hostFailNextTryAlloc) {
    hostFailNextTryAlloc = false;
    return nullptr;
  }
  return allocate(bytes);
}

void psramFree(void* p) {
  if (p == nullptr) return;
  auto* block = static_cast<unsigned char*>(p) - kHeader;
  const std::lock_guard<std::mutex> guard(countLock);
  hostPsramInUse -= *reinterpret_cast<size_t*>(block);
  std::free(block);
}

void* psramAlloc(size_t bytes) {
  void* p = allocate(bytes);
  if (p == nullptr) std::abort();
  return p;
}

}  // namespace pim
