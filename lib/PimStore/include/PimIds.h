#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "PimEntry.h"

namespace pim {

// What the store needs from the device; host tests supply fakes.
class RandomSource {
 public:
  virtual ~RandomSource() = default;
  virtual void fill(uint8_t* buf, size_t len) = 0;
};

class WallClock {
 public:
  virtual ~WallClock() = default;
  // Milliseconds since 1970 UTC, or 0 while the time is not known.
  virtual int64_t nowMs() = 0;
};

// Random IDs (docs/pim-record-format.md, "IDs, copy IDs and versions"). Never
// all zeros, which the format uses for "none".
RecordId newRecordId(RandomSource& random);
CopyId newCopyId(RandomSource& random);
// Copy IDs order as unsigned bytes in stored (little-endian) order, as the
// format's tie rule says, not as numbers.
inline bool originAbove(CopyId a, CopyId b) { return __builtin_bswap64(a) > __builtin_bswap64(b); }
// True if a version from `origin` wins over one held from `heldOrigin`.
inline bool wins(uint64_t version, CopyId origin, uint64_t heldVersion, CopyId heldOrigin) {
  return version > heldVersion || (version == heldVersion && originAbove(origin, heldOrigin));
}

// 32 lowercase hex characters plus a terminating zero.
using RecordIdText = std::array<char, 33>;
RecordIdText toHex(const RecordId& id);
// Accepts exactly 32 lowercase hex characters.
bool parseHex(const char* text, RecordId& out);

// Hybrid-clock versions (design D7): 48 bits of milliseconds, 16-bit counter.
// Each version is higher than every one issued or observed before.
class VersionClock {
 public:
  explicit VersionClock(WallClock& clock) : clock(clock) {}

  // Raises the floor to a version found in the log, so new ones sort after it.
  // Versions at the very top of the range (bad data) are ignored, so the
  // counter can never wrap round to 0.
  void observe(uint64_t version);
  uint64_t next();
  uint64_t last() const { return lastVersion; }

 private:
  WallClock& clock;
  uint64_t lastVersion = 0;
};

}  // namespace pim
