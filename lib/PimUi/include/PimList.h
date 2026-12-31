#pragma once

// Organiser lists (design D1): row heights by density, paging, the Notes
// list's manual order (spec pim-item-screens "Notes list in Memo style") and
// the Tasks list's rows. The screens in src/activities/pim draw the rows.
#include <PimCategories.h>
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

using Progress = PimStore::Progress;

// Spec pim-appearance "Density is a user setting": 48, 64 or 80 px rows.
int16_t listRowHeight(Density density);
// Whole rows that fit in `contentHeight`, at least 1.
uint8_t listRowsPerPage(Density density, int16_t contentHeight);
// The first row of the page `delta` pages from the one starting at `top`,
// or `top` if there is no such page.
uint32_t turnListPage(uint32_t top, int delta, uint32_t count, uint8_t perPage);
// The first row of the page holding `index`.
uint32_t listPageTop(uint32_t index, uint8_t perPage);

// A note in a list, with its notebook: notes move only within their notebook.
struct OrderedNote {
  RecordId id{};
  RecordId notebook{};
};

// The notes in `root` and every notebook below it (all zeros = every
// notebook), in notebook tree order, then each notebook's manual order.
PVector<OrderedNote> notesUnder(const PimStore& store, const RecordId& root);

enum class NoteMove : uint8_t { Up, Down, ToTop };

// For moving notes[index]: the note to put it before (PimStore::moveNoteBefore),
// all zeros for the end of its notebook. False if it can't move that way.
bool noteMoveTarget(const PVector<OrderedNote>& notes, size_t index, NoteMove move, RecordId& before);

// Tasks list (spec pim-item-screens "Tasks list shows priority, due date and
// progress", "Repeating tasks show the latest missed and next"); subtasks
// nest two levels as on the task's detail screen.
// Completed mirrors Open: open tasks are left out, and their done subtasks
// move to the top level (owner 2026-12-18).
enum class TaskShow : uint8_t { Open = 0, All = 1, Completed = 2 };
// Due dates shown (owner 2026-12-18): Last30Days is today and the 30 days
// before it, Next30Days today and the 30 days after it. Tasks with no due
// date are always kept; with today unknown, every range acts as Any.
enum class TaskRange : uint8_t { Any = 0, Last30Days = 1, Next30Days = 2 };
constexpr int32_t kTaskRangeDays = 30;
bool dueInRange(uint32_t due, TaskRange range, uint32_t today);
enum class TaskSort : uint8_t { Priority = 0, DueDate = 1 };
constexpr uint8_t kMaxTaskDepth = 2;  // subtasks and their subtasks

struct TaskRow {
  RecordId id{};
  uint32_t due = 0;  // YYYYMMDD, 0 = none; a repeating task's occurrence
  Progress progress;
  uint8_t depth = 0;     // 0 = top level
  uint8_t priority = 1;  // 1 = highest
  bool done = false;     // for a repeating task: its rule has ended
  bool repeating = false;
  bool missed = false;       // a repeating task's latest missed occurrence
  bool waitsMissed = false;  // the next occurrence, behind a missed one
  bool dateUnknown = false;  // repeating, but today's date is not known
};

// The tasks in `root` and every notebook below it (all zeros = every
// task), with tasks in no notebook in every list (tasks-without-notebooks
// D1), top-level tasks sorted by `sort`, each followed by its
// subtasks in their order, two levels deep. A subtask whose parent is not
// listed (another notebook, or done with Open) is listed at the top level,
// and so are tasks in a loop of parents (synced copies can make one).
// A repeating task gives a row for its latest missed date before `today`
// and one for its next date; with `today` 0 (unknown), one row with no date.
// With Open, done tasks are left out; their open subtasks move to the top
// level (Completed the other way round). With a `range`, rows due outside
// it are left out, and a task with no row left is not listed. `category` is matched against each task's topmost parent,
// so subtasks are listed under their tree's category.
PVector<TaskRow> taskRows(const PimStore& store, const RecordId& root, TaskShow show, TaskSort sort, uint32_t today,
                          const CategoryFilter& category = CategoryFilter{}, TaskRange range = TaskRange::Any);

// The project rule of the Tasks list (pim-projects D17), also the hub's
// Project filter: a task is in a project when it, or a task up to
// kMaxTaskDepth above it, is in `members` (sorted by ID). With a project's
// members, its tasks; with every project's (anyProjectMembers()), No project
// is the tasks for which this is false.
bool inProjectTasks(const PimStore& store, const PVector<RecordId>& members, const RecordId& task);

// A project's tasks (pim-projects D17), listed as taskRows() lists them:
// each task inProjectTasks() finds, so a member's subtasks stay under it. A member that only the depth limit would hide
// is listed at the top level, so every open member is listed. `members` must be sorted by ID (it is searched), as
// projectMembers() gives it.
PVector<TaskRow> memberTaskRows(const PimStore& store, const PVector<RecordId>& members, TaskShow show, TaskSort sort,
                                uint32_t today, const CategoryFilter& category = CategoryFilter{},
                                TaskRange range = TaskRange::Any);
// The Tasks list's No project (D17): every task, as taskRows() lists them,
// but those inProjectTasks() finds: members are left out even as subtasks,
// and so is every task under a member. `members` must be sorted by ID
// (anyProjectMembers() in PimProjects.h).
PVector<TaskRow> nonMemberTaskRows(const PimStore& store, const PVector<RecordId>& members, TaskShow show,
                                   TaskSort sort, uint32_t today, const CategoryFilter& category = CategoryFilter{},
                                   TaskRange range = TaskRange::Any);

// The subtasks of `parent` for its detail screen (spec "Subtasks are shown
// two levels deep"): done ones included, in their order, each followed by
// its own subtasks; depth 1 or 2.
PVector<TaskRow> subtaskRows(const PimStore& store, const RecordId& parent, uint32_t today);

// Whether a task is open, in the Tasks list and a project's Open tasks: a
// repeating one while it has a missed or next date (`due`, from
// PimStore::taskDue; null: none), or always while `today` is 0 (unknown);
// any other while not done.
bool taskOpen(const ItemSummary& task, const PimStore::TaskDue* due, uint32_t today);

// Whether a row's box can be ticked: a repeating task's next date waits for
// its missed one, and an ended rule or an unknown date leaves nothing to tick.
bool taskTickable(const TaskRow& task);

// True when no subtask of `child`'s parent other than `child` is open, under
// a parent that is open and does not repeat (spec "Last subtask done": then
// the parent is offered, never ticked).
bool lastOpenSubtask(const PimStore& store, const RecordId& child);

}  // namespace pim::ui
