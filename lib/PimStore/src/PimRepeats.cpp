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

void PimStore::skipDates(const RecordId& series, PVector<uint32_t>& out, uint32_t lower, uint32_t upper) const {
  const RepeatInfo* repeat = repeatOf(series);
  if (repeat != nullptr) {
    for (const uint32_t date : repeat->excluded) {
      if (date >= lower && date <= upper) out.push_back(date);
    }
  }
  replacedDates(series, out);
}

void PimStore::changedOccurrences(const RecordId& series, PVector<Occurrence>& out) const {
  auto incoming = linksTo.find(series);
  if (incoming == linksTo.end()) return;
  for (const RecordId& id : incoming->second) {
    const Link& link = links.at(id);
    const ItemSummary* c = summary(link.from);
    // One with a rule of its own is walked as a series (eventOccurrences()).
    if (link.type != static_cast<uint8_t>(LinkType::OccurrenceOf) || c == nullptr || !listed(*c) ||
        !c->has(kRoleEvent) || occurrenceLinkOf(link.from) != &link || repeatOf(link.from) != nullptr) {
      continue;
    }
    out.push_back(
        Occurrence{link.from, c->startDate, c->endDate, c->startTime, c->endTime, false, series, c->startDate});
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
        // Excluded dates outside the range can't match; leave them out.
        skipDates(s.id, skip, addDays(from, -static_cast<int32_t>(repeat->spanDays)), to);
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

void PimStore::visitOccurrences(const RecordId& event, uint32_t from, uint32_t to, OccurrenceVisit visit,
                                void* context) const {
  const ItemSummary* s = summary(event);
  if (s == nullptr || !s->has(kRoleEvent) || !listed(*s) || to < from) return;
  const RepeatInfo* repeat = repeatOf(event);
  if (repeat == nullptr) {
    const Link* series = occurrenceLinkOf(event);
    // A changed occurrence hides with its series while that is in the trash.
    if (series != nullptr && summary(series->to) != nullptr && !visible(series->to)) return;
    if (s->startDate <= to && from <= s->endDate) {
      visit(Occurrence{event, s->startDate, s->endDate, s->startTime, s->endTime, false,
                       series != nullptr ? series->to : RecordId{}, s->startDate},
            context);
    }
    return;
  }
  // Changed occurrences are few: gathered, then merged with the rule's dates.
  PVector<Occurrence> changed;
  changedOccurrences(event, changed);
  changed.erase(std::remove_if(changed.begin(), changed.end(),
                               [&](const Occurrence& o) { return o.date > to || o.endDate < from; }),
                changed.end());
  std::sort(changed.begin(), changed.end(), [](const Occurrence& a, const Occurrence& b) {
    return a.date != b.date ? a.date < b.date : a.item < b.item;
  });
  PVector<uint32_t> skip;
  skipDates(event, skip);
  size_t next = 0;
  bool going = true;
  forEachOccurrence(repeat->rule, repeat->start, repeat->spanDays, from, to, skip.data(), skip.size(),
                    [&](uint32_t date) {
                      while (going && next < changed.size() && changed[next].date <= date) {
                        going = visit(changed[next++], context);
                      }
                      if (going) {
                        going = visit(Occurrence{event, date, addDays(date, static_cast<int32_t>(repeat->spanDays)),
                                                 s->startTime, s->endTime, true, event, date},
                                      context);
                      }
                      return going;
                    });
  while (going && next < changed.size()) going = visit(changed[next++], context);
}

bool PimStore::lastOccurrence(const RecordId& event, uint32_t date, OccurrenceVisit accept, void* context,
                              Occurrence& out) const {
  const ItemSummary* s = summary(event);
  if (s == nullptr || !s->has(kRoleEvent) || !listed(*s) || date == 0) return false;
  const RepeatInfo* repeat = repeatOf(event);
  if (repeat == nullptr) {
    if (s->startDate > date) return false;
    struct Found {
      Occurrence* out;
      bool found;
    } found{&out, false};
    visitOccurrences(
        event, s->startDate, s->startDate,
        [](const Occurrence& o, void* ctx) {
          *static_cast<Found*>(ctx)->out = o;
          static_cast<Found*>(ctx)->found = true;
          return false;
        },
        &found);
    return found.found && accept(out, context);
  }
  // Latest first, exactly the reverse of visitOccurrences(): the changed
  // occurrences and the rule's dates not skipped, with the skip list and the
  // changed ones gathered once.
  PVector<Occurrence> changed;
  changedOccurrences(event, changed);
  std::sort(changed.begin(), changed.end(), [](const Occurrence& a, const Occurrence& b) {
    return a.date != b.date ? a.date > b.date : a.item > b.item;
  });
  PVector<uint32_t> skip;
  skipDates(event, skip);
  const auto ruleBefore = [&](uint32_t day) {
    uint32_t d = previousOccurrence(repeat->rule, repeat->start, day);
    while (d != 0 && std::find(skip.begin(), skip.end(), d) != skip.end()) {
      d = d > repeat->start ? previousOccurrence(repeat->rule, repeat->start, addDays(d, -1)) : 0;
    }
    return d;
  };
  size_t next = 0;
  while (next < changed.size() && changed[next].date > date) ++next;
  uint32_t ruleDate = ruleBefore(date);
  while (next < changed.size() || ruleDate != 0) {
    const bool takeChanged = next < changed.size() && changed[next].date > ruleDate;
    if (takeChanged) {
      out = changed[next++];
    } else {
      out = Occurrence{event,        ruleDate,   addDays(ruleDate, static_cast<int32_t>(repeat->spanDays)),
                       s->startTime, s->endTime, true,
                       event,        ruleDate};
      ruleDate = ruleDate > repeat->start ? ruleBefore(addDays(ruleDate, -1)) : 0;
    }
    if (accept(out, context)) return true;
  }
  return false;
}

bool PimStore::producesDate(const RecordId& series, uint32_t date) const {
  const RepeatInfo* repeat = repeatOf(series);
  if (repeat == nullptr || date == 0) return false;
  bool produced = false;
  PVector<uint32_t> skip;
  skipDates(series, skip);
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
    const uint32_t due = s.taskDueDate();
    if (due == 0) return;
    const RepeatInfo* repeat = repeatOf(s.id);
    if (repeat == nullptr) {
      if (due >= from && due <= to) out.push_back(DueTask{s.id, due, due, false});
      const bool carried = !s.is(ItemSummary::kDone) && due < today;
      if (carried && today >= from && today <= to) out.push_back(DueTask{s.id, due, today, false});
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
    if (s.isTask() && repeatOf(s.id) != nullptr) out.push_back(RepeatingTask{s.id, taskDue(s.id, today)});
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
