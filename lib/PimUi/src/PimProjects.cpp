#include "PimProjects.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>

#include "PimContacts.h"
#include "PimFrameLayout.h"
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

// The D9 order of each group; one type, so the four sorts share one std::sort.
struct RowLess {
  const PimStore& store;
  ProjectGroup group;

  bool operator()(const ProjectRow& a, const ProjectRow& b) const {
    const ItemSummary& x = *store.summary(a.id);
    const ItemSummary& y = *store.summary(b.id);
    switch (group) {
      case ProjectGroup::OpenTasks:
        if ((a.date == 0) != (b.date == 0)) return a.date != 0;  // no date last
        if (a.date != b.date) return a.date < b.date;
        if (x.priority != y.priority) return x.priority < y.priority;
        break;
      case ProjectGroup::Events:
        if (a.earlier != b.earlier) return !a.earlier;
        if ((a.date == 0) != (b.date == 0)) return a.date != 0;  // upcoming with no date last
        if (a.date != b.date) return a.earlier ? a.date > b.date : a.date < b.date;
        if (a.time != b.time) return a.earlier ? a.time > b.time : a.time < b.time;
        break;
      case ProjectGroup::Notes:
        return x.changed != y.changed ? x.changed > y.changed : a.id < b.id;
      case ProjectGroup::Contacts:
        if (contactBefore(x, y)) return true;
        if (contactBefore(y, x)) return false;
        return a.id < b.id;
    }
    if (x.title != y.title) return x.title < y.title;
    return a.id < b.id;
  }
};

}  // namespace

PVector<RecordId> projectMembers(const PimStore& store, const RecordId& project) {
  PVector<RecordId> members = store.membersOf(project);
  members.erase(std::remove_if(members.begin(), members.end(),
                               [&store](const RecordId& id) {
                                 const ItemSummary* s = store.summary(id);
                                 return s == nullptr || !store.listed(*s);
                               }),
                members.end());
  std::sort(members.begin(), members.end());  // for binary searches (memberTaskRows)
  return members;
}

void projectGroups(const PimStore& store, const EventTimes& times, const RecordId& project, const uint32_t today,
                   ProjectGroups& out) {
  projectGroups(store, times, projectMembers(store, project), today, out);
}

void projectGroups(const PimStore& store, const EventTimes& times, const PVector<RecordId>& members,
                   const uint32_t today, ProjectGroups& out) {
  for (PVector<ProjectRow>& rows : out.rows) rows.clear();
  auto& tasks = out.rows[static_cast<size_t>(ProjectGroup::OpenTasks)];
  auto& events = out.rows[static_cast<size_t>(ProjectGroup::Events)];
  auto& notes = out.rows[static_cast<size_t>(ProjectGroup::Notes)];
  auto& contacts = out.rows[static_cast<size_t>(ProjectGroup::Contacts)];
  for (const RecordId& id : members) {
    const ItemSummary* s = store.summary(id);
    ProjectRow row;
    row.id = id;
    row.repeating = s->is(ItemSummary::kRepeats);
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

  for (size_t g = 0; g < kProjectGroupCount; ++g) {
    std::sort(out.rows[g].begin(), out.rows[g].end(), RowLess{store, static_cast<ProjectGroup>(g)});
  }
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

PVector<ProjectChoice> projectChoices(const PimStore& store, const RecordId& item) {
  PVector<RecordId> in = store.projectsOf(item);
  std::sort(in.begin(), in.end());
  const PVector<RecordId> all = projectList(store, ProjectShow::All);
  PVector<ProjectChoice> out;
  for (const bool members : {true, false}) {
    for (const RecordId& id : all) {
      const bool member = std::binary_search(in.begin(), in.end(), id);
      if (member == members && (member || !store.summary(id)->is(ItemSummary::kDone))) out.push_back({id, member});
    }
  }
  return out;
}

bool inProject(const PimStore& store, const RecordId& member, const RecordId& project) {
  const PVector<RecordId> projects = store.projectsOf(member);
  return std::find(projects.begin(), projects.end(), project) != projects.end();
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

namespace {

// The first group from `from` on with rows, or kProjectGroupCount.
uint8_t groupWithRows(const size_t (&counts)[kProjectGroupCount], size_t from) {
  for (; from < kProjectGroupCount; ++from) {
    if (counts[from] > 0) return static_cast<uint8_t>(from);
  }
  return kProjectGroupCount;
}

}  // namespace

void overviewPages(const size_t (&counts)[kProjectGroupCount], const OverviewSizes& sizes, PVector<OverviewPage>& out) {
  out.clear();
  const int need = sizes.headingHeight + sizes.rowHeight;  // a heading and its first row
  // A line fits in the height and the taps left; a heading is a tap too.
  const auto fits = [](const int room, const int taps, const int height, const int tapsNeeded) {
    return room >= height && taps >= tapsNeeded;
  };
  uint8_t group = groupWithRows(counts, 0);
  int room = sizes.firstHeight;
  int taps = sizes.maxTaps - sizes.firstTaps;
  bool open = group != kProjectGroupCount && fits(room, taps, need, 2);  // a page taking rows
  out.push_back(open ? OverviewPage{group, 0} : OverviewPage{});
  room -= sizes.headingHeight;
  --taps;
  size_t row = 0;
  while (group != kProjectGroupCount) {
    const size_t rows = std::min<size_t>(counts[group], UINT16_MAX);
    if (!open) {  // a new page: the heading (maybe "(continued)") and at least one row
      out.push_back(OverviewPage{group, static_cast<uint16_t>(row)});
      room = sizes.height - need;
      taps = sizes.maxTaps - 2;
      ++row;
      open = true;
    }
    while (row < rows && fits(room, taps, sizes.rowHeight, 1)) {
      room -= sizes.rowHeight;
      --taps;
      ++row;
    }
    if (row < rows) {
      open = false;
      continue;
    }
    group = groupWithRows(counts, group + 1);
    row = 0;
    if (fits(room, taps, need, 2)) {
      room -= sizes.headingHeight;
      --taps;
    } else {
      open = false;
    }
  }
}

TabPages memberTabPages(const size_t rows, const int16_t height, const int16_t rowHeight, const uint8_t rowTaps,
                        const uint8_t maxTaps) {
  const auto fit = [&](const int16_t h, const int taps) {
    const int byHeight = rowHeight > 0 ? h / rowHeight : 1;
    const int byTaps = rowTaps > 0 ? taps / rowTaps : byHeight;
    return static_cast<uint16_t>(std::max(1, std::min(byHeight, byTaps)));
  };
  TabPages out;
  out.perPage = fit(height, maxTaps);
  if (rows <= out.perPage) return out;
  out.perPage = fit(static_cast<int16_t>(height - kMinTouchSize), maxTaps - 2);
  out.pages = static_cast<uint16_t>(std::min<size_t>((rows + out.perPage - 1) / out.perPage, UINT16_MAX));
  return out;
}

void projectMemberCounts(const PimStore& store, const RecordId& project, size_t (&counts)[kProjectGroupCount]) {
  static constexpr uint8_t kRoles[kProjectGroupCount] = {kRoleTask, kRoleEvent, kRoleNote, kRoleContact};
  for (size_t& count : counts) count = 0;
  for (const RecordId& id : projectMembers(store, project)) {
    const ItemSummary* member = store.summary(id);
    for (size_t g = 0; g < kProjectGroupCount; ++g) {
      if (member->roles & kRoles[g]) ++counts[g];
    }
  }
}

}  // namespace pim::ui
