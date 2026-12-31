// The one-time tidy of tasks-without-notebooks (design D4;
// docs/pim-record-format.md, "The one-time tidy").
#include <algorithm>

#include "PimStore.h"

namespace pim {

namespace {

constexpr uint8_t kMixRoles = kRoleNote | kRoleContact;

bool mixed(const uint8_t roles) { return (roles & kRoleTask) != 0 && (roles & kMixRoles) != 0; }

RecordId flipped(RecordId id, const unsigned mask) {
  id[0] = static_cast<uint8_t>(id[0] ^ mask);
  return id;
}

// Copies `from`'s raw fields with tags in [first, last] to `to`, in place of its own.
void copyRaw(const Item& from, Item& to, const uint16_t first, const uint16_t last) {
  const auto inRange = [&](const RawField& f) { return f.tag >= first && f.tag <= last; };
  to.unknown.erase(std::remove_if(to.unknown.begin(), to.unknown.end(), inRange), to.unknown.end());
  for (const RawField& f : from.unknown) {
    if (inRange(f)) to.unknown.push_back(f);
  }
}

// copyTask and copyEvent: keep in step with the role fields in Item (PimItem.h).
void copyTask(const Item& from, Item& to) {
  to.dueDate = from.dueDate;
  to.priority = from.priority;
  to.done = from.done;
  to.completedAt = from.completedAt;
  to.floating = from.floating;
  to.lastHandled = from.lastHandled;
  copyRaw(from, to, 512, 767);
}

void copyEvent(const Item& from, Item& to) {
  to.allDay = from.allDay;
  to.startDate = from.startDate;
  to.startTime = from.startTime;
  to.endDate = from.endDate;
  to.endTime = from.endTime;
  to.timeZone = from.timeZone;
  to.location = from.location;
  to.alarms = from.alarms;
  copyRaw(from, to, 768, 1023);
}

void copyRepeat(const Item& from, Item& to) {
  to.repeatRule = from.repeatRule;
  to.excludedDates = from.excludedDates;
}

bool sameRaw(const PVector<RawField>& a, const PVector<RawField>& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i].tag != b[i].tag || a[i].value != b[i].value) return false;
  }
  return true;
}

bool sameLink(const Link& a, const Link& b) {
  return a.from == b.from && a.to == b.to && a.type == b.type && a.position == b.position &&
         a.originalDate == b.originalDate && sameRaw(a.unknown, b.unknown);
}

// `item` encodes to the fields of `stored` (an encoded item), tag 4 aside.
bool sameFields(const Entry& stored, const Item& item) {
  Entry next;
  if (!encodeItem(item, next)) return false;
  size_t i = 0;
  size_t j = 0;
  for (;;) {
    while (i < stored.fields.size() && stored.fields[i].tag == 4) ++i;
    while (j < next.fields.size() && next.fields[j].tag == 4) ++j;
    if (i == stored.fields.size() || j == next.fields.size())
      return i == stored.fields.size() && j == next.fields.size();
    if (stored.fields[i].tag != next.fields[j].tag || stored.fields[i].value != next.fields[j].value) return false;
    ++i;
    ++j;
  }
}

// A new task for mixed item `x`: what both keep (title, private, trash,
// source and tags 32-36).
void startTask(const Item& x, const RecordId& id, const int64_t created, Item& y) {
  y.id = id;
  y.title = x.title;
  y.isPrivate = x.isPrivate;
  y.trashedAt = x.trashedAt;
  y.sourceKind = x.sourceKind;
  y.sourceFrom = x.sourceFrom;
  y.sourceDate = x.sourceDate;
  y.sourceReference = x.sourceReference;
  copyRaw(x, y, 32, 36);
  y.created = created;
}

}  // namespace

namespace {
bool needsClear(const ItemSummary& s) { return !mixed(s.roles) && dropsNotebook(s.roles) && !isZeroId(s.notebook); }
}  // namespace

PVector<PimStore::TidyStep> PimStore::tidyWork() const {
  // Every item, trashed and hidden private ones too. Counted first, so the
  // list is allocated once at its size.
  size_t count = 0;
  for (const auto& entry : items) count += mixed(entry.second.roles) || needsClear(entry.second) ? 1 : 0;
  PVector<TidyStep> work;
  if (count == 0) return work;
  work.reserve(count);
  // Splits first: a reused task gets tag 6 zero in the split's write, so its
  // clear then writes nothing.
  for (const auto& entry : items) {
    if (mixed(entry.second.roles)) work.push_back({entry.first, TidyStep::Split});
  }
  for (const auto& entry : items) {
    if (needsClear(entry.second)) work.push_back({entry.first, TidyStep::ClearNotebook});
  }
  return work;
}

RecordId PimStore::workedOutId(const RecordId& base, unsigned first, const uint8_t type, const RecordId& linkTo,
                               const uint8_t linkType) const {
  for (unsigned mask = first; mask < 256; mask += 2) {
    const RecordId id = flipped(base, mask);
    const LogSlot* slot = log.find(id);
    if (slot == nullptr) return id;
    if (slot->flags != 0 || slot->type != type) continue;  // a marker or another record type
    if (type == kTypeItem) {
      const ItemSummary* s = summary(id);
      if (s != nullptr && s->has(kRoleTask) && !mixed(s->roles)) return id;  // a task: reused
    } else {
      auto it = links.find(id);
      if (it != links.end() && it->second.type == linkType && it->second.to == linkTo) return id;
    }
  }
  return RecordId{};
}

bool PimStore::writeTidyLink(Link& link, const RecordId& base, const unsigned first) {
  const RecordId id = workedOutId(base, first, kTypeLink, link.to, link.type);
  if (isZeroId(id)) return false;
  link.id = id;
  auto held = links.find(id);
  if (held != links.end() && sameLink(held->second, link)) return true;
  return writeLink(link);
}

bool PimStore::clearNotebookField(const RecordId& id) {
  auto held = items.find(id);
  if (held == items.end() || !dropsNotebook(held->second.roles) || isZeroId(held->second.notebook)) return true;
  const LogSlot* slot = log.find(id);
  Entry entry;
  if (slot == nullptr || !log.readEntry(*slot, entry)) return false;
  // On the stored entry, not decoded and encoded again: every other field
  // stays as it is, odd values included, so only tag 6 gets a new stamp.
  for (Field& f : entry.fields) {
    if (f.tag == 6) f.value.assign(16, 0);
  }
  if (!appendStamped(entry)) return false;
  ++contentWrites;
  held->second.notebook = RecordId{};
  return true;
}

bool PimStore::tidyStep(const TidyStep& step) {
  error = ItemError::None;
  if (step.kind == TidyStep::ClearNotebook) return clearNotebookField(step.id);
  Item x;
  if (!readItem(step.id, true, x)) return true;  // gone since the list was made
  if (!mixed(x.roles)) return true;
  const bool hasEvent = x.has(kRoleEvent);
  const bool hasRepeat = !x.repeatRule.empty() || !x.excludedDates.empty();

  // 1. The task: written new, or a task left by an earlier run reused.
  const RecordId yid = workedOutId(x.id, 0x01, kTypeItem, RecordId{}, 0);
  if (isZeroId(yid)) return false;
  Item y;
  Entry stored;  // a reused task's fields, so an unchanged one isn't written
  const bool reused = readItem(yid, true, y);
  if (reused) {
    if (!encodeItem(y, stored)) return false;
  } else if (log.find(yid) != nullptr) {
    return false;  // a task there that couldn't be read: left for the next run
  } else {
    startTask(x, yid, now(), y);
  }
  y.roles |= kRoleTask;
  copyTask(x, y);
  if (hasEvent) {
    y.roles |= kRoleEvent;
    copyEvent(x, y);
    copyRepeat(x, y);
  } else {
    // Without X's event, the repeat needs a start on the task: its event or
    // its due date. A reused task keeps its own repeat otherwise.
    const bool repeatHasStart = y.has(kRoleEvent) || y.dueDate.has_value();
    if (reused ? hasRepeat && repeatHasStart : repeatHasStart) copyRepeat(x, y);
  }
  normaliseItem(y);  // tag 6 zero, as every task
  if (!reused || !sameFields(stored, y)) {
    y.changed = now();
    if (!writeItem(y, false)) return false;
  }

  // 2. The links, each at an ID worked out from X or from the link copied.
  bool ok = true;
  Link attached;
  attached.from = yid;
  attached.to = x.id;
  attached.type = static_cast<uint8_t>(LinkType::Attached);
  ok = writeTidyLink(attached, x.id, 0x02) && ok;
  PVector<RecordId> touching;
  for (const auto* index : {&linksFrom, &linksTo}) {
    auto list = index->find(x.id);
    if (list != index->end()) touching.insert(touching.end(), list->second.begin(), list->second.end());
  }
  std::sort(touching.begin(), touching.end());
  touching.erase(std::unique(touching.begin(), touching.end()), touching.end());
  for (const RecordId& id : touching) {
    auto it = links.find(id);
    if (it == links.end()) continue;
    Link link = it->second;
    const bool subtask = link.type == static_cast<uint8_t>(LinkType::SubtaskOf);
    const bool occurrence = link.type == static_cast<uint8_t>(LinkType::OccurrenceOf) && link.to == x.id && hasEvent;
    if (subtask || occurrence) {
      if (link.from == x.id) link.from = yid;
      if (link.to == x.id) link.to = yid;
      ok = writeLink(link) && ok;
    } else if ((link.type == static_cast<uint8_t>(LinkType::HasTag) ||
                link.type == static_cast<uint8_t>(LinkType::InProject)) &&
               link.from == x.id && linkBetween(yid, link.to, static_cast<LinkType>(link.type)) == nullptr) {
      link.from = yid;
      ok = writeTidyLink(link, id, 0x01) && ok;
    }
  }
  if (!ok) return false;  // X stays mixed; the next run finishes

  // 3. Last, X loses the task and event roles. A note and project ends in no
  // notebook, so normaliseItem zeros its tag 6 too.
  removeRole(x, kRoleTask);
  removeRole(x, kRoleEvent);
  x.changed = now();
  return writeItem(x, false);
}

uint32_t PimStore::tidyTasks() {
  uint32_t failed = 0;
  for (const TidyStep& step : tidyWork()) {
    if (!tidyStep(step)) ++failed;
  }
  return failed;
}

}  // namespace pim
