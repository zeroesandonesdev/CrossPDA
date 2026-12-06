#include <cstdlib>

#include "PimMemory.h"

namespace pim {

// Tests can make the next checked allocation fail.
bool hostFailNextTryAlloc = false;

void* psramTryAlloc(size_t bytes) {
  if (hostFailNextTryAlloc) {
    hostFailNextTryAlloc = false;
    return nullptr;
  }
  return std::malloc(bytes == 0 ? 1 : bytes);
}

void psramFree(void* p) { std::free(p); }

void* psramAlloc(size_t bytes) {
  void* p = std::malloc(bytes == 0 ? 1 : bytes);
  if (p == nullptr) std::abort();
  return p;
}

}  // namespace pim
