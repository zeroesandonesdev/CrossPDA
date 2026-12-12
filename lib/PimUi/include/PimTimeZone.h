#pragma once

// POSIX TZ rules evaluated without newlib's global TZ (design D19), so the
// world clock and event time zones can use any zone from
// src/util/Timezones.cpp while other tasks format times in the device zone.
#include <cstdint>

#include "PimTimeline.h"

namespace pim::ui {

// When daylight saving starts or ends, in local time then in effect.
struct TzRule {
  enum class Kind : uint8_t { Julian, ZeroBased, MonthWeekDay };
  Kind kind = Kind::MonthWeekDay;
  uint8_t month = 0;    // MonthWeekDay: 1-12
  uint8_t week = 0;     // MonthWeekDay: 1-5, 5 = the last
  uint8_t weekday = 0;  // MonthWeekDay: 0 = Sunday
  uint16_t day = 0;     // Julian: 1-365, 29 Feb never counted; ZeroBased: 0-365
  int32_t time = 7200;  // seconds after local midnight; may be negative or past 24 h
};

// A parsed zone. Offsets are seconds east of UTC (POSIX writes them west).
struct PosixZone {
  static constexpr int kNameSize = 16;
  char stdName[kNameSize] = {};
  char dstName[kNameSize] = {};
  int32_t stdOffset = 0;
  int32_t dstOffset = 0;
  bool hasDst = false;
  TzRule start;
  TzRule end;
};

// False for text that is not a POSIX TZ rule. "std offset [dst [offset]
// [,start[/time],end[/time]]]", names plain or in <...>. A dst name without
// an offset is an hour ahead; without rules it takes the US rules, as glibc
// does.
bool parsePosixZone(const char* text, PosixZone& zone);

// The offset from UTC at `utcSeconds`, and whether daylight saving is on.
int32_t zoneOffsetAt(const PosixZone& zone, int64_t utcSeconds, bool* dst = nullptr);

// Local dates and minutes in a given zone (any task: no global state).
// join(): a local time that happens twice (clocks going back) gives the
// first; one that never happens (clocks going forward) is moved on by the
// gap, so 02:30 in a spring-forward gap gives 03:30 after it.
class ZoneTime final : public LocalTime {
 public:
  explicit ZoneTime(const PosixZone& zone) : zone(zone) {}
  void split(int64_t ms, uint32_t& date, uint16_t& minute) const override;
  int64_t join(uint32_t date, uint16_t minute) const override;
  // The local date and seconds since local midnight.
  void splitSeconds(int64_t ms, uint32_t& date, uint32_t& seconds) const;
  int32_t offsetAt(int64_t ms) const;
  const char* abbreviation(int64_t ms) const;

 private:
  PosixZone zone;
};

}  // namespace pim::ui
