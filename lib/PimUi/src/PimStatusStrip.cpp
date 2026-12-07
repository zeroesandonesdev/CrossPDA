#include "PimStatusStrip.h"

#include <PimRecurrence.h>

namespace pim::ui {

uint32_t statusStripKey(uint32_t date, uint32_t seconds, uint8_t marks) {
  // Minutes since 1 January 2000 fit in 26 bits until 2127; the marks take 5.
  const uint32_t mask = (1u << kStatusMarkCount) - 1;
  if (date == 0) return 1u << 31 | (marks & mask);
  const int32_t day = dayNumber(date) - dayNumber(20000101);
  const uint32_t minute = static_cast<uint32_t>(day < 0 ? 0 : day) * 1440 + seconds / 60 % 1440;
  return (minute & ((1u << 26) - 1)) << kStatusMarkCount | (marks & mask);
}

bool sameStripDay(uint32_t a, uint32_t b) {
  const bool clockA = !(a >> 31);
  const bool clockB = !(b >> 31);
  if (clockA != clockB) return false;
  return !clockA || (a >> kStatusMarkCount) / 1440 == (b >> kStatusMarkCount) / 1440;
}

}  // namespace pim::ui
