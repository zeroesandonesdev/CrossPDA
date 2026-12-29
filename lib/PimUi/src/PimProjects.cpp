#include "PimProjects.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>

#include "PimContacts.h"
#include "PimList.h"

namespace pim::ui {

namespace {

// What eventRow() asks the store to check for each occurrence.
struct EventSearch {
  const PimStore& store;
  const EventTimes& times;
  uint32_t today;
  bool ahead;                  // true: the first going on today or later; false: the latest before
  PimStore::Occurrence shown;  // the match, in the device's days
};

// Moves `stored` into the device's days and checks it.
bool matches(const PimStore::Occurrence& stored, void* context) {
  EventSearch& search = *static_cast<EventSearch*>(context);
  PimStore::Occurrence o = stored;
  const ItemSummary* s = search.store.summary(o.item);
  if (s != nullptr && s->zone != 0) search.times.toDevice(search.store, *s, o);
  if ((std::max(o.endDate, o.date) >= search.today) != search.ahead) return false;
  search.shown = o;
  return true;
}

// For visitOccurrences(), which stops when the visit returns false.
bool notYet(const PimStore::Occurrence& stored, void* context) { return !matches(stored, context); }

// The member event's date in the device's days: the first occurrence still
// going on `today` or later, else the latest one (Earlier), else none.
void eventRow(const PimStore& store, const EventTimes& times, const uint32_t today, ProjectRow& row) {
  if (today == 0) return;
  EventSearch search{store, times, today, true, {}};
  store.visitOccurrences(row.id, addDays(today, -kZoneSlackDays), addDays(today, kEventLookAheadDays), notYet, &search);
  if (search.shown.date == 0) {
    search.ahead = false;
    PimStore::Occurrence stored;
    if (!store.lastOccurrence(row.id, addDays(today, kZoneSlackDays), matches, &search, stored)) return;
    row.earlier = true;
  }
  row.date = search.shown.date;
  row.time = search.shown.startTime;
}

}  // namespace

void projectGroups(const PimStore& store, const EventTimes& times, const RecordId& project, const uint32_t today,
                   ProjectGroups& out) {
  for (PVector<ProjectRow>& rows : out.rows) rows.clear();
  auto& tasks = out.rows[static_cast<size_t>(ProjectGroup::OpenTasks)];
  auto& events = out.rows[static_cast<size_t>(ProjectGroup::Events)];
  auto& notes = out.rows[static_cast<size_t>(ProjectGroup::Notes)];
  auto& contacts = out.rows[static_cast<size_t>(ProjectGroup::Contacts)];
  for (const RecordId& id : store.membersOf(project)) {
    const ItemSummary* s = store.summary(id);
    if (s == nullptr || !store.listed(*s)) continue;
    ProjectRow row;
    row.id = id;
    row.repeating = store.hasRepeat(id);
    if (s->isTask()) {
      const PimStore::TaskDue due =
          s->is(ItemSummary::kRepeats) && today != 0 ? store.taskDue(id, today) : PimStore::TaskDue{};
      if (taskOpen(*s, &due, today)) {
        ProjectRow task = row;
        if (!s->is(ItemSummary::kRepeats)) {
          task.date = s->taskDueDate();
        } else {
          task.missed = due.missed != 0;
          task.date = task.missed ? due.missed : due.next;
        }
        tasks.push_back(task);
      }
    }
    if (s->has(kRoleEvent)) {
      ProjectRow event = row;
      eventRow(store, times, today, event);
      events.push_back(event);
    }
    if (s->has(kRoleNote)) notes.push_back(row);
    if (s->has(kRoleContact)) contacts.push_back(row);
  }

  const auto summaryOf = [&store](const ProjectRow& row) { return store.summary(row.id); };
  std::sort(tasks.begin(), tasks.end(), [&](const ProjectRow& a, const ProjectRow& b) {
    if ((a.date == 0) != (b.date == 0)) return a.date != 0;  // no date last
    if (a.date != b.date) return a.date < b.date;
    const ItemSummary* x = summaryOf(a);
    const ItemSummary* y = summaryOf(b);
    if (x->priority != y->priority) return x->priority < y->priority;
    if (x->title != y->title) return x->title < y->title;
    return a.id < b.id;
  });
  std::sort(events.begin(), events.end(), [&](const ProjectRow& a, const ProjectRow& b) {
    if (a.earlier != b.earlier) return !a.earlier;
    if ((a.date == 0) != (b.date == 0)) return a.date != 0;  // upcoming with no date last
    if (a.date != b.date) return a.earlier ? a.date > b.date : a.date < b.date;
    if (a.time != b.time) return a.earlier ? a.time > b.time : a.time < b.time;
    const ItemSummary* x = summaryOf(a);
    const ItemSummary* y = summaryOf(b);
    if (x->title != y->title) return x->title < y->title;
    return a.id < b.id;
  });
  std::sort(notes.begin(), notes.end(), [&](const ProjectRow& a, const ProjectRow& b) {
    const int64_t x = summaryOf(a)->changed;
    const int64_t y = summaryOf(b)->changed;
    return x != y ? x > y : a.id < b.id;
  });
  std::sort(contacts.begin(), contacts.end(), [&](const ProjectRow& a, const ProjectRow& b) {
    const ItemSummary& x = *summaryOf(a);
    const ItemSummary& y = *summaryOf(b);
    if (contactBefore(x, y)) return true;
    if (contactBefore(y, x)) return false;
    return a.id < b.id;
  });
}

PVector<RecordId> projectList(const PimStore& store, const ProjectShow show) {
  // Looked up once each: a lookup per comparison costs more than the sort.
  const PVector<RecordId> ids = store.itemsWithRole(kRoleProject);  // listed ones
  PVector<const ItemSummary*> projects;
  projects.reserve(ids.size());
  for (const RecordId& id : ids) {
    const ItemSummary* s = store.summary(id);
    if (s == nullptr) continue;
    const bool done = s->is(ItemSummary::kDone);
    if ((show == ProjectShow::Open && done) || (show == ProjectShow::Done && !done)) continue;
    projects.push_back(s);
  }
  std::sort(projects.begin(), projects.end(), [](const ItemSummary* a, const ItemSummary* b) {
    const uint32_t x = a->targetDate();
    const uint32_t y = b->targetDate();
    if (x != y) return y == 0 || (x != 0 && x < y);
    const int name = compareIgnoringCase(a->title, b->title);
    if (name != 0) return name < 0;
    if (a->title != b->title) return a->title < b->title;  // "Apple" before "apple"
    return a->id < b->id;
  });
  PVector<RecordId> out;
  out.reserve(projects.size());
  for (const ItemSummary* s : projects) out.push_back(s->id);
  return out;
}

ProjectStatus projectStatusOf(const ItemSummary& project) {
  if (project.is(ItemSummary::kDone)) return ProjectStatus::Done;
  return project.is(ItemSummary::kStarted) ? ProjectStatus::InProgress : ProjectStatus::NotStarted;
}

size_t projectRowText(const ItemSummary& project, const ProjectRowLabels& labels, const DateOrder order,
                      const DateNames& names, char* out, const size_t size) {
  if (size == 0) return 0;
  char target[kDateTextSize];
  const uint32_t date = project.targetDate();
  if (date != 0) {
    formatDate(target, sizeof(target), date, DateStyle::Date, order, names);
  } else {
    snprintf(target, sizeof(target), "%s", labels.noTarget);
  }
  static_assert(static_cast<int>(ProjectStatus::NotStarted) == 1 && static_cast<int>(ProjectStatus::InProgress) == 2 &&
                    static_cast<int>(ProjectStatus::Done) == 3,
                "ProjectRowLabels::status is indexed by status - 1");
  const auto status = static_cast<size_t>(projectStatusOf(project)) - 1;
  const int n = snprintf(out, size, labels.format, labels.status[status], target);
  return n < 0 ? 0 : std::min<size_t>(static_cast<size_t>(n), size - 1);
}

}  // namespace pim::ui
