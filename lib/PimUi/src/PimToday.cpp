#include "PimToday.h"

#include <PimRecurrence.h>

#include <algorithm>

#include "PimCalendar.h"

namespace pim::ui {

namespace {

// Above the timeline key's 49 bits (PimTimeline.cpp).
constexpr int64_t kPageBit = int64_t{1} << 56;     // a timeline page, not Now
constexpr int64_t kForwardBit = int64_t{1} << 57;  // built going forward
constexpr int64_t kKeyMask = (int64_t{1} << 56) - 1;

}  // namespace

ScrollAnchor toAnchor(const TodayPlace& place) {
  if (place.now) return ScrollAnchor{};
  ScrollAnchor anchor = toAnchor(place.anchor);
  anchor.time |= kPageBit | (place.forward ? kForwardBit : 0);
  return anchor;
}

TodayPlace todayPlace(const ScrollAnchor& anchor) {
  TodayPlace place;
  if (anchor.time <= 0 || !(anchor.time & kPageBit)) return place;
  place.now = false;
  place.forward = (anchor.time & kForwardBit) != 0;
  ScrollAnchor key = anchor;
  key.time &= kKeyMask;
  place.anchor = fromAnchor(key);
  return place;
}

namespace {

// Keeps the `limit` first of what is offered, in `before` order, as items
// are visited.
template <typename T, typename Before>
void keepFirst(PVector<T>& kept, const size_t limit, const T& value, Before before) {
  if (limit == 0) return;
  if (kept.size() == limit && !before(value, kept.back())) return;
  kept.insert(std::upper_bound(kept.begin(), kept.end(), value, before), value);
  if (kept.size() > limit) kept.pop_back();
}

}  // namespace

size_t scheduleEntries(const PimStore& store, const uint32_t today, const uint8_t days, const size_t limit,
                       PVector<WidgetEntry>& out, const EventTimes& times) {
  out.clear();
  if (today == 0) return 0;
  const uint8_t span = std::clamp<uint8_t>(days, 1, kMaxScheduleDays);
  CalendarDataSource source;
  source.build(store, DateRange{today, addDays(today, span - 1)}, today, CalendarMode::Events, times);
  size_t total = 0;
  PVector<WidgetEntry> day;
  for (uint8_t d = 0; d < span; ++d) {
    const uint32_t date = addDays(today, d);
    size_t count = 0;
    const CalendarEntry* entries = source.entries(date, count);
    day.clear();
    for (size_t i = 0; i < count; ++i) {
      const CalendarEntry& e = entries[i];
      if (e.kind != CalendarEntry::Kind::Event) continue;
      WidgetEntry entry;
      entry.kind = WidgetEntry::Kind::Event;
      entry.item = e.item;
      entry.date = e.date;
      entry.occurrence = e.occurrence;
      entry.day = date;
      entry.dayCount = static_cast<uint16_t>(dayNumber(e.endDate) - dayNumber(e.date) + 1);
      if (e.date == date) entry.minute = e.startTime;  // timed on its first day only
      day.push_back(entry);
    }
    // The Calendar lists every multi-day event untimed; the timeline puts its
    // first day at its start.
    std::stable_sort(day.begin(), day.end(), [](const WidgetEntry& a, const WidgetEntry& b) {
      const int ta = a.minute == ItemSummary::kNoTime ? -1 : a.minute;
      const int tb = b.minute == ItemSummary::kNoTime ? -1 : b.minute;
      return ta < tb;
    });
    total += day.size();
    for (const WidgetEntry& entry : day) {
      if (out.size() >= limit) break;
      out.push_back(entry);
    }
  }
  return total;
}

size_t dueTaskEntries(const PimStore& store, const uint32_t today, const DueTasksShown shown, const size_t limit,
                      PVector<WidgetEntry>& out) {
  out.clear();
  if (today == 0) return 0;
  // Today's tasks with the overdue ones carried to today, as the Calendar's
  // Tasks mode lists them: the oldest carried first.
  CalendarDataSource source;
  const FixedOffsetTime unused;  // tasks only: no event times
  source.build(store, DateRange{today, today}, today, CalendarMode::Tasks, EventTimes(unused, nullptr));
  size_t count = 0;
  const CalendarEntry* entries = source.entries(today, count);
  size_t total = 0;
  for (size_t i = 0; i < count; ++i) {
    const CalendarEntry& e = entries[i];
    if (e.done || (e.carried && shown == DueTasksShown::Today)) continue;
    ++total;
    if (out.size() >= limit) continue;
    WidgetEntry entry;
    entry.kind = WidgetEntry::Kind::Task;
    entry.item = e.item;
    entry.date = e.date;
    out.push_back(entry);
  }
  if (shown != DueTasksShown::AllOpen) return total;
  // Later open tasks by due date, then undated ones by title: only the
  // places left are kept.
  struct Later {
    uint32_t due;  // 0: undated, after every dated one
    const ItemSummary* item;
  };
  const auto before = [](const Later& a, const Later& b) {
    if ((a.due == 0) != (b.due == 0)) return a.due != 0;
    if (a.due != b.due) return a.due < b.due;
    if (a.due == 0 && a.item->title != b.item->title) return a.item->title < b.item->title;
    return a.item->id < b.item->id;
  };
  const size_t room = limit > out.size() ? limit - out.size() : 0;
  PVector<Later> kept;
  kept.reserve(room + 1);
  store.forEachItem([&](const ItemSummary& item) {
    if (!item.has(kRoleTask) || item.is(ItemSummary::kDone)) return;
    uint32_t due = item.dueDate;
    if (item.is(ItemSummary::kRepeats)) {
      const PimStore::TaskDue next = store.taskDue(item.id, today);
      if (next.missed != 0) return;  // listed on today
      due = next.next;
    }
    if (due != 0 && due <= today) return;  // listed above
    ++total;
    keepFirst(kept, room, Later{due, &item}, before);
  });
  for (const Later& later : kept) {
    WidgetEntry entry;
    entry.kind = WidgetEntry::Kind::Task;
    entry.item = later.item->id;
    entry.date = later.due;
    out.push_back(entry);
  }
  return total;
}

size_t recentNoteEntries(const PimStore& store, const size_t limit, PVector<WidgetEntry>& out) {
  out.clear();
  struct Recent {
    int64_t time;
    RecordId item;
  };
  const auto newer = [](const Recent& a, const Recent& b) {
    return a.time != b.time ? a.time > b.time : a.item < b.item;
  };
  PVector<Recent> kept;
  kept.reserve(limit + 1);
  size_t total = 0;
  store.forEachItem([&](const ItemSummary& item) {
    if (!item.has(kRoleNote)) return;
    ++total;
    keepFirst(kept, limit, Recent{std::max(item.created, item.changed), item.id}, newer);
  });
  out.reserve(kept.size());
  for (const Recent& recent : kept) {
    WidgetEntry entry;
    entry.kind = WidgetEntry::Kind::Note;
    entry.item = recent.item;
    out.push_back(entry);
  }
  return total;
}

size_t birthdayEntries(const PimStore& store, const uint32_t today, const size_t limit, PVector<WidgetEntry>& out) {
  out.clear();
  if (today == 0) return 0;
  constexpr int kDays = 7;
  CalendarDataSource source;
  const FixedOffsetTime unused;  // birthdays only: no event times
  source.build(store, DateRange{today, addDays(today, kDays - 1)}, today, CalendarMode::Events,
               EventTimes(unused, nullptr));
  size_t total = 0;
  for (int d = 0; d < kDays; ++d) {
    const uint32_t date = addDays(today, d);
    size_t count = 0;
    const CalendarEntry* entries = source.entries(date, count);
    for (size_t i = 0; i < count; ++i) {
      const CalendarEntry::Kind kind = entries[i].kind;
      if (kind != CalendarEntry::Kind::Birthday && kind != CalendarEntry::Kind::Anniversary) continue;
      ++total;
      if (out.size() >= limit) continue;
      WidgetEntry entry;
      entry.kind = kind == CalendarEntry::Kind::Birthday ? WidgetEntry::Kind::Birthday : WidgetEntry::Kind::Anniversary;
      entry.item = entries[i].item;
      entry.date = date;
      entry.day = date;
      out.push_back(entry);
    }
  }
  return total;
}

RowMark timelineMark(const TimelineRow& row) {
  switch (row.kind) {
    case TimelineRow::Kind::Event:
      return RowMark::Event;
    case TimelineRow::Kind::Birthday:
      return RowMark::Birthday;
    case TimelineRow::Kind::Anniversary:
      return RowMark::Anniversary;
    case TimelineRow::Kind::TaskDue:
      return row.dueDate != 0 && row.dueDate < row.key.date ? RowMark::TaskOverdue : RowMark::TaskOpen;
    case TimelineRow::Kind::TaskDone:
      return RowMark::TaskDone;
    case TimelineRow::Kind::Note:
      return RowMark::Note;
    case TimelineRow::Kind::DayHeader:
      break;
  }
  return RowMark::None;
}

RowWhen timelineWhen(const TimelineRow& row) {
  RowWhen when;
  const int16_t minute = row.key.minute;
  switch (row.kind) {
    case TimelineRow::Kind::Event:
      if (row.dayCount > 1 && (row.dayIndex > 0 || minute < 0)) {
        when.kind = RowWhen::Kind::DayOf;
        when.dayIndex = row.dayIndex;
        when.dayCount = row.dayCount;
      } else if (minute < 0) {
        when.kind = RowWhen::Kind::AllDay;
      } else {
        when.kind = RowWhen::Kind::Time;
        when.minute = static_cast<uint16_t>(minute);
      }
      break;
    case TimelineRow::Kind::TaskDue:
      if (row.dueDate != 0 && row.dueDate < row.key.date) {  // overdue, on today
        when.kind = RowWhen::Kind::Date;
        when.date = row.dueDate;
      }
      break;
    case TimelineRow::Kind::TaskDone:
    case TimelineRow::Kind::Note:
      if (minute >= 0) {
        when.kind = RowWhen::Kind::Time;
        when.minute = static_cast<uint16_t>(minute);
      }
      break;
    default:  // headers, birthdays and anniversaries: the header gives the day
      break;
  }
  return when;
}

RowMark widgetMark(const WidgetEntry& entry, const uint32_t today) {
  switch (entry.kind) {
    case WidgetEntry::Kind::Event:
      return RowMark::Event;
    case WidgetEntry::Kind::Birthday:
      return RowMark::Birthday;
    case WidgetEntry::Kind::Anniversary:
      return RowMark::Anniversary;
    case WidgetEntry::Kind::Task:
      return entry.date != 0 && entry.date < today ? RowMark::TaskOverdue : RowMark::TaskOpen;
    case WidgetEntry::Kind::Note:
      return RowMark::Note;
    case WidgetEntry::Kind::Notebook:
      break;
  }
  return RowMark::None;
}

RowWhen widgetWhen(const WidgetEntry& entry, const uint32_t today) {
  RowWhen when;
  switch (entry.kind) {
    case WidgetEntry::Kind::Event: {
      const bool otherDay = entry.day != today;  // a schedule of several days
      when.date = entry.day;
      if (entry.dayCount > 1 && entry.minute == ItemSummary::kNoTime) {
        when.kind = otherDay ? RowWhen::Kind::Date : RowWhen::Kind::DayOf;
        when.dayIndex = static_cast<uint16_t>(dayNumber(entry.day) - dayNumber(entry.date));
        when.dayCount = entry.dayCount;
      } else if (entry.minute == ItemSummary::kNoTime) {
        when.kind = otherDay ? RowWhen::Kind::Date : RowWhen::Kind::AllDay;
      } else {
        when.kind = otherDay ? RowWhen::Kind::DateTime : RowWhen::Kind::Time;
        when.minute = entry.minute;
      }
      break;
    }
    case WidgetEntry::Kind::Task:
      if (entry.date != 0 && entry.date != today) {
        when.kind = RowWhen::Kind::Date;
        when.date = entry.date;
      }
      break;
    case WidgetEntry::Kind::Birthday:
    case WidgetEntry::Kind::Anniversary:
      when.kind = RowWhen::Kind::Date;
      when.date = entry.day;
      break;
    default:
      break;
  }
  return when;
}

bool singleLineWidget(const WidgetKind widget) {
  return widget == WidgetKind::DateClock || widget == WidgetKind::Reading || widget == WidgetKind::QuickNote;
}

size_t layoutNowBlock(const WidgetKind* widgets, const uint16_t* entries, const size_t count, const size_t maxLines,
                      NowLine* out) {
  // Each widget that fits gets its first line.
  const size_t fitting = std::min(count, maxLines);
  constexpr size_t kMaxWidgets = 32;
  uint16_t shown[kMaxWidgets] = {};
  const size_t widgetCount = std::min(fitting, kMaxWidgets);
  size_t left = maxLines - widgetCount;
  // Then one entry each, top widget first, until the lines run out.
  bool gave = true;
  while (left > 0 && gave) {
    gave = false;
    for (size_t i = 0; i < widgetCount && left > 0; ++i) {
      if (singleLineWidget(widgets[i]) || shown[i] >= entries[i]) continue;
      ++shown[i];
      --left;
      gave = true;
    }
  }
  size_t lines = 0;
  for (size_t i = 0; i < widgetCount; ++i) {
    NowLine line;
    line.widget = widgets[i];
    if (singleLineWidget(widgets[i])) {
      out[lines++] = line;
      continue;
    }
    line.kind = NowLine::Kind::Heading;
    line.more = static_cast<uint16_t>(entries[i] - shown[i]);
    out[lines++] = line;
    for (uint16_t e = 0; e < shown[i]; ++e) {
      NowLine entry;
      entry.widget = widgets[i];
      entry.kind = NowLine::Kind::Entry;
      entry.entry = e;
      out[lines++] = entry;
    }
  }
  return lines;
}

}  // namespace pim::ui
