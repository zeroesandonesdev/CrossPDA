#include "PimMemory.h"

#include <HalMemory.h>
#include <Logging.h>

#include <cstdlib>

namespace pim {

void* psramTryAlloc(size_t bytes) { return HalMemory::allocatePsram(bytes == 0 ? 1 : bytes).release(); }

void psramFree(void* p) {
  if (p != nullptr) HalMemory::PsramDeleter{}(static_cast<uint8_t*>(p));
}

void* psramAlloc(size_t bytes) {
  void* p = psramTryAlloc(bytes);
  if (p == nullptr) {
    LOG_ERR("PIM", "Out of PSRAM allocating %u bytes", static_cast<unsigned>(bytes));
    abort();
  }
  return p;
}

}  // namespace pim
