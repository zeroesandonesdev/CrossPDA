#include "PimAgenda.h"

#include <PimRecurrence.h>

#include <algorithm>

#include "PimCategories.h"
#include "PimClock.h"
#include "PimDateFormat.h"
#include "PimEventTime.h"

namespace pim::ui {

namespace {

using Kind = AgendaEntry::Kind;

constexpr uint8_t kFloatingRank = 9;  // after every other entry at the same minute

// The order of kinds at one minute.
uint8_t rankOf(const AgendaEntry& e) {
  if (e.floating) return kFloatingRank;
  return static_cast<uint8_t>(e.kind);
}

// Ties at one minute and rank: an event's day (overlapping occurrences of
// one series), a floating task's due date (the oldest first).
// Undated ones after them, in the Tasks list's order (their index).
uint32_t subOf(const AgendaEntry& e) {
  if (e.kind == Kind::Event) return e.dayIndex;
  if (e.floating) return e.dueDate != 0 ? static_cast<uint32_t>(dayNumber(e.dueDate)) : UINT32_MAX;
  return 0;
}

bool before(const AgendaEntry& a, const AgendaEntry& b) {
  if (a.minute != b.minute) return a.minute < b.minute;
  const uint8_t ra = rankOf(a);
  const uint8_t rb = rankOf(b);
  if (ra != rb) return ra < rb;
  const uint32_t sa = subOf(a);
  const uint32_t sb = subOf(b);
  if (sa != sb) return sa < sb;
  if (a.floating && a.dueDate == 0 && a.index != b.index) return a.index < b.index;
  if (!(a.item == b.item)) return a.item < b.item;
  return a.index < b.index;
}

// Done, with a completion time: a repeating task keeps its last one.
bool isDoneTask(const ItemSummary& s) {
  return s.has(kRoleTask) && s.completedAt != 0 && (s.is(ItemSummary::kDone) || s.is(ItemSummary::kRepeats));
}

class DayBuilder {
 public:
  DayBuilder(const PimStore& store, const EventTimes& times, const AgendaFilter& filter, const AgendaDay& day,
             PVector<AgendaEntry>& out, AgendaStats& stats)
      : store(store), times(times), time(times.device()), filter(filter), day(day), out(out), stats(stats) {
    collectNotebooks();
    collectCategories();
  }

  void build() {
    addAlarms();
    addEvents();
    if (filter.dueTasks) addDueTasks();
    addTimed();
    if (filter.birthdays) addBirthdays();
    addReading();
    std::sort(out.begin(), out.end(), before);
  }

 private:
  const PimStore& store;
  const EventTimes& times;
  const LocalTime& time;
  const AgendaFilter& filter;
  const AgendaDay& day;
  PVector<AgendaEntry>& out;
  AgendaStats& stats;
  // The filter's existing notebooks and every notebook below them; empty: all.
  PVector<RecordId> allowed;
  // Per AgendaKind: the ticked categories as the store has them now.
  AgendaCategories categories[kAgendaKinds];

  void collectCategories() {
    for (uint8_t kind = 0; kind < kAgendaKinds; ++kind) {
      categories[kind] = liveAgendaCategories(store, filter.categories[kind]);
    }
  }

  bool inCategories(AgendaKind kind, const RecordId& item) const {
    const AgendaCategories& c = categories[static_cast<uint8_t>(kind)];
    if (c.all()) return true;
    const RecordId tag = categoryOf(store, item);
    if (tag == RecordId{}) return c.none;
    return std::find(c.tags.begin(), c.tags.end(), tag) != c.tags.end();
  }

  void collectNotebooks() {
    for (const RecordId& id : filter.notebooks) {
      if (store.notebook(id) == nullptr || std::find(allowed.begin(), allowed.end(), id) != allowed.end()) continue;
      const size_t start = allowed.size();
      allowed.push_back(id);
      for (size_t i = start; i < allowed.size(); ++i) {
        for (const RecordId& child : store.childNotebooks(allowed[i])) {
          if (std::find(allowed.begin(), allowed.end(), child) == allowed.end()) allowed.push_back(child);
        }
      }
    }
  }

  bool shown(const ItemSummary* s) const {
    if (s == nullptr || !store.listed(*s)) return false;
    if (allowed.empty()) return true;
    return std::find(allowed.begin(), allowed.end(), store.notebookOf(*s)) != allowed.end();
  }

  void add(Kind kind, int16_t minute, const RecordId& item) {
    AgendaEntry e;
    e.kind = kind;
    e.minute = minute;
    e.item = item;
    out.push_back(e);
  }

  // Alarms that are on, from today: they say nothing about the past.
  void addAlarms() {
    if (day.alarms == nullptr || day.date < day.today) return;
    const int weekday = weekdayOf(day.date);  // 0 = Monday, as Alarm::days
    for (size_t i = 0; i < day.alarms->size(); ++i) {
      const Alarm& alarm = (*day.alarms)[i];
      if (!alarm.on || alarm.minute >= 24 * 60) continue;
      bool rings = false;
      if (alarm.days != 0) {
        rings = (alarm.days & (1u << weekday)) != 0;
      } else {
        // Once: on the day it will ring next.
        const int64_t next = nextAlarmTime(alarm, time, time.join(day.today, day.nowMinute));
        uint32_t ringDay = 0;
        uint16_t ringMinute = 0;
        if (next != 0) time.split(next, ringDay, ringMinute);
        rings = day.date == ringDay;
      }
      if (!rings) continue;
      AgendaEntry e;
      e.kind = Kind::Alarm;
      e.minute = static_cast<int16_t>(alarm.minute);
      e.index = static_cast<uint16_t>(i);
      out.push_back(e);
    }
  }

  void addEvents() {
    const PVector<PimStore::Occurrence> occurrences = deviceOccurrences(store, day.date, day.date, times);
    stats.occurrences += occurrences.size();
    for (const PimStore::Occurrence& o : occurrences) {
      const ItemSummary* s = store.summary(o.item);
      if (!shown(s) || !inCategories(AgendaKind::Events, o.item)) continue;
      const uint32_t end = std::max(o.endDate, o.date);
      if (day.date < o.date || day.date > end) continue;
      const int32_t index = dayNumber(day.date) - dayNumber(o.date);
      const bool allDay = s->is(ItemSummary::kAllDay) || o.startTime == ItemSummary::kNoTime;
      AgendaEntry e;
      e.kind = Kind::Event;
      e.minute = index == 0 && !allDay ? static_cast<int16_t>(o.startTime) : -1;
      e.item = o.item;
      e.occurrence = o.eventDate;
      e.dayIndex = static_cast<uint16_t>(std::min<int32_t>(index, UINT16_MAX));
      e.dayCount = static_cast<uint16_t>(std::min<int32_t>(dayNumber(end) - dayNumber(o.date) + 1, UINT16_MAX));
      out.push_back(e);
    }
  }

  // The Calendar's tasks for the day (PimStore::tasksDueBetween): dated
  // tasks on their due date, repeating ones on each date due but before
  // today only on the latest missed one, and undone tasks due earlier also
  // on today, where they are at the current minute, the oldest first.
  void addDueTasks() {
    for (const PimStore::DueTask& t : store.tasksDueBetween(day.date, day.date, day.today)) {
      const ItemSummary* s = store.summary(t.task);
      if (!shown(s) || s->has(kRoleEvent) || !inCategories(AgendaKind::Tasks, t.task)) continue;
      if (!t.repeating && s->is(ItemSummary::kDone)) continue;  // listed when it was done
      AgendaEntry e;
      e.kind = Kind::Task;
      e.item = t.task;
      e.dueDate = t.date;
      e.floating = day.date == day.today;
      e.minute = e.floating ? static_cast<int16_t>(day.nowMinute) : -1;
      out.push_back(e);
    }
    if (day.date == day.today) addUndatedTasks();
  }

  // Today only: undone tasks with no due date, at the current minute after
  // the dated ones, in the Tasks list's default order (priority, title;
  // owner, 2026-12-15).
  void addUndatedTasks() {
    PVector<const ItemSummary*> undated;
    store.forEachItem([&](const ItemSummary& s) {
      if (s.has(kRoleTask) && !s.has(kRoleEvent) && s.dueDate == 0 && !s.is(ItemSummary::kDone) && shown(&s) &&
          inCategories(AgendaKind::Tasks, s.id)) {
        undated.push_back(&s);
      }
    });
    std::sort(undated.begin(), undated.end(), [](const ItemSummary* a, const ItemSummary* b) {
      if (a->priority != b->priority) return a->priority < b->priority;
      if (a->title != b->title) return a->title < b->title;
      return a->id < b->id;
    });
    for (size_t i = 0; i < undated.size(); ++i) {
      AgendaEntry e;
      e.kind = Kind::Task;
      e.item = undated[i]->id;
      e.floating = true;
      e.minute = static_cast<int16_t>(day.nowMinute);
      e.index = static_cast<uint16_t>(std::min<size_t>(i, UINT16_MAX));
      out.push_back(e);
    }
  }

  PVector<PimStore::TimedItem> timed(uint8_t kinds, int64_t start, int64_t end) {
    size_t visited = 0;
    PVector<PimStore::TimedItem> found = store.itemsByTime(kinds, start, end, false, &visited);
    stats.timedVisited += visited;
    return found;
  }

  int16_t minuteOf(int64_t ms) const {
    uint32_t date = 0;
    uint16_t minute = 0;
    time.split(ms, date, minute);
    return static_cast<int16_t>(minute);
  }

  // Done tasks at their completion; notes and contacts at their latest
  // creation or change.
  void addTimed() {
    const int64_t start = time.join(day.date, 0);
    const int64_t end = time.join(addDays(day.date, 1), 0) - 1;
    if (filter.completedTasks) {
      for (const PimStore::TimedItem& t : timed(PimStore::kCompletedTime, start, end)) {
        const ItemSummary* s = store.summary(t.item);
        if (!shown(s) || s->has(kRoleEvent) || !isDoneTask(*s) || s->completedAt != t.time) continue;
        if (!inCategories(AgendaKind::Tasks, t.item)) continue;
        add(Kind::TaskDone, minuteOf(t.time), t.item);
      }
    }
    for (const PimStore::TimedItem& t : timed(PimStore::kCreatedTime | PimStore::kChangedTime, start, end)) {
      const ItemSummary* s = store.summary(t.item);
      if (!shown(s) || s->has(kRoleEvent) || s->has(kRoleTask)) continue;
      if (t.time != std::max(s->created, s->changed)) continue;  // its place is a later day
      if (s->has(kRoleContact)) {
        if (inCategories(AgendaKind::Contacts, t.item)) add(Kind::Contact, minuteOf(t.time), t.item);
      } else if (filter.notes && s->has(kRoleNote)) {
        if (inCategories(AgendaKind::Notes, t.item)) add(Kind::Note, minuteOf(t.time), t.item);
      }
    }
  }

  // A contact's birthday and anniversary follow the Contacts categories
  // (owner, 2026-12-16).
  void addBirthdays() {
    const int year = static_cast<int>(day.date / 10000);
    store.forEachItem([&](const ItemSummary& s) {
      if (s.birthday == 0 && s.anniversary == 0) return;
      const bool birthday = s.birthday != 0 && yearlyDate(s.birthday, year) == day.date;
      const bool anniversary = s.anniversary != 0 && yearlyDate(s.anniversary, year) == day.date;
      if (!birthday && !anniversary) return;
      if (!shown(&s) || !inCategories(AgendaKind::Contacts, s.id)) return;
      if (birthday) add(Kind::Birthday, -1, s.id);
      if (anniversary) add(Kind::Anniversary, -1, s.id);
    });
  }

  void addReading() {
    if (day.reading == nullptr) return;
    for (size_t i = 0; i < day.reading->size(); ++i) {
      uint32_t date = 0;
      uint16_t minute = 0;
      time.split((*day.reading)[i].time, date, minute);
      if (date != day.date) continue;
      AgendaEntry e;
      e.kind = Kind::Reading;
      e.minute = static_cast<int16_t>(minute);
      e.index = static_cast<uint16_t>(std::min<size_t>(i, UINT16_MAX));
      out.push_back(e);
    }
  }
};

constexpr int kPartBits = 6;
static_assert(kMaxAgendaPart == (1 << kPartBits) - 1, "a part fits its bits");

}  // namespace

AgendaCategories liveAgendaCategories(const PimStore& store, const AgendaCategories& stored) {
  AgendaCategories live;
  live.none = stored.none;
  for (const RecordId& tag : stored.tags) {
    const RecordId category = categoryOfTag(store, tag);
    if (category == RecordId{}) continue;
    if (std::find(live.tags.begin(), live.tags.end(), category) == live.tags.end()) live.tags.push_back(category);
  }
  return live;
}

AgendaFilter agendaFilter(const TimelineSettings& settings) {
  AgendaFilter filter;
  filter.daysBack = static_cast<uint8_t>(std::min<uint16_t>(settings.daysBack, kMaxAgendaReach));
  filter.daysAhead = static_cast<uint8_t>(std::min<uint16_t>(settings.daysAhead, kMaxAgendaReach));
  filter.dueTasks = settings.dueTasks;
  filter.completedTasks = settings.completedTasks;
  filter.notes = settings.notes;
  filter.birthdays = settings.birthdays;
  filter.notebooks = settings.notebooks;
  std::copy(settings.categories, settings.categories + kAgendaKinds, filter.categories);
  return filter;
}

uint32_t firstAgendaDay(const uint32_t today, const AgendaFilter& filter) {
  return addDays(today, -static_cast<int32_t>(std::min(filter.daysBack, kMaxAgendaReach)));
}

uint32_t lastAgendaDay(const uint32_t today, const AgendaFilter& filter) {
  return addDays(today, static_cast<int32_t>(std::min(filter.daysAhead, kMaxAgendaReach)));
}

void buildAgendaDay(const PimStore& store, const EventTimes& times, const AgendaFilter& filter, const AgendaDay& day,
                    PVector<AgendaEntry>& out, AgendaStats* stats) {
  out.clear();
  AgendaStats local;
  AgendaStats& counts = stats != nullptr ? *stats : local;
  counts = AgendaStats{};
  if (day.date == 0) return;
  DayBuilder(store, times, filter, day, out, counts).build();
}

size_t agendaNowIndex(const PVector<AgendaEntry>& entries, const uint16_t nowMinute) {
  for (size_t i = 0; i < entries.size(); ++i) {
    if (entries[i].minute >= static_cast<int16_t>(nowMinute)) return i;
  }
  return entries.empty() ? 0 : entries.size() - 1;
}

size_t agendaPartCount(const size_t total, const size_t rows) {
  size_t last = 0;
  while (agendaPart(total, rows, last).more > 0) ++last;
  return last + 1;
}

AgendaPart agendaPart(const size_t total, size_t rows, const size_t part) {
  rows = std::max<size_t>(rows, 3);
  AgendaPart at;
  for (size_t p = 0;; ++p) {
    at.earlier = p > 0;
    const size_t room = rows - (at.earlier ? 1 : 0);
    const size_t left = total - at.first;
    at.count = left <= room ? left : room - 1;
    at.more = left - at.count;
    if (p == part || at.more == 0) return at;
    at.first += at.count;
  }
}

size_t agendaPartOf(const size_t total, const size_t rows, const size_t index) {
  for (size_t p = 0;; ++p) {
    const AgendaPart at = agendaPart(total, rows, p);
    if (index < at.first + at.count || at.more == 0) return p;
  }
}

int64_t agendaAnchor(const uint32_t date, const uint8_t part) {
  if (date == 0) return 0;
  return (static_cast<int64_t>(date) << kPartBits) | std::min(part, kMaxAgendaPart);
}

void agendaPlace(const int64_t anchor, uint32_t& date, uint8_t& part) {
  if (anchor <= 0) {
    date = 0;
    part = 0;
    return;
  }
  date = static_cast<uint32_t>(anchor >> kPartBits);
  part = static_cast<uint8_t>(anchor & ((1 << kPartBits) - 1));
}

}  // namespace pim::ui
