#include "PimWake.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "PimEventTime.h"
#include "PimWeatherView.h"

namespace pim::ui {
namespace {

constexpr int64_t kMinuteMs = 60 * 1000;

// An event with alarms, read once per search.
struct AlarmedEvent {
  RecordId id{};
  PVector<uint32_t> alarms;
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

EventAlarm nextEventAlarm(PimStore& store, const LocalTime& device, const ZoneRuleLookup rules, const EventAlarm& after,
                          const int64_t toMs) {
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
  // Private events ring while hidden too; their notice shows no title.
  const PVector<PimStore::Occurrence> occurrences = store.eventOccurrences(fromDate, toDate, PimStore::Hidden::Include);
  PVector<AlarmedEvent> read;
  const EventTimes times(device, rules);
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
      loaded.alarms.assign(item.alarms.begin(), item.alarms.end());
      read.push_back(std::move(loaded));
      event = read.end() - 1;
    }
    const bool allDay = s->is(ItemSummary::kAllDay) || o.startTime == ItemSummary::kNoTime;
    const int64_t start = times.startMs(store, *s, o);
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

namespace {
uint32_t wakeRtcCheck(const WakeRtc& rtc) {
  // FNV-1a over the fields: uninitialised RTC memory doesn't pass.
  uint32_t hash = 2166136261u;
  const auto mix = [&hash](const uint64_t value, const int bytes) {
    for (int i = 0; i < bytes; ++i) {
      hash ^= static_cast<uint8_t>(value >> (8 * i));
      hash *= 16777619u;
    }
  };
  mix(rtc.magic, 4);
  mix(rtc.hops, 2);
  mix(rtc.notify, 1);
  mix(rtc.timer, 1);
  mix(static_cast<uint64_t>(rtc.sleepStart), 8);
  mix(static_cast<uint64_t>(rtc.seedFrom), 8);
  mix(static_cast<uint64_t>(rtc.at), 8);
  mix(static_cast<uint64_t>(rtc.rtcOffset), 8);
  return hash;
}
}  // namespace

int64_t sleepSeedMs(const int64_t sleepStartMs, const DueCursor& clockCursor, const EventAlarm& eventCursor) {
  int64_t seed = sleepStartMs;
  if (clockCursor.at > 0) seed = std::min(seed, clockCursor.at);
  if (eventCursor.at > 0) seed = std::min(seed, eventCursor.at);
  return seed;
}

void setWakeRtc(WakeRtc& rtc, const int64_t sleepStartMs, const int64_t seedFromMs, const WakeTarget& target,
                const int64_t rtcOffsetMs, const bool timerAllowed) {
  if (target.at <= 0 || sleepStartMs <= 0) {
    clearWakeRtc(rtc);
    return;
  }
  rtc = WakeRtc{};
  rtc.magic = kWakeRtcMagic;
  rtc.notify = target.notify ? 1 : 0;
  rtc.timer = timerAllowed ? 1 : 0;
  rtc.sleepStart = sleepStartMs;
  rtc.seedFrom = seedFromMs > 0 ? std::min(seedFromMs, sleepStartMs) : sleepStartMs;
  rtc.at = target.at;
  rtc.rtcOffset = rtcOffsetMs;
  rtc.check = wakeRtcCheck(rtc);
}

bool validWakeRtc(const WakeRtc& rtc) {
  return rtc.magic == kWakeRtcMagic && rtc.notify <= 1 && rtc.timer <= 1 && rtc.sleepStart > 0 && rtc.seedFrom > 0 &&
         rtc.seedFrom <= rtc.sleepStart && rtc.at > 0 && rtc.check == wakeRtcCheck(rtc);
}

void clearWakeRtc(WakeRtc& rtc) { rtc = WakeRtc{}; }

int64_t timerSleepMs(const WakeRtc& rtc, const int64_t nowMs) {
  if (!validWakeRtc(rtc) || rtc.timer == 0 || nowMs <= 0) return -1;
  const SleepPlan plan = planSleep(WakeTarget{rtc.at, rtc.notify != 0}, nowMs);
  if (plan.sleepMs < 0) return -1;
  return std::max(plan.sleepMs, kMinTimerSleepMs);
}

TimerWake timerWakeStep(WakeRtc& rtc, const int64_t nowMs, int64_t& sleepMs) {
  sleepMs = -1;
  if (!validWakeRtc(rtc)) {
    clearWakeRtc(rtc);
    return TimerWake::Boot;
  }
  // No clock, or one well behind the sleep start: the plan can't be
  // trusted. Boot; the record stays so late alarms still ring.
  if (rtc.timer == 0 || nowMs <= 0 || nowMs + kClockSlackMs < rtc.sleepStart) return TimerWake::Boot;
  const SleepPlan plan = planSleep(WakeTarget{rtc.at, rtc.notify != 0}, nowMs);
  if (plan.sleepMs == 0) return rtc.notify != 0 ? TimerWake::Boot : TimerWake::Recheck;
  if (plan.sleepMs < 0 || rtc.hops >= kMaxWakeHops) return TimerWake::Boot;
  ++rtc.hops;
  rtc.check = wakeRtcCheck(rtc);
  sleepMs = std::max(plan.sleepMs, kMinTimerSleepMs);
  return TimerWake::Sleep;
}

bool formatLate(const int64_t dueMs, const int64_t nowMs, const char* lateFormat, char* out, const size_t size) {
  if (size == 0) return false;
  out[0] = '\0';
  if (dueMs <= 0 || nowMs - dueMs < kMinuteMs) return false;
  char age[16];
  formatAge(dueMs, nowMs, age, sizeof(age));
  char full[96];
  std::snprintf(full, sizeof(full), lateFormat, age);
  // A translation may be longer than `out`: cut between characters.
  const size_t length = utf8Cut(full, std::strlen(full), size - 1);
  std::memcpy(out, full, length);
  out[length] = '\0';
  return true;
}

}  // namespace pim::ui
