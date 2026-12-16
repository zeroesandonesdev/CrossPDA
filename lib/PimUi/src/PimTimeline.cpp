#include "PimTimeline.h"

#include <PimRecurrence.h>

namespace pim::ui {

namespace {

constexpr int64_t kMinuteMs = 60LL * 1000;
constexpr int64_t kDayMs = 24 * 60 * kMinuteMs;

int64_t floorDiv(int64_t a, int64_t b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0)) ? 1 : 0); }

}  // namespace

void FixedOffsetTime::split(int64_t ms, uint32_t& date, uint16_t& minute) const {
  const int64_t local = ms + offset * kMinuteMs;
  const int64_t day = floorDiv(local, kDayMs);
  date = dateFromDay(static_cast<int32_t>(day));
  minute = static_cast<uint16_t>((local - day * kDayMs) / kMinuteMs);
}

int64_t FixedOffsetTime::join(uint32_t date, uint16_t minute) const {
  return static_cast<int64_t>(dayNumber(date)) * kDayMs + (static_cast<int64_t>(minute) - offset) * kMinuteMs;
}

}  // namespace pim::ui
