#include "PimTimeline.h"

#include <PimRecurrence.h>

#include <algorithm>

#include "PimDateFormat.h"
#include "PimEventTime.h"

namespace pim::ui {

namespace {

constexpr int64_t kMinuteMs = 60LL * 1000;
constexpr int64_t kDayMs = 24 * 60 * kMinuteMs;
constexpr int32_t kFirstWindowDays = 7;  // design D9: a week at a time
constexpr int32_t kMaxWindowDays = 56;   // bounds what one window's store queries return
using Kind = TimelineRow::Kind;

int64_t floorDiv(int64_t a, int64_t b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0)) ? 1 : 0); }

int32_t daysBetween(uint32_t from, uint32_t to) { return dayNumber(to) - dayNumber(from); }

// The order of kinds at one time: see TimelineKey::order.
uint8_t rankOf(Kind kind, bool overdue) {
  switch (kind) {
    case Kind::Event:
      return 0;
    case Kind::Birthday:
      return 1;
    case Kind::Anniversary:
      return 2;
    case Kind::TaskDue:
      return overdue ? 3 : 4;
    case Kind::TaskDone:
      return 5;
    default:
      return 6;
  }
}

// Done, with a completion time: a repeating task keeps its last one.
bool isDoneTask(const ItemSummary& s) {
  return s.has(kRoleTask) && s.completedAt != 0 && (s.is(ItemSummary::kDone) || s.is(ItemSummary::kRepeats));
}

// Whether `a` comes before `b` in the page's direction.
struct Closer {
  bool forward;
  bool operator()(const TimelineRow& a, const TimelineRow& b) const { return forward ? a.key < b.key : b.key < a.key; }
};

// Builds one page from the request.
class PageBuilder {
 public:
  PageBuilder(const PimStore& store, const EventTimes& times, const TimelineFilter& filter,
              const TimelineRequest& request, TimelinePage& page, TimelineStats& stats)
      : store(store), times(times), time(times.device()), filter(filter), request(request), page(page), stats(stats) {
    collectNotebooks();
  }

  void build() {
    const TimelineKey& anchor = request.anchor;
    // Backward from Now starts on the past side; nothing on side 1 is before it.
    uint8_t side = anchor.side > 1 ? 1 : anchor.side;
    if (!request.forward && side == 1 && anchor.date == 0) side = 0;
    const bool full = fillSide(side);
    // A page never holds both sides: running out towards Now stops there.
    if (!full) page.reachesNow = request.forward ? side == 0 : side == 1;
    finish(full);
  }

 private:
  const PimStore& store;
  const EventTimes& times;
  const LocalTime& time;
  const TimelineFilter& filter;
  const TimelineRequest& request;
  TimelinePage& page;
  TimelineStats& stats;
  // The filter's existing notebooks and every notebook below them; empty: all.
  PVector<RecordId> allowed;
  // Entries in the page's direction (newest first when going back).
  PVector<TimelineRow> picked;
  uint16_t usedRows = 0;
  uint32_t lastDate = 0;
  // One window's candidates; reused.
  PVector<TimelineRow> candidates;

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

  bool inScope(const ItemSummary& s) const {
    if (allowed.empty()) return true;
    const RecordId notebook = store.notebookOf(s);
    return std::find(allowed.begin(), allowed.end(), notebook) != allowed.end();
  }

  uint32_t sideFirst(uint8_t side) const {
    return side == 0 ? addDays(request.today, -static_cast<int32_t>(filter.daysBack)) : request.today;
  }
  uint32_t sideLast(uint8_t side) const {
    return side == 0 ? request.today : addDays(request.today, static_cast<int32_t>(filter.daysAhead));
  }

  // Reads the side window by window from the anchor; true when the page is full.
  bool fillSide(uint8_t side) {
    const uint32_t first = sideFirst(side);
    const uint32_t last = sideLast(side);
    const TimelineKey& anchor = request.anchor;
    const bool anchorHere = anchor.side == side && anchor.date != 0;
    int32_t length = kFirstWindowDays;
    if (request.forward) {
      if (anchorHere && anchor.date > last) return false;
      uint32_t from = anchorHere ? std::max(anchor.date, first) : first;
      while (from <= last) {
        const uint32_t to = std::min(addDays(from, length - 1), last);
        bool added = false;
        if (takeWindow(side, from, to, added)) return true;
        if (!added) length = std::min(length * 2, kMaxWindowDays);
        from = addDays(to, 1);
      }
    } else {
      if (anchorHere && anchor.date < first) return false;
      uint32_t to = anchorHere ? std::min(anchor.date, last) : last;
      while (to >= first) {
        const uint32_t from = std::max(addDays(to, -(length - 1)), first);
        bool added = false;
        if (takeWindow(side, from, to, added)) return true;
        if (from == first) break;
        if (!added) length = std::min(length * 2, kMaxWindowDays);
        to = addDays(from, -1);
      }
    }
    return false;
  }

  // Adds the window's entries beyond the anchor; true when the page is full.
  bool takeWindow(uint8_t side, uint32_t from, uint32_t to, bool& added) {
    ++stats.windows;
    candidates.clear();
    if (side == 0) {
      gatherPast(from, to);
    } else {
      gatherFuture(from, to);
    }
    std::sort_heap(candidates.begin(), candidates.end(), closer());
    for (const TimelineRow& row : candidates) {
      const uint16_t need = row.key.date != lastDate ? 2 : 1;  // a new day needs its header
      if (usedRows + need > std::max<uint16_t>(request.maxRows, 2)) return true;
      usedRows += need;
      lastDate = row.key.date;
      picked.push_back(row);
      added = true;
    }
    return false;
  }

  Closer closer() const { return Closer{request.forward}; }

  static TimelineRow row(uint8_t side, Kind kind, uint32_t date, int16_t minute, const RecordId& item, uint32_t sub = 0,
                         bool overdue = false) {
    TimelineRow r;
    r.kind = kind;
    r.key = TimelineKey{side, date, minute, rankOf(kind, overdue), sub, item};
    return r;
  }

  // Keeps the maxRows rows beyond the anchor closest to it, as a heap with
  // the farthest on top, so a crowded window holds no more than a page.
  void offer(const TimelineRow& r) {
    const bool beyond = request.forward ? request.anchor < r.key : r.key < request.anchor;
    if (!beyond) return;
    const auto before = closer();
    const size_t cap = std::max<uint16_t>(request.maxRows, 2);
    if (candidates.size() == cap) {
      if (!before(r, candidates.front())) return;
      std::pop_heap(candidates.begin(), candidates.end(), before);
      candidates.back() = r;
    } else {
      candidates.push_back(r);
    }
    std::push_heap(candidates.begin(), candidates.end(), before);
    stats.maxCandidates = std::max(stats.maxCandidates, candidates.size());
  }

  void add(uint8_t side, Kind kind, uint32_t date, int16_t minute, const RecordId& item) {
    offer(row(side, kind, date, minute, item));
  }

  // Each day of each occurrence in [from, to] that belongs on `side`.
  void gatherEvents(uint8_t side, uint32_t from, uint32_t to) {
    const PVector<PimStore::Occurrence> occurrences = deviceOccurrences(store, from, to, times);
    stats.maxOccurrences = std::max(stats.maxOccurrences, occurrences.size());
    for (const PimStore::Occurrence& o : occurrences) {
      const ItemSummary* s = store.summary(o.item);
      if (s == nullptr || !inScope(*s)) continue;
      const bool allDay = s->is(ItemSummary::kAllDay) || o.startTime == ItemSummary::kNoTime;
      const uint32_t end = std::max(o.endDate, o.date);
      const int32_t count = daysBetween(o.date, end) + 1;
      for (uint32_t day = std::max(o.date, from); day <= std::min(end, to); day = addDays(day, 1)) {
        const int32_t index = daysBetween(o.date, day);
        // Later days of a timed event, and all-day ones, go at the top of the day.
        const int16_t minute = index == 0 && !allDay ? static_cast<int16_t>(o.startTime) : -1;
        // Today: an all-day event is ahead; a timed one is past once started,
        // and a day after its first has started.
        bool past = day < request.today;
        if (day == request.today) past = !allDay && (index > 0 || minute < request.nowMinute);
        if (past != (side == 0)) continue;
        TimelineRow r = row(side, Kind::Event, day, minute, o.item, static_cast<uint32_t>(index));
        r.occurrence = o.eventDate;
        r.dayIndex = static_cast<uint16_t>(std::min<int32_t>(index, UINT16_MAX));
        r.dayCount = static_cast<uint16_t>(std::min<int32_t>(count, UINT16_MAX));
        offer(r);
      }
    }
  }

  void gatherPast(uint32_t from, uint32_t to) {
    if (filter.pastEvents) gatherEvents(0, from, to);
    if (!filter.notes && !filter.completedTasks) return;
    const int64_t start = time.join(from, 0);
    const int64_t end = time.join(addDays(to, 1), 0) - 1;
    // Done tasks that are not notes, at their completion.
    if (filter.completedTasks) {
      for (const PimStore::TimedItem& t : timed(PimStore::kCompletedTime, start, end)) {
        const ItemSummary* s = store.summary(t.item);
        if (s == nullptr || s->has(kRoleNote) || !isDoneTask(*s) || s->completedAt != t.time || !inScope(*s)) continue;
        addPast(Kind::TaskDone, t);
      }
    }
    // Notes, once each (owner decisions 2026-12-11): a done task at the
    // later of its edit and completion; an event only as its occurrences.
    // With those rows hidden by the filter, the note shows at its last edit.
    const bool eventsShown = filter.pastEvents || filter.futureEvents;
    for (const PimStore::TimedItem& t :
         timed(PimStore::kCreatedTime | PimStore::kChangedTime | PimStore::kCompletedTime, start, end)) {
      const ItemSummary* s = store.summary(t.item);
      if (s == nullptr || !s->has(kRoleNote) || !inScope(*s)) continue;
      if (s->has(kRoleEvent) && eventsShown) continue;
      const bool done = isDoneTask(*s) && filter.completedTasks;
      if (!done && !filter.notes) continue;
      const int64_t latest = std::max(s->created, s->changed);
      if (t.time != (done ? std::max(latest, s->completedAt) : latest)) continue;  // its place is later
      addPast(done ? Kind::TaskDone : Kind::Note, t);
    }
  }

  PVector<PimStore::TimedItem> timed(uint8_t kinds, int64_t start, int64_t end) {
    size_t visited = 0;
    PVector<PimStore::TimedItem> out = store.itemsByTime(kinds, start, end, false, &visited);
    stats.timedVisited += visited;
    return out;
  }

  void addPast(Kind kind, const PimStore::TimedItem& t) {
    uint32_t date = 0;
    uint16_t minute = 0;
    time.split(t.time, date, minute);
    if (date > request.today) return;  // the clock was wrong when it was saved
    add(0, kind, date, static_cast<int16_t>(minute), t.item);
  }

  void gatherFuture(uint32_t from, uint32_t to) {
    if (filter.futureEvents) gatherEvents(1, from, to);
    if (!filter.dueTasks && !filter.birthdays) return;
    const int firstYear = static_cast<int>(from / 10000);
    const int lastYear = static_cast<int>(to / 10000);
    store.forEachItem([&](const ItemSummary& s) {
      if (filter.dueTasks && s.has(kRoleTask) && s.dueDate != 0 && inScope(s)) addDue(s, from, to);
      if (filter.birthdays && (s.birthday != 0 || s.anniversary != 0) && inScope(s)) {
        for (int year = firstYear; year <= lastYear; ++year) {
          addYearly(yearlyDate(s.birthday, year), Kind::Birthday, s.id, from, to);
          addYearly(yearlyDate(s.anniversary, year), Kind::Anniversary, s.id, from, to);
        }
      }
    });
  }

  // An open task on its due date, or on today with the date if that has
  // passed (owner decisions 2026-12-11). A repeating task's due date is the
  // store's missed date (the Calendar's rule) if there is one, else its next.
  void addDue(const ItemSummary& s, uint32_t from, uint32_t to) {
    uint32_t due = s.dueDate;
    if (s.is(ItemSummary::kRepeats)) {
      const PimStore::TaskDue repeat = repeatingDue(s.id);
      due = repeat.missed != 0 ? repeat.missed : repeat.next;
    } else if (s.is(ItemSummary::kDone)) {
      return;
    }
    if (due == 0) return;
    const bool overdue = due < request.today;
    const uint32_t date = overdue ? request.today : due;
    if (date < from || date > to) return;
    TimelineRow r = row(1, Kind::TaskDue, date, -1, s.id, overdue ? static_cast<uint32_t>(dayNumber(due)) : 0, overdue);
    r.dueDate = due;
    offer(r);
  }

  // Repeating tasks' dates, worked out once per page and sorted by ID.
  PVector<PimStore::RepeatingTask> repeating;
  bool repeatingRead = false;

  PimStore::TaskDue repeatingDue(const RecordId& id) {
    if (!repeatingRead) {
      repeating = store.repeatingTasksDue(request.today);
      std::sort(repeating.begin(), repeating.end(),
                [](const PimStore::RepeatingTask& a, const PimStore::RepeatingTask& b) { return a.task < b.task; });
      repeatingRead = true;
    }
    const auto it =
        std::lower_bound(repeating.begin(), repeating.end(), id,
                         [](const PimStore::RepeatingTask& r, const RecordId& key) { return r.task < key; });
    return it != repeating.end() && it->task == id ? it->due : PimStore::TaskDue{};
  }

  void addYearly(uint32_t date, Kind kind, const RecordId& item, uint32_t from, uint32_t to) {
    if (date != 0 && date >= from && date <= to && date >= request.today) add(1, kind, date, -1, item);
  }

  void finish(bool full) {
    if (!request.forward) std::reverse(picked.begin(), picked.end());
    page.rows.reserve(usedRows);
    uint32_t day = 0;
    for (const TimelineRow& row : picked) {
      if (row.key.date != day) {
        TimelineRow header;
        header.key = row.key;
        page.rows.push_back(header);
        day = row.key.date;
      }
      page.rows.push_back(row);
    }
    page.first = picked.empty() ? request.anchor : picked.front().key;
    page.last = picked.empty() ? request.anchor : picked.back().key;
    if (request.forward) {
      page.moreBefore = true;
      page.moreAfter = full || page.reachesNow;
    } else {
      page.moreAfter = true;
      page.moreBefore = full || page.reachesNow;
    }
  }
};

constexpr int kSubBits = 17;
constexpr int kOrderBits = 3;
constexpr int kMinuteBits = 11;
constexpr int kDayBits = 17;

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

bool TimelineKey::operator<(const TimelineKey& o) const {
  if (side != o.side) return side < o.side;
  if (date != o.date) return date < o.date;
  if (minute != o.minute) return minute < o.minute;
  if (order != o.order) return order < o.order;
  if (sub != o.sub) return sub < o.sub;
  return item < o.item;
}

bool TimelineKey::operator==(const TimelineKey& o) const {
  return side == o.side && date == o.date && minute == o.minute && order == o.order && sub == o.sub && item == o.item;
}

// Bits, high to low: side, day number + 1 (17), minute + 2 (11), order (3),
// sub (17). A real key has a date, so only Now packs to 0.
ScrollAnchor toAnchor(const TimelineKey& key) {
  if (key.date == 0) return ScrollAnchor{};
  int64_t t = key.side;
  t = (t << kDayBits) | ((dayNumber(key.date) + 1) & ((1 << kDayBits) - 1));
  t = (t << kMinuteBits) | ((key.minute + 2) & ((1 << kMinuteBits) - 1));
  t = (t << kOrderBits) | (key.order & ((1 << kOrderBits) - 1));
  t = (t << kSubBits) | std::min<uint32_t>(key.sub, (1u << kSubBits) - 1);
  ScrollAnchor anchor;
  anchor.item = key.item;
  anchor.time = t;
  return anchor;
}

TimelineKey fromAnchor(const ScrollAnchor& anchor) {
  int64_t t = anchor.time;
  if (t <= 0) return nowKey();
  TimelineKey key;
  key.sub = static_cast<uint32_t>(t & ((1 << kSubBits) - 1));
  t >>= kSubBits;
  key.order = static_cast<uint8_t>(t & ((1 << kOrderBits) - 1));
  t >>= kOrderBits;
  key.minute = static_cast<int16_t>((t & ((1 << kMinuteBits) - 1)) - 2);
  t >>= kMinuteBits;
  key.date = dateFromDay(static_cast<int32_t>(t & ((1 << kDayBits) - 1)) - 1);
  t >>= kDayBits;
  key.side = t != 0 ? 1 : 0;
  key.item = anchor.item;
  return key;
}

TimelineFilter timelineFilter(const HomeSettings& settings) {
  TimelineFilter filter = settings.timeline;
  filter.daysBack = std::min(filter.daysBack, kMaxTimelineDays);
  filter.daysAhead = std::min(filter.daysAhead, kMaxTimelineDays);
  return filter;
}

void buildTimelinePage(const PimStore& store, const EventTimes& times, const TimelineFilter& filter,
                       const TimelineRequest& request, TimelinePage& page, TimelineStats* stats) {
  page = TimelinePage{};
  TimelineStats local;
  TimelineStats& counts = stats != nullptr ? *stats : local;
  counts = TimelineStats{};
  if (request.today == 0) return;
  PageBuilder(store, times, filter, request, page, counts).build();
}

}  // namespace pim::ui
