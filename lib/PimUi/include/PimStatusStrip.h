#pragma once

// The status strip's marks and redraw key (spec pim-appearance, design D8).
// Its text uses PimDateFormat.
#include <cstddef>
#include <cstdint>

namespace pim::ui {

// Marks shown only while they apply, left to right in this order.
enum class StatusMark : uint8_t { Alarm, SyncWaiting, SyncFailed, Offline, Private, Count };
constexpr uint8_t kStatusMarkCount = static_cast<uint8_t>(StatusMark::Count);
constexpr uint8_t markBit(StatusMark mark) { return static_cast<uint8_t>(1u << static_cast<uint8_t>(mark)); }

// What the strip shows apart from the battery, packed so the loop task can
// compare it with what the render task last drew. date 0 means no clock.
uint32_t statusStripKey(uint32_t date, uint32_t seconds, uint8_t marks);
// True when two keys have the same date (or both have no clock).
bool sameStripDay(uint32_t a, uint32_t b);

}  // namespace pim::ui
