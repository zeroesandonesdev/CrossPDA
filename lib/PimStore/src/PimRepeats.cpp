// Repeating events and tasks in the store (spec pim-recurrence, design D9).
#include <algorithm>

#include "PimStore.h"

namespace pim {

void PimStore::rememberRepeat(const Item& item) {
  repeats.erase(item.id);
  if (item.repeatRule.empty()) return;
  RepeatInfo info;
  // A rule this version can't read leaves the item as a single event or task.
  if (!parseRule(item.repeatRule.data(), item.repeatRule.size(), info.rule)) return;
  if (item.has(kRoleEvent) && item.startDate != 0) {
    info.start = item.startDate;
    const uint32_t end = item.endDate.value_or(item.startDate);
    info.spanDays = end > item.startDate ? static_cast<uint32_t>(dayNumber(end) - dayNumber(item.startDate)) : 0;
  } else if (item.has(kRoleTask) && item.dueDate) {
    info.start = *item.dueDate;
  } else {
    return;
  }
  info.lastHandled = item.lastHandled.value_or(0);
  info.excluded.assign(item.excludedDates.begin(), item.excludedDates.end());
  repeats[item.id] = std::move(info);
}

const PimStore::RepeatInfo* PimStore::repeatOf(const RecordId& id) const {
  auto it = repeats.find(id);
  return it == repeats.end() ? nullptr : &it->second;
}

const Link* PimStore::occurrenceLinkOf(const RecordId& changed) const {
  auto list = linksFrom.find(changed);
  if (list == linksFrom.end()) return nullptr;
  const Link* chosen = nullptr;
  for (const RecordId& id : list->second) {
    const Link& link = links.at(id);
    if (link.type == static_cast<uint8_t>(LinkType::OccurrenceOf) && (chosen == nullptr || link.id < chosen->id)) {
      chosen = &link;
    }
  }
  return chosen;
}

// Dates of a series replaced by changed occurrences. A trashed changed
// occurrence still replaces its date: the occurrence is in the trash.
void PimStore::replacedDates(const RecordId& series, PVector<uint32_t>& out) const {
  auto list = linksTo.find(series);
  if (list == linksTo.end()) return;
  for (const RecordId& id : list->second) {
    const Link& link = links.at(id);
    if (link.type == static_cast<uint8_t>(LinkType::OccurrenceOf) && summary(link.from) != nullptr &&
        occurrenceLinkOf(link.from) == &link) {
      out.push_back(link.originalDate);
    }
  }
}

PVector<PimStore::Occurrence> PimStore::eventOccurrences(uint32_t from, uint32_t to, const Hidden hidden) const {
  PVector<Occurrence> out;
  PVector<uint32_t> skip;  // reused for every series
  forEachItem(
      [&](const ItemSummary& s) {
        if (!s.has(kRoleEvent)) return;
        const RepeatInfo* repeat = repeatOf(s.id);
        if (repeat == nullptr) {
          const Link* series = occurrenceLinkOf(s.id);
          // A changed occurrence hides with its series while that is in the trash.
          if (series != nullptr && summary(series->to) != nullptr && !visible(series->to, hidden)) return;
          if (s.startDate <= to && from <= s.endDate) {
            out.push_back(Occurrence{s.id, s.startDate, s.endDate, s.startTime, s.endTime, false,
                                     series != nullptr ? series->to : RecordId{}, s.startDate});
          }
          return;
        }
        skip.clear();
        replacedDates(s.id, skip);
        // Excluded dates outside the range can't match; leave them out.
        const uint32_t lower = addDays(from, -static_cast<int32_t>(repeat->spanDays));
        for (uint32_t date : repeat->excluded) {
          if (date >= lower && date <= to) skip.push_back(date);
        }
        forEachOccurrence(repeat->rule, repeat->start, repeat->spanDays, from, to, skip.data(), skip.size(),
                          [&](uint32_t date) {
                            out.push_back(Occurrence{s.id, date, addDays(date, static_cast<int32_t>(repeat->spanDays)),
                                                     s.startTime, s.endTime, true, s.id, date});
                            return true;
                          });
      },
      hidden);
  std::sort(out.begin(), out.end(), [](const Occurrence& a, const Occurrence& b) {
    if (a.date != b.date) return a.date < b.date;
    if (a.startTime != b.startTime) return a.startTime < b.startTime;
    return a.item < b.item;
  });
  return out;
}

bool PimStore::producesDate(const RecordId& series, uint32_t date) const {
  const RepeatInfo* repeat = repeatOf(series);
  if (repeat == nullptr || date == 0) return false;
  bool produced = false;
  PVector<uint32_t> skip(repeat->excluded.begin(), repeat->excluded.end());
  replacedDates(series, skip);
  forEachOccurrence(repeat->rule, repeat->start, 0, date, date, skip.data(), skip.size(), [&](uint32_t d) {
    produced = d == date;
    return false;
  });
  return produced;
}

bool PimStore::deleteOccurrence(const RecordId& series, uint32_t date) {
  if (repeatOf(series) == nullptr) return false;
  // A changed occurrence on that date goes; deleting it excludes the date.
  auto list = linksTo.find(series);
  if (list != linksTo.end()) {
    for (const RecordId& id : list->second) {
      const Link& link = links.at(id);
      if (link.type == static_cast<uint8_t>(LinkType::OccurrenceOf) && link.originalDate == date &&
          summary(link.from) != nullptr) {
        return deleteItem(link.from);  // deleteItem copies the ID before this link goes
      }
    }
  }
  // Only a date the series gives: a bad excluded date would fail validation
  // and block every later edit of the series.
  if (!producesDate(series, date)) return false;
  Item item;
  if (!readItem(series, true, item)) return false;
  item.excludedDates.push_back(date);
  item.changed = now();
  return writeItem(item, false);
}

bool PimStore::occurrenceTemplate(const RecordId& series, uint32_t date, Item& out) {
  const RepeatInfo* repeat = repeatOf(series);
  if (repeat == nullptr || !summary(series)->has(kRoleEvent) || !readItem(series, true, out)) return false;
  out.id = RecordId{};
  out.roles = kRoleEvent;  // a changed occurrence is a separate event
  normaliseItem(out);
  out.startDate = date;
  if (out.endDate) out.endDate = addDays(date, static_cast<int32_t>(repeat->spanDays));
  out.repeatRule.clear();
  out.excludedDates.clear();
  out.unknown.clear();
  return true;
}

bool PimStore::changeOccurrence(const RecordId& series, uint32_t date, Item& changed) {
  const RepeatInfo* repeat = repeatOf(series);
  if (repeat == nullptr || !visible(series, Hidden::Include)) return false;
  // `date` must be an occurrence the series still produces.
  if (!producesDate(series, date) || !changed.repeatRule.empty() || !changed.has(kRoleEvent)) return false;
  changed.roles = kRoleEvent;  // a changed occurrence is only an event
  Item source;                 // for the save hook: only the words the change adds are new
  const bool hasSource = itemSaved && getItem(series, source);
  if (!createItem(changed, hasSource ? &source : nullptr)) return false;
  Link link;
  link.id = newRecordId(random);
  link.from = changed.id;
  link.to = series;
  link.type = static_cast<uint8_t>(LinkType::OccurrenceOf);
  link.originalDate = date;
  if (writeLink(link)) return true;
  deleteItem(changed.id, true);  // don't leave a stray copy beside the series
  return false;
}

bool PimStore::shiftOccurrences(const RecordId& series, const std::function<uint32_t(uint32_t)>& move) {
  if (repeatOf(series) == nullptr) return false;
  auto list = linksTo.find(series);
  if (list == linksTo.end()) return true;
  PVector<Link> moved;  // copied: writeLink changes the index being read
  for (const RecordId& id : list->second) {
    const Link& link = links.at(id);
    if (link.type == static_cast<uint8_t>(LinkType::OccurrenceOf)) moved.push_back(link);
  }
  for (Link& link : moved) {
    const uint32_t date = move(link.originalDate);
    if (date == link.originalDate) continue;
    link.originalDate = date;
    if (!writeLink(link)) return false;
  }
  return true;
}

PimStore::TaskDue PimStore::taskDue(const RecordId& task, uint32_t today) const {
  TaskDue due;
  const ItemSummary* s = summary(task);
  const RepeatInfo* repeat = repeatOf(task);
  if (s == nullptr || repeat == nullptr || !s->has(kRoleTask) || today == 0) return due;
  // Only the latest missed date counts; earlier ones are dropped (spec).
  const uint32_t yesterday = addDays(today, -1);
  const uint32_t missed = previousOccurrence(repeat->rule, repeat->start, yesterday);
  if (missed > repeat->lastHandled) due.missed = missed;
  const uint32_t after = repeat->lastHandled >= today ? addDays(repeat->lastHandled, 1) : today;
  due.next = nextOccurrence(repeat->rule, repeat->start, after);
  return due;
}

PVector<PimStore::DueTask> PimStore::tasksDueBetween(uint32_t from, uint32_t to, uint32_t today) const {
  PVector<DueTask> out;
  if (from == 0 || to < from) return out;
  forEachItem([&](const ItemSummary& s) {
    if (!s.has(kRoleTask) || s.dueDate == 0) return;
    const RepeatInfo* repeat = repeatOf(s.id);
    if (repeat == nullptr) {
      if (s.dueDate >= from && s.dueDate <= to) out.push_back(DueTask{s.id, s.dueDate, s.dueDate, false});
      const bool carried = !s.is(ItemSummary::kDone) && s.dueDate < today;
      if (carried && today >= from && today <= to) out.push_back(DueTask{s.id, s.dueDate, today, false});
      return;
    }
    uint32_t first = repeat->lastHandled >= from ? addDays(repeat->lastHandled, 1) : from;
    if (today != 0 && first < today) {
      // Before today only the latest missed date counts (spec pim-recurrence).
      const uint32_t missed = taskDue(s.id, today).missed;
      if (missed >= first && missed <= to) out.push_back(DueTask{s.id, missed, missed, true});
      first = today;
    }
    forEachOccurrence(repeat->rule, repeat->start, 0, first, to, nullptr, 0, [&](const uint32_t date) {
      out.push_back(DueTask{s.id, date, date, true});
      return true;
    });
  });
  return out;
}

PVector<PimStore::RepeatingTask> PimStore::repeatingTasksDue(uint32_t today) const {
  PVector<RepeatingTask> out;
  forEachItem([&](const ItemSummary& s) {
    if (s.has(kRoleTask) && repeatOf(s.id) != nullptr) out.push_back(RepeatingTask{s.id, taskDue(s.id, today)});
  });
  return out;
}

bool PimStore::handleTaskOccurrence(const RecordId& task, uint32_t today, bool completed) {
  const TaskDue due = taskDue(task, today);
  const uint32_t target = due.missed != 0 ? due.missed : due.next;
  if (target == 0) return false;
  Item item;
  if (!readItem(task, true, item)) return false;
  item.lastHandled = target;
  item.changed = now();
  if (completed) item.completedAt = item.changed;
  return writeItem(item, false);
}

}  // namespace pim
