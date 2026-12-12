#include "PimWake.h"

#include <algorithm>
#include <cstring>

namespace pim::ui {
namespace {

constexpr int64_t kMinuteMs = 60 * 1000;

// An event with alarms, read once per search.
struct AlarmedEvent {
  RecordId id{};
  int zone = -1;  // table index; -1 floating
  PVector<uint32_t> alarms;
};

// Parsed zones, one per index met in a search (events rarely use many).
struct ZoneCache {
  struct Entry {
    int index = -1;
    PosixZone zone;
  };
  PVector<Entry> entries;

  const PosixZone* find(const int index, const ZoneRuleLookup rules) {
    for (const Entry& e : entries) {
      if (e.index == index) return &e.zone;
    }
    const char* rule = rules != nullptr ? rules(static_cast<uint8_t>(index)) : nullptr;
    Entry entry;
    entry.index = index;
    if (rule == nullptr || !parsePosixZone(rule, entry.zone)) return nullptr;
    entries.push_back(entry);
    return &entries.back().zone;
  }
};

}  // namespace

bool EventAlarm::operator<(const EventAlarm& other) const {
  if (at != other.at) return at < other.at;
  if (item != other.item) return item < other.item;
  if (date != other.date) return date < other.date;
  return minutesBefore < other.minutesBefore;
}

EventAlarm eventCursorAt(const int64_t atMs) {
  EventAlarm cursor;
  cursor.at = atMs;
  cursor.item.fill(0xFF);
  cursor.date = UINT32_MAX;
  cursor.minutesBefore = UINT32_MAX;
  return cursor;
}

EventAlarm nextEventAlarm(PimStore& store, const LocalTime& device, const ZoneRuleLookup rules,
                          const EventAlarm& after, const int64_t toMs) {
  EventAlarm best;
  if (after.at <= 0 || toMs < after.at) return best;
  // An alarm is due at or before its start, so its start is at or after
  // `after`. Two days either side cover events in other zones.
  uint32_t fromDate = 0;
  uint32_t toDate = 0;
  uint16_t minute = 0;
  device.split(after.at, fromDate, minute);
  device.split(toMs, toDate, minute);
  fromDate = addDays(fromDate, -2);
  toDate = addDays(toDate, static_cast<int32_t>(kAlarmLeadDays) + 2);
  const PVector<PimStore::Occurrence> occurrences = store.eventOccurrences(fromDate, toDate);
  PVector<AlarmedEvent> read;
  ZoneCache zones;
  for (const PimStore::Occurrence& o : occurrences) {
    if (o.date < fromDate) continue;  // started earlier and still running
    const ItemSummary* s = store.summary(o.item);
    if (s == nullptr || !s->is(ItemSummary::kAlarms)) continue;
    auto event = std::find_if(read.begin(), read.end(), [&](const AlarmedEvent& e) { return e.id == o.item; });
    if (event == read.end()) {
      Item item;
      if (!store.getItem(o.item, item)) continue;
      AlarmedEvent loaded;
      loaded.id = o.item;
      loaded.zone = ianaZoneIndex(item.timeZone.data(), item.timeZone.size());
      loaded.alarms.assign(item.alarms.begin(), item.alarms.end());
      read.push_back(std::move(loaded));
      event = read.end() - 1;
    }
    const bool allDay = s->is(ItemSummary::kAllDay) || o.startTime == ItemSummary::kNoTime;
    int64_t start = 0;
    if (allDay) {
      start = device.join(o.date, 0);
    } else {
      const PosixZone* zone = event->zone >= 0 ? zones.find(event->zone, rules) : nullptr;
      start = zone != nullptr ? ZoneTime(*zone).join(o.date, o.startTime) : device.join(o.date, o.startTime);
    }
    for (const uint32_t offset : event->alarms) {
      const uint32_t before = std::min<uint32_t>(offset, kAlarmLeadDays * 24 * 60);
      EventAlarm candidate;
      candidate.at = start - static_cast<int64_t>(before) * kMinuteMs;
      candidate.item = o.item;
      candidate.date = o.date;
      candidate.minutesBefore = before;
      candidate.startMs = start;
      candidate.allDay = allDay;
      if (candidate.at > toMs || !(after < candidate)) continue;
      if (best.at == 0 || candidate < best) best = candidate;
    }
  }
  return best;
}

EventAlarm nextEventAlarm(PimStore& store, const LocalTime& device, const ZoneRuleLookup rules, EventAlarm& cursor,
                          const EventCatchUp& catchUp, const int64_t toMs) {
  EventAlarm found = nextEventAlarm(store, device, rules, cursor, toMs);
  if (found.at == 0 || found.at >= catchUp.until || catchUp.shown < kCatchUpEvents) return found;
  cursor = eventCursorAt(catchUp.until);
  return nextEventAlarm(store, device, rules, cursor, toMs);
}

WakeTarget nextWake(PimStore* store, const ClockSettings& clock, const ClockState& state, const int64_t timerShown,
                    const LocalTime& device, const ZoneRuleLookup rules, const DueCursor& clockCursor,
                    const EventAlarm& eventCursor, const int64_t nowMs) {
  WakeTarget target{nowMs + kWakeHorizonMs, false};
  if (nowMs <= 0) return WakeTarget{};
  const auto offer = [&](const int64_t at) {
    if (at > 0 && (!target.notify || at < target.at)) target = WakeTarget{std::max(at, nowMs), true};
  };
  if (state.timerEnd != 0 && state.timerEnd != timerShown) offer(state.timerEnd);
  const int64_t searchTo = target.notify ? std::min(target.at, nowMs + kWakeHorizonMs) : nowMs + kWakeHorizonMs;
  const DueAlarm alarm = nextDueAlarm(clock, state, device, clockCursor, searchTo, nowMs);
  if (alarm.order >= 0) offer(alarm.at);
  if (store != nullptr) {
    const int64_t eventsTo = target.notify ? target.at : searchTo;
    const EventAlarm event = nextEventAlarm(*store, device, rules, eventCursor, eventsTo);
    if (event.at != 0) offer(event.at);
  }
  return target;
}

int64_t nextHop(const int64_t dueMs, const int64_t nowMs) {
  if (dueMs <= 0) return -1;
  const int64_t left = dueMs - nowMs;
  if (left <= kDueSlackMs) return 0;
  if (left <= kHopFinalMs) return left;
  return left / 10 * 9;
}

SleepPlan planSleep(const WakeTarget& target, const int64_t nowMs) {
  SleepPlan plan;
  plan.sleepMs = nextHop(target.at, nowMs);
  if (plan.sleepMs < 0) return plan;
  // Due now: a notice shows (or, for a recheck, the caller plans again).
  if (plan.sleepMs == 0) {
    plan.silent = !target.notify;
    return plan;
  }
  plan.silent = !target.notify || plan.sleepMs < target.at - nowMs;
  return plan;
}

}  // namespace pim::ui
