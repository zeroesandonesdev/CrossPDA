#include "PimList.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace pim::ui {

int16_t listRowHeight(const Density density) {
  switch (density) {
    case Density::Small:
      return 48;
    case Density::Large:
      return 80;
    default:
      return 64;
  }
}

uint8_t listRowsPerPage(const Density density, const int16_t contentHeight) {
  return static_cast<uint8_t>(std::max(1, contentHeight / listRowHeight(density)));
}

uint32_t turnListPage(const uint32_t top, const int delta, const uint32_t count, const uint8_t perPage) {
  if (delta < 0) return top >= perPage ? top - perPage : 0;
  return top + perPage < count ? top + perPage : top;
}

uint32_t listPageTop(const uint32_t index, const uint8_t perPage) { return index / perPage * perPage; }

namespace {

// Notebook -> position in tree order, in PSRAM like the store's maps.
using TreeOrder = std::unordered_map<RecordId, uint32_t, RecordIdHash, std::equal_to<RecordId>,
                                     PsramAllocator<std::pair<const RecordId, uint32_t>>>;

void addTree(const PimStore& store, const RecordId& notebook, TreeOrder& order) {
  for (const RecordId& child : store.childNotebooks(notebook)) {
    // A synced loop of parents must not recurse forever.
    if (order.emplace(child, static_cast<uint32_t>(order.size())).second) addTree(store, child, order);
  }
}

}  // namespace

PVector<OrderedNote> notesUnder(const PimStore& store, const RecordId& root) {
  TreeOrder order;
  if (root != RecordId{}) order.emplace(root, 0);
  addTree(store, root, order);
  struct Found {
    const ItemSummary* note;
    RecordId notebook;
    uint32_t treeIndex;
  };
  PVector<Found> found;
  found.reserve(store.itemCount());
  // forEachItem() leaves out hidden private notes.
  store.forEachItem([&](const ItemSummary& item) {
    if (!item.has(kRoleNote)) return;
    const RecordId notebook = store.notebookOf(item);
    const auto at = order.find(notebook);
    if (at != order.end()) found.push_back({&item, notebook, at->second});
  });
  // Within a notebook, the order notesInNotebook() gives.
  std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
    if (a.treeIndex != b.treeIndex) return a.treeIndex < b.treeIndex;
    if (a.note->notePosition != b.note->notePosition) return a.note->notePosition < b.note->notePosition;
    return a.note->created != b.note->created ? a.note->created < b.note->created : a.note->id < b.note->id;
  });
  PVector<OrderedNote> out;
  out.reserve(found.size());
  for (const Found& f : found) out.push_back({f.note->id, f.notebook});
  return out;
}

bool noteMoveTarget(const PVector<OrderedNote>& notes, const size_t index, const NoteMove move, RecordId& before) {
  if (index >= notes.size()) return false;
  const RecordId& notebook = notes[index].notebook;
  auto sameNotebook = [&](const size_t i) { return notes[i].notebook == notebook; };
  if (move == NoteMove::Down) {
    size_t next = index + 1;
    while (next < notes.size() && !sameNotebook(next)) ++next;
    if (next >= notes.size()) return false;  // last in its notebook
    size_t after = next + 1;
    while (after < notes.size() && !sameNotebook(after)) ++after;
    before = after < notes.size() ? notes[after].id : RecordId{};
    return true;
  }
  size_t target = index;
  for (size_t i = index; i-- > 0;) {
    if (!sameNotebook(i)) continue;
    target = i;
    if (move == NoteMove::Up) break;
  }
  if (target == index) return false;  // first in its notebook
  before = notes[target].id;
  return true;
}

bool taskOpen(const ItemSummary& task, const PimStore::TaskDue* due, const uint32_t today) {
  if (!task.is(ItemSummary::kRepeats)) return !task.is(ItemSummary::kDone);
  if (today == 0) return true;  // its dates can't be worked out
  return due != nullptr && (due->missed != 0 || due->next != 0);
}

namespace {

using IdSet = std::unordered_set<RecordId, RecordIdHash, std::equal_to<RecordId>, PsramAllocator<RecordId>>;
using DueMap = std::unordered_map<RecordId, PimStore::TaskDue, RecordIdHash, std::equal_to<RecordId>,
                                  PsramAllocator<std::pair<const RecordId, PimStore::TaskDue>>>;

constexpr uint32_t kNoDue = 0xFFFFFFFF;  // sorts after every date

// A project filter (pim-projects D17): with `members` (sorted), the tasks
// in the project (inProjectTasks()) in place of `notebooks`; with `exclude`
// too, the tasks in `notebooks` that are not (No project).
struct ProjectFilter {
  const PVector<RecordId>* members = nullptr;
  bool exclude = false;
};

struct TaskLister {
  const PimStore& store;
  TaskShow show;
  const DueMap& due;
  const TreeOrder* notebooks;  // null = every notebook
  ProjectFilter filter;
  uint32_t today;  // 0 = unknown
  TaskRange range;
  IdSet placed;  // each task once, even if synced copies made a loop
  PVector<TaskRow> rows;

  bool open(const ItemSummary& task) const {
    const auto at = due.find(task.id);
    return taskOpen(task, at != due.end() ? &at->second : nullptr, today);
  }
  bool inRange(const uint32_t date) const { return dueInRange(date, range, today); }
  // At least one of its rows is in the range (see add()).
  bool anyRowInRange(const ItemSummary& task) const {
    if (!task.is(ItemSummary::kRepeats)) return inRange(task.taskDueDate());
    if (today == 0) return true;  // one row with no date
    const auto at = due.find(task.id);
    const PimStore::TaskDue d = at != due.end() ? at->second : PimStore::TaskDue{};
    if (d.missed == 0 && d.next == 0) return true;  // the rule has ended: no date
    return (d.missed != 0 && inRange(d.missed)) || (d.next != 0 && inRange(d.next));
  }
  bool shown(const ItemSummary& task) const {
    if (!task.has(kRoleTask)) return false;
    if (show == TaskShow::Open && !open(task)) return false;
    if (show == TaskShow::Completed && open(task)) return false;
    return anyRowInRange(task);
  }
  bool member(const RecordId& id) const {
    return std::binary_search(filter.members->begin(), filter.members->end(), id);
  }
  // A task in no notebook (design D1) is in every notebook's list.
  bool inNotebooks(const ItemSummary& task) const {
    return notebooks == nullptr || !inNotebook(task.roles) || notebooks->count(store.notebookOf(task)) != 0;
  }
  bool inList(const ItemSummary& task) const {
    if (filter.members == nullptr) return inNotebooks(task);
    const bool in = inProjectTasks(store, *filter.members, task.id);
    return filter.exclude ? inNotebooks(task) && !in : in;
  }
  // No project leaves a member out even as a subtask (with it, every task
  // below it, which add() reaches only through it).
  bool keptChild(const RecordId& child) const { return !(filter.exclude && member(child)); }
  bool listed(const ItemSummary& task) const { return shown(task) && inList(task); }

  void add(const ItemSummary& task, const uint8_t depth) {
    if (!placed.insert(task.id).second) return;
    TaskRow row;
    row.id = task.id;
    row.depth = depth;
    row.priority = task.priority;
    // Progress is counted from the same list the subtasks are added from.
    const PVector<RecordId> children = store.subtasks(task.id);
    PVector<const ItemSummary*> kids;
    kids.reserve(children.size());
    for (const RecordId& childId : children) {
      const ItemSummary* child = store.summary(childId);
      if (child == nullptr || !keptChild(childId)) continue;
      kids.push_back(child);
      ++row.progress.subtasks;
      if (child->is(ItemSummary::kDone)) ++row.progress.done;
    }
    if (task.is(ItemSummary::kRepeats) && today == 0) {
      row.repeating = true;
      row.dateUnknown = true;
      rows.push_back(row);
    } else if (task.is(ItemSummary::kRepeats)) {
      row.repeating = true;
      const auto at = due.find(task.id);
      const PimStore::TaskDue d = at != due.end() ? at->second : PimStore::TaskDue{};
      // The missed row stays with a shown next row: the next waits on it.
      if (d.missed != 0 && (inRange(d.missed) || (d.next != 0 && inRange(d.next)))) {
        TaskRow missed = row;
        missed.due = d.missed;
        missed.missed = true;
        rows.push_back(missed);
      }
      if (d.next != 0) {
        row.due = d.next;
        row.waitsMissed = d.missed != 0;
        if (inRange(d.next)) rows.push_back(row);
      } else if (d.missed == 0) {
        row.done = true;  // the rule has ended
        rows.push_back(row);
      }
    } else {
      row.due = task.taskDueDate();
      row.done = task.is(ItemSummary::kDone);
      rows.push_back(row);
    }
    if (depth >= kMaxTaskDepth) return;
    for (const ItemSummary* child : kids) {
      // Subtasks show under their parent whatever their own notebook.
      if (shown(*child)) add(*child, depth + 1);
    }
  }
};

struct TaskGroup {
  const ItemSummary* task;
  uint32_t due;  // of the group's first row
  size_t first;
  size_t count;
};

}  // namespace

namespace {

// The task at the top of `task`'s parents, or `task` itself if it has none
// or its parents form a loop (synced copies can make one).
RecordId topAncestor(const PimStore& store, const RecordId& task) {
  RecordId top = task;
  size_t steps = store.itemCount();  // more steps than items means a loop
  for (RecordId up = store.parentOf(top); !isZeroId(up); up = store.parentOf(up)) {
    if (up == task || steps-- == 0) return task;
    top = up;
  }
  return top;
}

// The tasks the filter's tags pick, built once per list: for Category,
// those whose category is that tag; for None, every tagged item.
IdSet taggedItems(const PimStore& store, const CategoryFilter& category) {
  IdSet items;
  if (category.kind == CategoryFilter::Kind::Category) {
    for (const RecordId& tag : store.allTags()) {
      if (store.findTag(store.tag(tag)->name) != category.tag) continue;  // same name in another case counts
      for (const RecordId& item : store.itemsWithTag(tag)) {
        if (categoryOf(store, item) == category.tag) items.insert(item);
      }
    }
  } else if (category.kind == CategoryFilter::Kind::None) {
    for (const RecordId& tag : store.allTags()) {
      for (const RecordId& item : store.itemsWithTag(tag)) items.insert(item);
    }
  }
  return items;
}

}  // namespace

bool inProjectTasks(const PimStore& store, const PVector<RecordId>& members, const RecordId& task) {
  RecordId id = task;
  // The depth limit also ends a loop of parents.
  for (int level = 0; level <= kMaxTaskDepth && !isZeroId(id); ++level) {
    if (std::binary_search(members.begin(), members.end(), id)) return true;
    id = store.parentOf(id);
  }
  return false;
}

bool dueInRange(const uint32_t due, const TaskRange range, const uint32_t today) {
  if (due == 0 || today == 0) return true;
  switch (range) {
    case TaskRange::Last30Days:
      return due >= addDays(today, -kTaskRangeDays) && due <= today;
    case TaskRange::Next30Days:
      return due >= today && due <= addDays(today, kTaskRangeDays);
    default:
      return true;
  }
}

namespace {

// taskRows() and memberTaskRows(): the tasks in `notebooks`, or with
// `members` those of a project.
// Adds the dates of `id` and, `levels` deep, of its subtasks, if they repeat.
void addDueBelow(const PimStore& store, const RecordId& id, const uint32_t today, const int levels, DueMap& due) {
  const ItemSummary* s = store.summary(id);
  if (s != nullptr && s->is(ItemSummary::kRepeats)) due.emplace(id, store.taskDue(id, today));
  if (levels == 0) return;
  for (const RecordId& child : store.subtasks(id)) addDueBelow(store, child, today, levels - 1, due);
}

PVector<TaskRow> listTasks(const PimStore& store, const TreeOrder* notebooks, const ProjectFilter filter,
                           const TaskShow show, const TaskSort sort, const uint32_t today,
                           const CategoryFilter& category, const TaskRange range) {
  const PVector<RecordId>* members = filter.exclude ? nullptr : filter.members;  // a project's own list
  DueMap due;
  if (members == nullptr) {
    for (const PimStore::RepeatingTask& r : store.repeatingTasksDue(today)) due.emplace(r.task, r.due);
  } else if (today != 0) {
    // Only what can be shown: a member's subtask is listed, and each listed
    // task shows two levels below it.
    for (const RecordId& id : *members) addDueBelow(store, id, today, 1 + kMaxTaskDepth, due);
  }
  TaskLister lister{store, show, due, notebooks, filter, today, range, {}, {}};
  lister.rows.reserve(members != nullptr ? members->size() : store.itemCount());

  // Top level: listed tasks whose parent is not listed. A task under a
  // hidden private parent shows at the top level.
  PVector<const ItemSummary*> top;
  PVector<const ItemSummary*> listed;
  store.forEachItem([&](const ItemSummary& item) {
    if (!lister.listed(item)) return;
    listed.push_back(&item);
    const ItemSummary* parent = store.summary(store.parentOf(item.id));
    if (parent == nullptr || !lister.listed(*parent)) top.push_back(&item);
  });
  PVector<TaskGroup> groups;
  groups.reserve(top.size());
  const IdSet picked = taggedItems(store, category);
  const auto addGroup = [&](const ItemSummary* task) {
    if (category.kind != CategoryFilter::Kind::All) {
      const bool tagged = picked.count(topAncestor(store, task->id)) != 0;
      if (tagged != (category.kind == CategoryFilter::Kind::Category)) return;
    }
    const size_t first = lister.rows.size();
    lister.add(*task, 0);
    if (lister.rows.size() == first) return;
    const uint32_t d = lister.rows[first].due;
    groups.push_back({task, d == 0 ? kNoDue : d, first, lister.rows.size() - first});
  };
  for (const ItemSummary* task : top) addGroup(task);
  // A loop of parents has no top: list each loop member not yet placed at
  // the top level (its subtasks come with it). Tasks hidden only by the
  // depth limit stay hidden (a project's members are placed below).
  for (const ItemSummary* task : listed) {
    if (lister.placed.count(task->id) != 0) continue;
    IdSet seen;
    RecordId up = store.parentOf(task->id);
    while (up != RecordId{} && up != task->id && seen.insert(up).second) up = store.parentOf(up);
    if (up == task->id) addGroup(task);
  }
  // A project lists each member: one below the depth limit goes to the top
  // level, from its topmost unplaced listed parent, so the nesting doesn't
  // depend on the store's order.
  if (members != nullptr) {
    for (const ItemSummary* task : listed) {
      if (lister.placed.count(task->id) != 0 || !lister.member(task->id)) continue;
      const ItemSummary* from = task;
      for (size_t steps = listed.size(); steps > 0; --steps) {  // a loop of parents ends the walk
        const ItemSummary* parent = store.summary(store.parentOf(from->id));
        if (parent == nullptr || parent == task || !lister.listed(*parent) || lister.placed.count(parent->id) != 0) {
          break;
        }
        from = parent;
      }
      addGroup(from);
    }
  }
  std::sort(groups.begin(), groups.end(), [sort](const TaskGroup& a, const TaskGroup& b) {
    const uint8_t pa = a.task->priority;
    const uint8_t pb = b.task->priority;
    if (sort == TaskSort::Priority) {
      if (pa != pb) return pa < pb;
      if (a.due != b.due) return a.due < b.due;
    } else {
      if (a.due != b.due) return a.due < b.due;
      if (pa != pb) return pa < pb;
    }
    if (a.task->title != b.task->title) return a.task->title < b.task->title;
    return a.task->id < b.task->id;
  });
  PVector<TaskRow> out;
  out.reserve(lister.rows.size());
  for (const TaskGroup& g : groups) {
    out.insert(out.end(), lister.rows.begin() + static_cast<std::ptrdiff_t>(g.first),
               lister.rows.begin() + static_cast<std::ptrdiff_t>(g.first + g.count));
  }
  return out;
}

}  // namespace

PVector<TaskRow> taskRows(const PimStore& store, const RecordId& root, const TaskShow show, const TaskSort sort,
                          const uint32_t today, const CategoryFilter& category, const TaskRange range) {
  if (root == RecordId{}) return listTasks(store, nullptr, ProjectFilter{}, show, sort, today, category, range);
  TreeOrder notebooks;
  notebooks.emplace(root, 0);
  addTree(store, root, notebooks);
  return listTasks(store, &notebooks, ProjectFilter{}, show, sort, today, category, range);
}

PVector<TaskRow> memberTaskRows(const PimStore& store, const PVector<RecordId>& members, const TaskShow show,
                                const TaskSort sort, const uint32_t today, const CategoryFilter& category,
                                const TaskRange range) {
  return listTasks(store, nullptr, ProjectFilter{&members, false}, show, sort, today, category, range);
}

PVector<TaskRow> nonMemberTaskRows(const PimStore& store, const PVector<RecordId>& members, const TaskShow show,
                                   const TaskSort sort, const uint32_t today, const CategoryFilter& category,
                                   const TaskRange range) {
  return listTasks(store, nullptr, ProjectFilter{&members, true}, show, sort, today, category, range);
}

PVector<TaskRow> subtaskRows(const PimStore& store, const RecordId& parent, const uint32_t today) {
  DueMap due;  // only for the two levels shown
  const auto addDue = [&](const RecordId& id) {
    const ItemSummary* s = store.summary(id);
    if (s != nullptr && s->is(ItemSummary::kRepeats)) due.emplace(id, store.taskDue(id, today));
  };
  for (const RecordId& child : store.subtasks(parent)) {
    addDue(child);
    for (const RecordId& grandchild : store.subtasks(child)) addDue(grandchild);
  }
  TaskLister lister{store, TaskShow::All, due, nullptr, ProjectFilter{}, today, TaskRange::Any, {}, {}};
  lister.placed.insert(parent);  // a loop back to the parent stops there
  for (const RecordId& id : store.subtasks(parent)) {
    const ItemSummary* child = store.summary(id);
    if (child != nullptr && child->has(kRoleTask)) lister.add(*child, 1);
  }
  return std::move(lister.rows);
}

bool taskTickable(const TaskRow& task) {
  return !task.repeating || (!task.waitsMissed && !task.done && !task.dateUnknown);
}

bool lastOpenSubtask(const PimStore& store, const RecordId& child) {
  const RecordId parentId = store.parentOf(child);
  const ItemSummary* parent = store.summary(parentId);
  if (parent == nullptr || parent->is(ItemSummary::kDone) || parent->is(ItemSummary::kRepeats)) return false;
  for (const RecordId& sibling : store.subtasks(parentId, PimStore::Hidden::Include)) {
    if (sibling == child) continue;
    const ItemSummary* s = store.summary(sibling);
    if (s != nullptr && !s->is(ItemSummary::kDone)) return false;
  }
  return true;
}

}  // namespace pim::ui
