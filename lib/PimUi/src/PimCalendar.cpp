#include "PimCalendar.h"

#include <PimRecurrence.h>

#include <algorithm>

#include "PimDateFormat.h"

namespace pim::ui {

namespace {

uint32_t addMonths(const uint32_t date, const int months) {
  int year = static_cast<int>(date / 10000);
  int month = static_cast<int>(date / 100 % 100) - 1 + months;
  year += month >= 0 ? month / 12 : (month - 11) / 12;
  month = ((month % 12) + 12) % 12 + 1;
  const int day = std::min(static_cast<int>(date % 100), daysInMonth(year, month));
  return static_cast<uint32_t>(year * 10000 + month * 100 + day);
}

class DayView final : public CalendarView {
 public:
  constexpr DayView() = default;
  CalendarViewId id() const override { return CalendarViewId::Day; }
  DateRange range(const uint32_t date, Weekday) const override { return {date, date}; }
  uint32_t step(const uint32_t date, const int direction) const override { return addDays(date, direction); }
  void layout(const CalendarLayoutInput& in, CalendarLayout& out) const override { layoutDay(in, out); }
};

class WeekView final : public CalendarView {
 public:
  explicit constexpr WeekView(const CalendarViewId which) : which(which) {}
  CalendarViewId id() const override { return which; }
  DateRange range(const uint32_t date, const Weekday first) const override {
    const uint32_t start = startOfWeek(date, first);
    return {start, addDays(start, 6)};
  }
  uint32_t step(const uint32_t date, const int direction) const override { return addDays(date, 7 * direction); }
  void layout(const CalendarLayoutInput& in, CalendarLayout& out) const override {
    if (which == CalendarViewId::WeekGrid) {
      layoutWeekGrid(in, out);
    } else {
      layoutWeekBoxes(in, out);
    }
  }

 private:
  CalendarViewId which;
};

class MonthView final : public CalendarView {
 public:
  constexpr MonthView() = default;
  CalendarViewId id() const override { return CalendarViewId::Month; }
  // Whole weeks from the one holding the 1st to the one holding the last day.
  DateRange range(const uint32_t date, const Weekday first) const override {
    const uint32_t firstDay = date / 100 * 100 + 1;
    const int year = static_cast<int>(date / 10000);
    const int month = static_cast<int>(date / 100 % 100);
    const uint32_t lastDay = date / 100 * 100 + static_cast<uint32_t>(daysInMonth(year, month));
    return {startOfWeek(firstDay, first), addDays(startOfWeek(lastDay, first), 6)};
  }
  uint32_t step(const uint32_t date, const int direction) const override { return addMonths(date, direction); }
  void layout(const CalendarLayoutInput& in, CalendarLayout& out) const override { layoutMonth(in, out); }
};

static_assert(static_cast<uint8_t>(CalendarViewId::Month) == 3, "settings area 8 tag 4 stores ids 0-3");

constexpr DayView kDay;
constexpr WeekView kWeekGrid(CalendarViewId::WeekGrid);
constexpr WeekView kWeekBoxes(CalendarViewId::WeekBoxes);
constexpr MonthView kMonth;
constexpr const CalendarView* kViews[] = {&kDay, &kWeekGrid, &kWeekBoxes, &kMonth};
static_assert(sizeof(kViews) / sizeof(kViews[0]) == CalendarSettings::kViews, "the settings hold every view");

int order(const CalendarEntry& e) {
  if (e.timed()) return 4;
  switch (e.kind) {
    case CalendarEntry::Kind::Event:
      return 0;
    case CalendarEntry::Kind::Birthday:
    case CalendarEntry::Kind::Anniversary:
      return 1;
    default:
      return e.carried ? 2 : 3;
  }
}

}  // namespace

size_t calendarViewCount() { return sizeof(kViews) / sizeof(kViews[0]); }

const CalendarView& calendarViewAt(const size_t index) { return *kViews[std::min(index, calendarViewCount() - 1)]; }

const CalendarView& calendarView(const CalendarViewId id) {
  for (const CalendarView* view : kViews) {
    if (view->id() == id) return *view;
  }
  return kDay;
}

int weekNumber(const uint32_t weekStart) {
  const uint32_t fourthDay = addDays(weekStart, 3);
  // The Thursday of the ISO week holding it; that Thursday's year is the
  // ISO year, and its week is days since 1 January of that year / 7 + 1.
  const int32_t thursday = dayNumber(fourthDay) - weekdayOf(fourthDay) + 3;
  const uint32_t isoYear = dateFromDay(thursday) / 10000;
  return (thursday - dayNumber(isoYear * 10000 + 101)) / 7 + 1;
}

void CalendarDataSource::build(const PimStore& store, const DateRange range, const uint32_t today,
                               const RecordId& notebook) {
  all.clear();
  dayFirst.clear();
  shown = range;
  if (range.first == 0 || range.last < range.first) return;
  const int32_t firstDay = dayNumber(range.first);
  const uint32_t days = std::min<uint32_t>(static_cast<uint32_t>(dayNumber(range.last) - firstDay) + 1, kMaxDays);
  shown.last = addDays(range.first, static_cast<int32_t>(days) - 1);

  // The notebook and those below it, when one is shown.
  PVector<RecordId> scope;
  if (!isZeroId(notebook)) {
    scope.push_back(notebook);
    for (size_t i = 0; i < scope.size(); ++i) {
      for (const RecordId& child : store.childNotebooks(scope[i])) {
        // Synced moves can join notebooks in a loop: add each once.
        if (std::find(scope.begin(), scope.end(), child) == scope.end()) scope.push_back(child);
      }
    }
  }
  RecordId lastScoped{};
  bool lastInScope = true;
  const auto inScope = [&](const RecordId& id) {
    if (scope.empty()) return true;
    if (id != lastScoped) {
      const ItemSummary* s = store.summary(id);
      lastScoped = id;
      lastInScope = s && std::find(scope.begin(), scope.end(), store.notebookOf(*s)) != scope.end();
    }
    return lastInScope;
  };
  const auto add = [&](const uint32_t on, CalendarEntry entry) {
    if (on < shown.first || on > shown.last || !inScope(entry.item)) return;
    entry.day = static_cast<uint8_t>(dayNumber(on) - firstDay);
    all.push_back(entry);
  };
  // A series' occurrences come together, so remembering the last item
  // answers most repeats.
  RecordId lastMarked{};
  bool lastMark = false;
  const auto markOf = [&](const RecordId& id) {
    if (id != lastMarked) {
      const ItemSummary* s = store.summary(id);
      lastMarked = id;
      lastMark = (s && s->bodyLength > 0) || store.hasAttached(id);
    }
    return lastMark;
  };

  for (const PimStore::Occurrence& o : store.eventOccurrences(shown.first, shown.last)) {
    CalendarEntry e;
    e.kind = CalendarEntry::Kind::Event;
    e.item = o.item;
    e.series = o.series;
    e.date = o.date;
    e.endDate = std::max(o.endDate, o.date);
    e.startTime = o.startTime;
    e.endTime = o.endTime;
    e.repeating = o.repeating;
    e.marked = markOf(o.item);
    const uint32_t from = std::max(e.date, shown.first);
    const uint32_t to = std::min(e.endDate, shown.last);
    for (uint32_t d = from; d <= to; d = addDays(d, 1)) add(d, e);
  }

  for (const PimStore::DueTask& t : store.tasksDueBetween(shown.first, shown.last, today)) {
    const ItemSummary* s = store.summary(t.task);
    if (!s) continue;
    CalendarEntry e;
    e.kind = CalendarEntry::Kind::Task;
    e.item = t.task;
    e.date = e.endDate = t.date;
    e.repeating = t.repeating;
    e.done = s->is(ItemSummary::kDone) && !t.repeating;
    e.carried = t.shownOn != t.date;
    e.marked = markOf(t.task);
    add(t.shownOn, e);
  }

  // Birthdays and anniversaries show every year, without the year: 29
  // February is shown on the 28th in other years.
  const int firstYear = static_cast<int>(shown.first / 10000);
  const int lastYear = static_cast<int>(shown.last / 10000);
  store.forEachItem([&](const ItemSummary& s) {
    if (s.birthday == 0 && s.anniversary == 0) return;
    const uint16_t dates[] = {s.birthday, s.anniversary};
    for (int k = 0; k < 2; ++k) {
      const int month = dates[k] / 100;
      if (month < 1 || month > 12 || dates[k] % 100 == 0) continue;
      for (int year = firstYear; year <= lastYear; ++year) {
        const int day = std::min(dates[k] % 100, daysInMonth(year, month));
        CalendarEntry e;
        e.kind = k == 0 ? CalendarEntry::Kind::Birthday : CalendarEntry::Kind::Anniversary;
        e.item = s.id;
        e.date = e.endDate = static_cast<uint32_t>(year * 10000 + month * 100 + day);
        e.marked = markOf(s.id);
        add(e.date, e);
      }
    }
  });

  std::sort(all.begin(), all.end(), [&store](const CalendarEntry& a, const CalendarEntry& b) {
    if (a.day != b.day) return a.day < b.day;
    const int oa = order(a);
    const int ob = order(b);
    if (oa != ob) return oa < ob;
    if (a.startTime != b.startTime) return a.startTime < b.startTime;
    if (a.item != b.item) {
      // Entries come from live summaries, so both are there.
      const ItemSummary* sa = store.summary(a.item);
      const ItemSummary* sb = store.summary(b.item);
      if (sa->title != sb->title) return sa->title < sb->title;
      return a.item < b.item;
    }
    if (a.kind != b.kind) return a.kind < b.kind;
    return a.date < b.date;
  });
  dayFirst.reserve(days + 1);
  size_t next = 0;
  for (uint32_t i = 0; i <= days; ++i) {
    while (next < all.size() && all[next].day < i) ++next;
    dayFirst.push_back(static_cast<uint32_t>(next));
  }
}

size_t CalendarDataSource::firstOf(const uint32_t date) const {
  if (dayFirst.empty() || date < shown.first || date > shown.last) return all.size();
  return dayFirst[static_cast<size_t>(dayNumber(date) - dayNumber(shown.first))];
}

const CalendarEntry* CalendarDataSource::entries(const uint32_t date, size_t& count) const {
  count = 0;
  if (dayFirst.empty() || date < shown.first || date > shown.last) return nullptr;
  const auto index = static_cast<size_t>(dayNumber(date) - dayNumber(shown.first));
  count = dayFirst[index + 1] - dayFirst[index];
  return all.data() + dayFirst[index];
}

}  // namespace pim::ui
