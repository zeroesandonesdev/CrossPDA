# Proposal: tasks-without-notebooks

## Why

Tasks are filed in notebooks today, but nobody uses the notebook of a task:
the device's Tasks list already shows every notebook and filters by
category (`pim-apps-ui` design D28), and the hub still has a notebook
column on its Tasks screen that the device does not. One item can also be a
note and a task at once, which makes the screens, the Joplin plan and the
coming Projects harder than they need to be. On 2026-12-28 the owner asked
for **tasks to be their own kind of item, with no notebook**, on the device
and in the hub. The owner's data is temporary for now, so the change can be
simple.

## What Changes

- **A task is in no notebook,** including a task that is also an event.
  The rule becomes: an item is in a notebook if it has the note or contact
  role, or the event role without the task role, and is not a project or a
  file. Every other item writes its notebook field (item tag 6) as "none",
  and readers ignore it.
- **A task may also be an event, as one item.** A task with a date and time
  is ticked off as a task and shows on the Calendar and Agenda as an event.
  On the device, task Details gains Event time; on the hub, the Task dialog
  gains a Time row.
- **A task is never a note or a contact.** The apps, imports and the hub
  refuse to make those mixes.
- **A tidy** when a store opens and after every sync session, on the
  device and in the hub (it writes nothing when there is nothing to do),
  splits old note-and-task items into a note and a linked task, and old
  task-and-contact items into a contact and a linked task (an event role
  goes with the task), and clears the
  notebook field of every task. It is safe to repeat and safe against a
  power cut. There are no sync safeguards: the owner syncs once after
  updating each copy.
- **Task filters are categories only.** On the device, the Tasks title
  bar's category filter is the only one; Show... keeps status, due dates
  and sort. The hub's Tasks screen loses its notebook column and the Task
  dialog its Notebook row. Task Details on the device no longer has Move.
- **The Agenda shows tasks whatever its notebook setting**; its task
  categories still apply.
- **The task's old notebook is dropped**, not turned into anything.
- **Imports and plans follow:** the device's Joplin import makes to-dos as
  tasks with no category, and the `joplin-plugin` plan maps Joplin to-dos
  to tasks in no notebook, with no category. A to-do due at a time becomes
  a task and event at that time; one due on a date only, or at local 00:00,
  is a plain task.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `pim-items` (from core-data-model): "Items carry any combination of four
  roles" is modified (the task role is alone or with event); note-and-task
  and task-and-contact are refused and old ones split once.
- `pim-organisation` (from core-data-model): "Every item is in exactly one
  notebook" is removed and replaced, and "A default notebook receives new
  items" is modified: only notes, contacts and plain events are in a
  notebook; tasks lose their notebook once.
- `pim-item-screens` (from pim-apps-ui): "Details menu for settings and
  links" is modified (task Details has Event time and no Move); the Tasks
  list lists tasks in no notebook; new tasks have no notebook.
- `pim-timeline` (from pim-apps-ui): the Agenda's notebook setting doesn't
  hide tasks.
- `pim-import` (from pim-apps-ui): Joplin to-dos import as tasks with no
  category.
- `hub-app` (from hub-sync): the Tasks screen and Task dialog without
  notebooks, and the Task dialog's Time row.
- `joplin-sync` (from joplin-plugin, not built): to-dos map to tasks in no
  notebook.

## Impact

- **Record format:** no new tags and no format version.
  `docs/pim-record-format.md` changes its roles and notebook rules and
  describes the tidy.
- **Firmware:** `lib/PimStore` (the rule, the refusal, the tidy),
  `lib/PimUi` (Joplin import, task rows, Agenda, sample data) and
  `src/activities/pim` (Tasks, task Details with Event time). About 3.6 KB
  of `x4pro` flash (3-5 KB), no new static RAM.
- **Hub:** `hub/shared` store (rule, refusal, tidy) and `hub/desktop` (Tasks
  screen, Task dialog). It starts after `hub-desktop-redesign` group 16.
- **Order:** the firmware store work starts after the `pim-projects` store
  tasks are committed, and the device screens are built one change after
  the other.
- **`pim-projects`:** its "no notebook" rule is widened here, and a new
  task made in a project goes in no notebook (design, "Order with
  `pim-projects`", lists its edits).
- **Archiving:** the MODIFIED and REMOVED deltas need `core-data-model` and
  `pim-apps-ui` archived first (`openspec validate` notes this).
- **Older copies:** old firmware and old hubs show a task with no notebook
  in the default notebook. A mixed item they make is split at a new copy's
  next open.
