#include "PimEventTime.h"

#include <algorithm>
#include <cstdio>

namespace pim::ui {
namespace {

// Zones differ from the device by at most 26 hours, so two days either side.
constexpr int32_t kZoneSlackDays = 2;

bool allDayOf(const ItemSummary& s, const PimStore::Occurrence& o) {
  return s.is(ItemSummary::kAllDay) || o.startTime == ItemSummary::kNoTime;
}

}  // namespace

int eventZoneIndex(const PimStore& store, const uint8_t storeZone) {
  const PString* name = store.zoneName(storeZone);
  return name != nullptr ? ianaZoneIndex(name->data(), name->size()) : -1;
}

const PosixZone* EventTimes::zone(const PimStore& store, const uint8_t storeZone) const {
  if (storeZone == 0 || rules == nullptr) return nullptr;
  for (const Cached& c : cache) {
    if (c.storeZone == storeZone) return c.known ? &c.zone : nullptr;
  }
  Cached& slot = cache[nextSlot];
  nextSlot = static_cast<uint8_t>((nextSlot + 1) % kCached);
  slot.storeZone = storeZone;
  const int index = eventZoneIndex(store, storeZone);
  const char* rule = index >= 0 ? rules(static_cast<uint8_t>(index)) : nullptr;
  slot.known = rule != nullptr && parsePosixZone(rule, slot.zone);
  return slot.known ? &slot.zone : nullptr;
}

int64_t EventTimes::startMs(const PimStore& store, const ItemSummary& s, const PimStore::Occurrence& o) const {
  if (allDayOf(s, o)) return local.join(o.date, 0);
  const PosixZone* own = zone(store, s.zone);
  return own != nullptr ? ZoneTime(*own).join(o.date, o.startTime) : local.join(o.date, o.startTime);
}

bool EventTimes::toDevice(const PimStore& store, const ItemSummary& s, PimStore::Occurrence& o) const {
  if (allDayOf(s, o)) return false;
  const PosixZone* own = zone(store, s.zone);
  if (own == nullptr) return false;
  const ZoneTime eventTime(*own);
  const int64_t start = eventTime.join(o.date, o.startTime);
  const uint32_t lastDay = std::max(o.endDate, o.date);
  uint32_t date = 0;
  uint16_t minute = 0;
  local.split(start, date, minute);
  if (o.endTime != ItemSummary::kNoTime) {
    const int64_t end = std::max(eventTime.join(lastDay, o.endTime), start);
    uint32_t endDate = 0;
    uint16_t endMinute = 0;
    local.split(end, endDate, endMinute);
    // Ending at the device's midnight: the day before, not an empty extra day.
    if (endMinute == 0 && endDate > date) {
      endDate = addDays(endDate, -1);
      endMinute = 23 * 60 + 59;
    }
    o.endDate = endDate;
    o.endTime = endMinute;
  } else {
    o.endDate = addDays(date, dayNumber(lastDay) - dayNumber(o.date));
  }
  o.date = date;
  o.startTime = minute;
  return true;
}

PVector<PimStore::Occurrence> deviceOccurrences(const PimStore& store, const uint32_t from, const uint32_t to,
                                                const EventTimes& times) {
  PVector<PimStore::Occurrence> all =
      store.eventOccurrences(addDays(from, -kZoneSlackDays), addDays(to, kZoneSlackDays));
  size_t kept = 0;
  bool moved = false;
  for (PimStore::Occurrence o : all) {
    const ItemSummary* s = store.summary(o.item);
    if (s != nullptr && s->zone != 0) moved = times.toDevice(store, *s, o) || moved;
    if (o.date <= to && from <= std::max(o.endDate, o.date)) all[kept++] = o;
  }
  all.resize(kept);
  if (moved) {
    std::sort(all.begin(), all.end(), [](const PimStore::Occurrence& a, const PimStore::Occurrence& b) {
      if (a.date != b.date) return a.date < b.date;
      if (a.startTime != b.startTime) return a.startTime < b.startTime;
      return a.item < b.item;
    });
  }
  return all;
}

bool eventInDeviceTime(const PimStore& store, const Item& event, const uint32_t start, const EventTimes& times,
                       ShownTimes& out) {
  PimStore::Occurrence o;
  o.item = event.id;
  o.date = start != 0 ? start : event.startDate;
  const uint32_t lastDay = event.endDate ? *event.endDate : event.startDate;
  o.endDate = addDays(o.date, dayNumber(lastDay) - dayNumber(event.startDate));
  o.startTime = event.allDay ? ItemSummary::kNoTime : event.startTime.value_or(ItemSummary::kNoTime);
  o.endTime = event.allDay ? ItemSummary::kNoTime : event.endTime.value_or(ItemSummary::kNoTime);
  const PimStore::Occurrence stored = o;
  const ItemSummary* s = store.summary(event.id);
  const bool moved = s != nullptr && s->zone != 0 && times.toDevice(store, *s, o);
  out.allDay = event.allDay;
  out.startDate = o.date;
  out.endDate = o.endDate;
  out.startTime = o.startTime;
  out.endTime = o.endTime;
  return moved && (o.date != stored.date || o.startTime != stored.startTime);
}

size_t formatOwnZoneTime(char* out, const size_t size, const Item& event, uint32_t start, const uint32_t deviceDate,
                         const DateOrder order, const bool clock24h, const DateNames& names, const char* zoneName) {
  if (size == 0) return 0;
  out[0] = '\0';
  if (event.allDay || !event.startTime) return 0;
  if (start == 0) start = event.startDate;
  char from[kDateTextSize];
  char to[kDateTextSize] = "";
  formatTime(from, sizeof(from), *event.startTime, clock24h, names);
  if (event.endTime && *event.endTime != *event.startTime) formatTime(to, sizeof(to), *event.endTime, clock24h, names);
  char date[kDateTextSize] = "";
  if (start != deviceDate) formatDate(date, sizeof(date), start, DateStyle::Short, order, names);
  const int written = snprintf(out, size, "%s%s%s%s%s  %s", from, to[0] ? "-" : "", to, date[0] ? " " : "", date,
                               zoneName != nullptr ? zoneName : "");
  return written < 0 ? 0 : std::min(static_cast<size_t>(written), size - 1);
}

}  // namespace pim::ui
