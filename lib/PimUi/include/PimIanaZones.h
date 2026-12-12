#pragma once

// IANA time zone names (event field 773, and world places if they sync) to
// indexes in the time zone table, src/util/Timezones.cpp (design D19).
#include <cstddef>
#include <cstdint>

namespace pim::ui {

// An IANA name and its table index.
struct IanaZone {
  const char* name;
  uint8_t index;
};
// The list, sorted by name (byte order), for the tests.
const IanaZone* ianaZones(size_t& count);
// The table index for `name`, or -1. A name not listed (unknown, or one the
// table has no matching rule for) is floating until the table catches up.
int ianaZoneIndex(const char* name, size_t length);

// The table's POSIX rule at `index`, or null past its end. The firmware
// passes the table in src/util; the tests pass their own.
using ZoneRuleLookup = const char* (*)(uint8_t index);

}  // namespace pim::ui
