#include "PimDevice.h"

#include <TrustedTime.h>
#include <esp_random.h>
#include <sys/time.h>

namespace pim {

void EspRandomSource::fill(uint8_t* buf, size_t len) { esp_fill_random(buf, len); }

int64_t TrustedWallClock::nowMs() {
  const int64_t floorSec = trustedtime::trustedNow();
  if (floorSec == 0) return 0;
  timeval tv{};
  gettimeofday(&tv, nullptr);
  const int64_t ms = static_cast<int64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
  return ms > floorSec * 1000 ? ms : floorSec * 1000;
}

}  // namespace pim
