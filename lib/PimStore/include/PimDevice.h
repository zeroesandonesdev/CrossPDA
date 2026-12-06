#pragma once

#include "PimIds.h"

namespace pim {

// Device only (implemented in src/device/).

// The ESP32 hardware random generator (design D8).
class EspRandomSource final : public RandomSource {
 public:
  void fill(uint8_t* buf, size_t len) override;
};

// System time, never below TrustedTime's floor; 0 while TrustedTime has no
// trusted time yet.
class TrustedWallClock final : public WallClock {
 public:
  int64_t nowMs() override;
};

}  // namespace pim
