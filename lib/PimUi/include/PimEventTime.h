#pragma once

// Event times shown in this device's time (design D19). An event stores
// local times plus an optional IANA zone name: a timed event with a zone the
// time zone table knows is moved into the device's days and minutes;
// all-day, floating and unknown-zone events keep their stored times.
// Alarms (PimWake) and every view use this, so they agree. Edits stay in the
// event's own zone.
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

#include "PimDateFormat.h"
#include "PimIanaZones.h"
#include "PimTimeZone.h"
#include "PimTimeline.h"

namespace pim::ui {

// Zones differ from the device by at most 26 hours, so two days either side
// of a range in stored dates covers it in device dates.
constexpr int32_t kZoneSlackDays = 2;

// The table index of an event's zone (ItemSummary::zone), or -1 when it
// keeps its stored times.
int eventZoneIndex(const PimStore& store, uint8_t storeZone);

class EventTimes {
 public:
  // `rules` null: no zones are known, so every event keeps its stored times.
  EventTimes(const LocalTime& device, ZoneRuleLookup rules) : local(device), rules(rules) {}
  EventTimes(const LocalTime&& device, ZoneRuleLookup rules) = delete;  // would dangle

  const LocalTime& device() const { return local; }
  // The zone of an event (ItemSummary::zone), or null when it keeps its
  // stored times. A few zones are kept parsed; events rarely use many.
  const PosixZone* zone(const PimStore& store, uint8_t storeZone) const;
  // The occurrence's start, UTC ms. `o` holds its stored (own zone) times.
  int64_t startMs(const PimStore& store, const ItemSummary& s, const PimStore::Occurrence& o) const;
  // Moves `o` from its own zone to the device's dates and minutes; false
  // (unchanged) when it keeps its times. `o.eventDate` is kept.
  bool toDevice(const PimStore& store, const ItemSummary& s, PimStore::Occurrence& o) const;

 private:
  struct Cached {
    uint8_t storeZone = 0;  // 0: empty
    bool known = false;
    PosixZone zone;
  };
  static constexpr int kCached = 4;

  const LocalTime& local;
  ZoneRuleLookup rules;
  mutable Cached cache[kCached];
  mutable uint8_t nextSlot = 0;
};

// PimStore::eventOccurrences() in the device's days: occurrences that touch
// [from, to] after moving, sorted the same way (date, start, item).
PVector<PimStore::Occurrence> deviceOccurrences(const PimStore& store, uint32_t from, uint32_t to,
                                                const EventTimes& times);

// The occurrence of `event` starting on `start` (its own zone's date; 0: its
// first) as the device sees it: `out` gets its all-day flag, dates and times,
// moved if it has a known zone. Returns whether the device's reading differs
// from the stored one (the zones' offsets differ at its start).
struct ShownTimes {
  bool allDay = false;
  uint32_t startDate = 0;
  uint32_t endDate = 0;
  uint16_t startTime = ItemSummary::kNoTime;
  uint16_t endTime = ItemSummary::kNoTime;
};
bool eventInDeviceTime(const PimStore& store, const Item& event, uint32_t start, const EventTimes& times,
                       ShownTimes& out);

// "09:00-10:00" in the event's own zone, then the date if it differs from
// `deviceDate` ("21:00-22:00 Thu 10 Dec"), then `zoneName`, two spaces apart.
size_t formatOwnZoneTime(char* out, size_t size, const Item& event, uint32_t start, uint32_t deviceDate,
                         DateOrder order, bool clock24h, const DateNames& names, const char* zoneName);

}  // namespace pim::ui
