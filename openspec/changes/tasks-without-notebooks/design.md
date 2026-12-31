# Design: tasks-without-notebooks

## Context

The owner asked on 2026-12-28 for tasks to be separated from notebooks and
to become an independent object, on the device and in the hub. The plan has
been through an independent review and then a change of direction by the
owner, all on 2026-12-28. The answers that stand:

1. A separate OpenSpec change, not part of `pim-projects`.
2. **A task may also be an event.** A task with a date and time is one item
   with the task and event roles: it is ticked off as a task, and the
   Calendar and Agenda show it as an event. It is in no notebook, like any
   task.
3. **Note and task, and task and contact, are not allowed together.** Old
   items with those mixes are split once into a note (or contact) and a
   linked task. Task and event is not split.
4. **Task filters are categories only.** On the device, the title bar's
   category filter is the only one; Show... has no Category row.
5. **The owner's current data is temporary.** So there are no sync
   safeguards: a simple one-time tidy on first open, on the device and in
   the hub, that is safe to repeat and safe against a power cut on one copy.
6. **Joplin to-dos arrive with no category.**
7. **A task's old notebook is dropped.**

The mock-up is `/mnt/c/Users/Ben/Documents/CrossPDA Tasks mockup.html`
(views d1-d4 and h1-h3), written by
`/tmp/claude-1000/s/350703762142/scratchpad/tasks/gen_tasks.py`, which
reuses the helpers in `/tmp/claude-1000/s/350703762142/scratchpad/proj/gen3.py`
and `/tmp/claude-1000/s/350703762142/scratchpad/gen.py`. The scratchpad is
temporary; copy the generator somewhere durable if it is to be kept.

Review fixes that still apply are marked with their finding, for example
"[H1]".

What exists today (citations checked against HEAD c8285e2d, where `pim-projects` 3.3 and 3.4 are committed):

- **Item roles** are a bit set in item tag 5, in any mix
  (`docs/pim-record-format.md`, "`0x10` Item"; `core-data-model` spec
  `pim-items` "Items carry any combination of four roles"). Tag 6, the
  notebook, is "always written".
- **`pim-projects` 3.1 and 3.2** (commit 9fa21724) added items with no
  notebook: `kNoNotebookRoles = kRoleProject | kRoleFile`
  (`lib/PimStore/include/PimItem.h:34`), used by `normaliseItem`
  (`lib/PimStore/src/PimItem.cpp:208`), `PimStore::notebookOf`
  (`lib/PimStore/src/PimOrganise.cpp:58`), `itemsInNotebook` (:181) and
  `canBeMember` (:44).
- **The device's Tasks list** calls `taskRows` with a zero root
  (`src/activities/pim/TasksListScreen.cpp:185`). `taskRows`
  (`lib/PimUi/src/PimList.cpp:257-261`) builds a notebook set that holds the
  zero ID only for a non-zero root, and `TaskLister::listed()` (:146)
  requires `notebookOf(task)` to be in it. **A task with no notebook would
  not be listed** [H1]. The title bar has the category filter
  (`TasksListScreen.cpp:82-85`); Show... has status, due range and sort
  (:112-130).
- **New tasks** get a notebook at `TasksListScreen.cpp:100`,
  `TaskViewScreen.cpp:160`, `PimRecordScreen.cpp:333-339` (New task from a
  record, `newLinked`), `CalendarScreen.cpp:278` and :297,
  `ShareScreen.cpp:148` and `PimScreen.cpp:447`. Task Details has Move
  (`src/activities/pim/PimRecordSettings.cpp:67`).
- **Task and event on the device today:** the event view shows a task's due
  date (`EventViewScreen.cpp:100`), and an item's Details shows "Task
  settings" or "Event settings" for its other role
  (`PimRecordSettings.cpp:72-73`). There is no way to give a task a time
  from the task's own screens since "Also a" went (`pim-apps-ui` D40).
- **Repeats:** `rememberRepeat` (`lib/PimStore/src/PimRepeats.cpp:7-25`)
  anchors on the event start if the item has the event role, else on the
  task's due date. Task and event items keep this unchanged, because they
  are no longer split.
- **The Agenda** limits items by its timeline notebooks in `shown()`
  (`lib/PimUi/src/PimAgenda.cpp:111-115`).
- **Sample data:** `clearSampleData` finds sample items through
  `itemsInNotebook` (`lib/PimUi/src/PimSampleData.cpp:164`), so it would not
  find tasks with no notebook [H4].
- **Store writes:** `createItem` (`lib/PimStore/src/PimStore.cpp:304`) fills
  a zero notebook with the default one (:309); `saveItem` (:318) sets tag 4
  (changed) to now; both end in `appendStamped` (:393), which stamps each
  field that differs from the stored entry.
- **The device's store opens** in `PimService::begin()`
  (`src/activities/pim/PimService.cpp:113`), called from `src/main.cpp` at
  boot (:751, before the lock screen), on a timer recheck wake (:973) and on
  the first loop pass (:1528).
- **Joplin Markdown import** makes a to-do a note and a task
  (`lib/PimUi/src/PimImportJoplin.cpp:103-133`) and applies its tags as
  categories (`lib/PimUi/src/PimImport.cpp:174`).
- **The hub:** `Store.createItem` (`hub/shared/.../store/Store.kt:171-176`)
  fills a zero notebook; `notebookOf` is at :368. The Tasks notebook column
  is `Panels.TASK_NOTEBOOKS` (`ui/layouts/Screens.kt:26`, slot :74), drawn by
  `TaskNotebooks` (`AppWindow.kt:310`, :1073); `taskLines(..., root)`
  (`TasksData.kt:92-120`) is called from `AppModel.kt:2322`. The Task dialog
  has a Notebook row (`ui/panels/TaskWindow.kt:280`; `TaskDraft.notebook`
  `TasksData.kt:298`, `taskDraftOf` :307), and so does the Event dialog
  (`ui/panels/EventWindow.kt`). The status bar names the item's notebook
  (`AppWindow.kt:619`). New tasks are made at `AppModel.kt:903-908`, :1123,
  :1175, :1313 (`linkNewIn`), :1394, :1867 and :1919.

## Goals / Non-Goals

**Goals:**

- Tasks, including tasks that are also events, are in no notebook.
- No item is a note and a task, or a contact and a task.
- A task can be given a time, and is then also an event.
- Task filters are status, due range and category, on both.
- Old firmware and old hubs can still read new data.

**Non-Goals:**

- Sync safeguards for two copies tidying the same data (the data is
  temporary; see "Accepted risk").
- A new task field for "list" or "folder". Categories already group tasks.
- Changing notes, events or contacts, apart from splitting old mixed items.
- Changing projects or files, apart from the shared notebook rule.

## Decisions

### D1. The notebook rule

An item is in a notebook if and only if:

1. it has neither the project nor the file role; and
2. it has the note or contact role, or it has the event role without the
   task role.

Every other item (a task, a task and event, a project, a file, an item with
no role, an item with only unknown roles) is in no notebook: readers ignore
tag 6, and writers write it as the all-zero ID.

In short: project and file always take an item out; note and contact put it
in; an event is in unless it is also a task.

- **Firmware:** `pim-projects`' `kNoNotebookRoles` (project and file) stays
  as it is, and gives rule 1. A new constant `kNotebookRoles = kRoleNote |
  kRoleContact` and one helper in `PimItem.h` give rule 2:

  ```
  inNotebook(r) = (r & kNoNotebookRoles) == 0 &&
                  ((r & kNotebookRoles) != 0 || (r & (kRoleEvent | kRoleTask)) == kRoleEvent)
  ```

  `normaliseItem` (`PimItem.cpp:208`), `notebookOf` (`PimOrganise.cpp:58`)
  and `itemsInNotebook` (:181) use `!inNotebook(roles)` where they use
  `kNoNotebookRoles` today. `canBeMember` (:44) keeps using
  `kNoNotebookRoles` unchanged. `createItem` (`PimStore.cpp:309`) fills the
  default notebook only when `inNotebook` is true.
- **Why note and contact win over task:** an old note-and-task item keeps
  its notebook until the tidy splits it, so it stays in Notes, and the
  split's note keeps the notebook with no extra case.
- **Hub:** the same helper in `Store.kt` (`notebookOf` :368, `createItem`
  :171-176, and the notebook queries) and in `Item.kt` `normaliseItem`
  (:158), which zeros tag 6 for an item not in a notebook [M8]. Inbox
  adoption skips items not in a notebook.
- **Unknown roles and no roles [M2]:** an item with no roles, or with only
  unknown roles, is in no notebook when read, but its stored tag 6 is kept:
  the device never edits such items, and the tidy (D4) leaves them alone.
  Its tag 6 may name a notebook that was deleted later; that is harmless,
  because it is never read (the format doc says so, task 1.1).

### D2. Which roles may be combined

- Note, event and contact: any combination, as today.
- Task: alone, or with event. **Task and event is one item**, as answer 2.
- Not allowed: task with note, task with contact. Task with project or
  file: the apps never make these, and the store leaves them alone.
- **The refusal [M7]:** `validateItem` (`lib/PimStore/src/PimItem.cpp`)
  sees only the item being saved, so `ItemError::TaskMixed` (a clearer name
  than "TaskNotAlone", now that task and event is allowed) is defined from
  it alone: an item with the task role and the note or contact role is
  refused. It applies to `createItem` and `saveItem`, so to the apps,
  imports and share. Received records skip validation as today; the tidy
  (D4) splits them at the next open.
- **The device's Joplin import** makes to-dos as plain tasks in the same
  task as the refusal (task 3.1), so it never hits it.
- **The hub** refuses the same way in `Store.createItem` and `saveItem`
  (task 5.1).

### D3. A task with a time

- **Device:** task Details gains **Event time**. It opens the event time
  choices already used by events (start, end, all day) and adds the event
  role; a "Remove event time" line removes the event role and its fields.
  The start offered first is the task's due date (today if it has none).
  The task view shows a "Time" line when there is one. The item is still
  opened from Tasks as a task. The Calendar and Agenda show it at its time,
  with its tick box, as they already do for task and event items. Its due
  date stays its own field; the Calendar and repeats use the event start
  (`rememberRepeat`, unchanged). So giving a repeating task a time moves
  its repeat anchor from the due date to the event start; the Event time
  choice says so when the task repeats.
- **As built (4.3):**
  - *Adding a time:* task Details, **Event time** on a task with none
    offers All day and Start (the same `editEventTime()` popup, without
    the Date and End lines). The event starts on the due date, so a
    repeating task (which always has a due date) keeps its anchor date and
    no warning is needed; without a due date it starts today, and without
    a clock the date picker comes first. Start makes a one-hour event
    (`startEvent`); End is then set from Event time again, which now shows
    the full Date, All day, Start and End popup.
  - *Removing it:* **Remove event time** is its own Details line, shown
    only when the task has a time, after a confirmation ("Remove the event
    time? Its alarms and location go too."). `removeEventTime()` makes the
    start's date the due date when the task repeats (the anchor the user
    has been seeing, even if the due date was different) or has no due
    date (its only date), clears the excluded dates and removes the event
    role. Changed dates of a series stay as one-off events, as Repeat >
    None already leaves them; there is no refusal.
  - *Repeat and Due date:* on a task with a time, task Details **Repeat**
    opens the event's Repeat (`editEventPart(EventPart::Repeat)`), so both
    count from the start. **Due date** stays shown and settable but does
    not restart the repeat (the simpler choice: hiding it would need a
    second Details list); the schedule follows the start.
  - *Event settings* stay on the task view of a task with a time, for
    Location and alarms.
- **Hub:** the Task dialog gains a **Time** row (start, end, all day) in
  its dates group; setting it adds the event role, clearing it removes it.
  A task and event opens in the Task dialog. The Event dialog, if it opens a
  task and event (from the Calendar), hides its Notebook row.
- **No notebook:** a task and event follows D1 (no notebook). The Agenda's
  notebook setting does not hide it (D6).
- **Why one item:** the owner's answer; it keeps one tick and one title,
  with no link to keep in step.

### D4. The tidy

One routine, `tidyTasks`, on the device (`lib/PimStore`, a `PimStore`
member) and in the hub (`Store.kt`). When nothing needs doing it costs one
pass over the in-memory summaries and writes nothing, so it can run often.

**When it runs:**

- **Device: a "tidy due" flag** in `PimService` (`tidyDue`), set by
  `begin()` and by every `reloadAfterStoreChange()`, so after the store
  opens, after a sync session changed the store [M2] (`checkStoreChanges()`)
  and after a restore (the restore screen calls `reloadAfterStoreChange()`).
  `PimService::tidyIfDue()` runs the tidy when the flag is set, nothing
  while a foreground sync holds the store.
- **Device, where [M7]:** `src/main.cpp` calls it right after
  `checkStoreChanges()` at the start of each loop pass, before any screen
  reads the store again, and in the first-loop-pass block after both
  branches (`begin()`, or `runPendingBackup()` after an early open), so a
  boot's tidy runs right after the open and its backup check. The flag is
  set only once the store is open, after the first frame. It never runs on
  a timer recheck wake that sleeps again (`begin()` is called, but the loop
  is never reached), nor on the way to sleep: a sync stopped for sleep
  leaves the flag for the next boot's open, which sets it anyway.
- **Device, backup first:** when the work list has splits, the device
  writes a backup first, whatever the 7-day rule says, once a boot. It is an
  update backup (`-update.log`, as the tidy follows an update), so it never
  shares a name with the regular backup the same boot may have just written.
  If it fails (clock not set, or the write failed), the tidy waits for the
  next open, logged. A tag 6 clear alone needs no backup.
- **Device, a failed step** stays due: the flag is set again, and the tidy
  runs at most 3 times a boot (`kTidyTries`); after that it waits for the
  next open, logged.
- **Device, background sync** waits while the tidy is due
  (`tidyPending()` pauses it), so no session reads a mixed item.
- **Hub:** when the store opens, and at the end of every sync session [M2].
  As built (5.2, 2026-12-31): the hub's session tidy runs at the end of the
  device's direction (after Inbox adoption, before the hub sends its
  records), not after Done, so its splits and clears go back to the device
  in the same session and both copies end the same; an aborted session is
  tidied at the next session or start. The open tidy is skipped after an
  unclean open (unfinished restore, damaged fields); a hub restore tidies
  afterwards. Every hub tidy that splits takes an update backup first and
  does nothing if that fails.

**Work list first [M10].** The summaries change while the tidy writes, so it
first collects its work in a PSRAM `PVector` of `{RecordId, kind}` (17 bytes
each): about 34 KB for 2,000 items, freed at the end. Then it works through
the list, reading each item again from the store. It looks at every item,
hidden private items (`PimStore::Hidden::Include`) and trashed items
included. It does two things.

**1. Split note-and-task and task-and-contact items.** For each item X with
the task role and the note or contact role. If X also has the event role,
the event goes with the task [H1]: X would otherwise be an event with no
start fields left, which `validateItem` refuses (`EventWithoutStart`,
`PimItem.cpp:254`), and "a task with a time is one item" (D3).

| What | X (the note or contact) | Y (the task) |
| --- | --- | --- |
| ID | X | worked out from X, first XOR 0x01 (see "Y's ID") |
| Roles | X's roles without task and event | task, plus event if X had the event role |
| Title, private | kept | copied |
| Trashed at (tag 8) [M5] | kept | copied: a trashed X gives a trashed Y |
| Body | kept | empty; the note is linked |
| Notebook | kept | none |
| Task fields (tags 512-767) | removed | moved |
| Event fields (tags 768-1023) | removed | moved, if X had the event role |
| Repeat rule and excluded dates (tags 9, 10) [M1] | removed (see below) | moved together with the event fields if X had the event role; else moved if Y has a due date |
| Source fields (tags 32-36, including the raw source hash, tag 36) | kept | copied, so a Joplin re-import finds the task |
| Note position, contact fields, other fields | kept | none |
| Created, changed, stamps | as for any write | created and changed now for a new Y; stamps by the store's usual diff (see "Writes") |

A note or contact keeps no repeat rule: today a repeat needs an event start
or a task due date (`PimRepeats.cpp:7-25`), so once X has neither role,
tags 9 and 10 always move together to Y (if Y has an event start or a due
date) and are removed from X.

Links:

| Link | What happens |
| --- | --- |
| New type 1 "attached", from Y to X | made, ID worked out from X, first XOR 0x02 |
| Type 2 "subtask of", X at either end | re-pointed to Y, same link ID |
| Type 3 "occurrence of", to X [M1] | re-pointed to Y, same link ID, if Y takes the event role (the changed occurrences belong to the series) |
| Type 4 "has tag" from X | stays, and a copy from Y is made unless Y has it, ID worked out from the link's ID, first XOR 0x01 |
| Type 5 "in project" from X | stays, and a copy from Y as for tags |
| Types 1, 6 and unknown types | stay on X |

The order is: write Y; write the new link; re-point the subtask and
occurrence links; write the tag and project copies; last, save X without
the task and event roles and their fields.

- **Writes [M4]:** the split decodes X (and a reused Y) and encodes them
  again; the tag 6 clear does not (see part 2). The tidy writes Y and X with `writeItem(item, /*validate=*/false)`
  (`PimStore.cpp`, private), as the store does for its own managed changes,
  and logs any failure and goes on with the next item. `writeItem` ends in
  `appendStamped`, which stamps only the fields that differ from the stored
  entry, so writing an unchanged record stamps nothing new. Tag 4 is set to
  now only when another field differs. A new Y is an ordinary new record:
  no stamp exception. The hub does the same with its own `writeItem`.
- **Y's ID [H2]:** worked out from X in a fixed order: first byte XOR
  0x01, then 0x03, 0x05, ... (review of groups 1-2, 2026-12-31).
  - **No record:** Y is written there as new.
  - **A live task** (task role, no note or contact role; a resume after a
    power cut, or old firmware put the task role back on X after an earlier
    split): Y is reused. Its task fields are replaced by X's current ones,
    and its event fields and tags 9 and 10 by X's if X has the event role;
    its tag 6 is zeroed; it is written with the diff above. On a plain
    resume nothing differs, so nothing new is stamped.
  - **Anything else** (a deletion marker, a record that is not an item, a
    note, contact or mixed item): taken; the next ID in the order is tried.
    Reusing only a real task stops X and Y flipping roles on every open.
  - Link IDs follow the same order from their base (X from XOR 0x02 by
    even steps; a copied link's ID from XOR 0x01 by odd steps); a live link
    of the same type to the same record is reused.
  - Category and project copies are skipped when Y already has that link
    (at most one per pair).
  - X is always saved last without the task role (and with tag 6 zeroed if
    it is in no notebook after the split, a note and project), so X is never
    left mixed after a full run.
- **Why IDs worked out from X:** so a tidy cut off by a power cut finds the
  task and links it already wrote and doesn't make a second task. The fixed
  order also gives two copies the same IDs; it does not make their edits
  agree (D5).
- **Safe against a power cut:** each write is one log entry, already atomic.
  X is saved last, so a cut leaves X still mixed; the next run finds Y, the
  link and the copies by their IDs, writes only what is missing or
  different, and saves X.
- **Safe to repeat:** after a full run no item is mixed.
- **What the user sees:** "Fencing ideas" (note and task) becomes the note
  "Fencing ideas" in its notebook and the task "Fencing ideas" in Tasks with
  the note linked, its due date, priority, category and subtasks unchanged.
  The task's body is empty. A note, task and event becomes a note and a
  task with a time.

**2. Clear tag 6 on tasks.** Every item with the task, project or file role
that is not `inNotebook` (D1), and whose tag 6 is not all-zero, gets tag 6
cleared. Task and event items are included. Items with no roles, and items
with only unknown roles, are left alone [M2 of the first review].

- **The write:** a store-internal `clearNotebookField(id)` reads the stored
  entry, sets tag 6 to the all-zero ID and appends it through
  `appendStamped`, then zeros the summary's notebook. The entry is never
  decoded into an `Item` and encoded again, which would drop wrong-size
  fields, retired tags, fields of roles the item lacks and default values
  written out (priority 1), and stamp those changes. Only tag 6 differs, so
  only tag 6 is stamped. Tag 4 is
  not touched, so "changed" times and lists sorted by them stay. It does not
  use `saveItem`, which sets tag 4 and runs the save hooks. The hub uses its
  `Store.writeRecord` (`Store.kt:111`) the same way, with tag 4 unchanged
  [M8].
- **Old firmware may write the default notebook back** when it saves a task.
  New readers ignore it, and the next run clears it again.

**The screen [M8 of the first review]:** on the device the tidy runs on the
Arduino loop task, which owns the store; the store lock
(`PimService::RtosStoreLock`) is taken per item. If the work list has more
than 50 items, it first draws one plain screen, "Updating tasks... This
happens once, after an update.", under a `RenderLock` for that draw only,
then works with the watchdog fed per item, then the current screen is drawn
again in full (`ActivityManager::requestFullRedraw()`, through the screen's
own `requestUpdate()`, so a status-strip tick can't make it a partial push
that leaves the wait screen showing). A frame already asked for is drawn
first (`requestUpdateAndWait()`), so it can't land on top of the wait
screen. There is no count. A store of 2,000 tasks in notebooks needs about
10-30 s once (one read and one log append per task, at an estimated 5-15 ms
each). The hub needs no screen.

### D5. Accepted risk: two copies tidying before they sync

The tidy has no sync safeguards (answer 5). If the device and the hub both
tidy the same item before they sync, both make Y with the same ID (D4), but
with different stamps, so the merge may keep either copy's version of a
field changed in between, and deletions made on one copy after its tidy can
come back from the other's newer writes. The owner should **sync once after
updating each copy**, before editing tasks; if a split task comes back or
looks doubled, delete the extra one. Old firmware's Joplin re-import after a
tidy can also update the wrong one of the two items (it keeps the first item
with a matching source reference, `PimImport.cpp:136`); the same advice
applies.

### D6. Device screens

- **Tasks list [H1]:** `TaskLister::listed()` (`PimList.cpp:146`) skips the
  notebook test for an item that is not `inNotebook`, and `taskRows` builds
  no notebook set for a zero root (the only way Tasks calls it). The title
  bar's category filter (`TasksListScreen.cpp:82-85`) stays the only
  category filter; Show... keeps status, due dates and sort, and gains a
  Project row from `pim-projects` (its D17, owner 2026-12-30).
- **New tasks:** made with no notebook from every place listed in Context,
  including New task from a record (`PimRecordScreen.cpp:333-339`).
  `normaliseItem` zeros it anyway, so a missed place is harmless.
- **Task Details:** Title, Due date, Event time, Remove event time (only
  with a time), Priority, Repeat, Category, Link, Private and Copy. Move goes (`PimRecordSettings.cpp:67`
  for the task view). `pim-projects` adds Projects later.
- **Event Details** for a task and event: no Move (it has no notebook).
  Plain events keep Move.
- **A split item:** the note view lists the task under linked items; the
  task view lists the note. No new screen.
- **Agenda:** `PimAgenda.cpp` `shown()` passes an item that is not
  `inNotebook`, so tasks and task-and-event items show whatever the
  timeline notebooks say; the Agenda's task categories still apply. A task
  and event is filtered by the **task** categories, not the event ones
  (replacing "A task that is also an event follows Events" in
  `pim-apps-ui` design D28's per-kind filters), so the Tasks category
  filter covers every task.
- **Calendar:** shows task and event items as today; it has no notebook
  filter. New tasks from its Tasks mode get no notebook.
- **Notebook screens:** counts and "is it empty" leave out tasks (D1), so
  tasks no longer stop a notebook from being deleted.
- **Sample data [H4]:** `clearSampleData` also scans the summaries for
  items that are not `inNotebook` and deletes those with the sample source
  (`kSampleReference`). `CMD:PIMSAMPLE` makes tasks with no notebook.
- **Clean-up (task 4.6):** remove the note-and-task and task-and-contact
  branches (for example "Contact settings" on a task and "Task settings" on
  a note or contact, `PimRecordSettings.cpp:72-75`). The task-and-event
  code (`EventViewScreen.cpp:100`, "Event settings" on a task) stays.

### D7. Imports

- **Joplin Markdown import** (`PimImportJoplin.cpp:103-133`) [M6]: a to-do
  becomes a plain task with its body, due date and completion, in no
  notebook and with **no category** (its tags are not applied at
  `PimImport.cpp:174`). A plain note is unchanged.
- **Dated to-dos (owner, 2026-12-28):** Joplin keeps a to-do's due as a
  timestamp, so a "date only" due is one at local midnight. The importer
  already parses the value (`DateValue`, `PimImportJoplin.cpp:113-121`).
  - A due that is a date only, or a timestamp at local 00:00, gives a plain
    task with that due date [M9].
  - A due **date and time** gives one task and event item: the due date is
    the local date, the event starts at the local time and ends at the same
    time (Joplin has no length), not all day. It is in no notebook (D1) and
    shows on the Calendar and Agenda at that time.
- **Re-import [M3]:** the sink only matches existing items whose roles meet
  the format's role mask, and Joplin's mask is the note role
  (`PimImport.cpp:19-20`, used at :122-129). Plain-task to-dos would never be
  found, so a re-import would make them again. The mask for Joplin becomes
  note or task. After the tidy, the note and the task both carry the
  import's source fields (D4), so the match is also made role-aware: it keys
  by reference and "task or not", so a to-do updates the task and a note the
  note.
- **iCalendar** VTODO import makes plain tasks already
  (`PimImportICalendar.cpp:319`); it stops passing a notebook.

### D8. Hub screens

Built after `hub-desktop-redesign` group 16, which changes the same files.

- **Tasks screen:** the notebook column goes (`Screens.kt:26`, :74;
  `AppWindow.kt:310`, :1073). The filter row: Category (`CategoryChooser`,
  16.3), Show, Due, Sort by, Look up (16.12). `taskLines` loses `root`
  (`TasksData.kt:92-120`; `AppModel.kt:2322`).
- **Task dialog:** no Notebook row (`TaskWindow.kt:280`;
  `TaskDraft.notebook` `TasksData.kt:298`, `taskDraftOf` :307); a Time row
  (D3). The details pane and the status bar (`AppWindow.kt:619`) name no
  notebook for a task.
- **New tasks:** no notebook on every path (`AppModel.kt:903-908`, :1123,
  :1175, :1313 `linkNewIn` for a task, :1394, :1867, :1919).
- **Notes:** a split note shows its task as a link chip in its info strip
  (`hub-desktop-redesign` 15.9).
- **Clean-up (task 6.4):** remove note-and-task and task-and-contact code;
  keep task and event.

### D9. Older copies

| What | Old firmware or old hub |
| --- | --- |
| A task with tag 6 all zero | Shown in the default notebook; may write that notebook back on save (ignored, and cleared at the next open by a new copy) |
| A split note and task | Two linked items, as any note attached to a task |
| A task and event | As today |
| Making a note and task | Old firmware's Joplin import can; a new copy splits it at its next open |
| Notebook counts | Count tasks in the default notebook |

No sync message changes and no format version.

### D10. Joplin to-dos (the `joplin-plugin` plan, not built)

- A Joplin to-do maps to a CrossPDA task in no notebook; the plugin keeps
  its Joplin notebook. A task made in CrossPDA goes to one Joplin notebook
  chosen in the plugin's settings (default "CrossPDA tasks").
- A to-do arrives with **no category**; the plugin keeps its tags.
- A to-do due at local 00:00 (Joplin's "date only") maps to a plain task
  with that due date. A to-do due at any other time maps to a task and event
  item at that time, as the device's import does (D7; owner, 2026-12-28).
- A task and event goes back to Joplin as a to-do due at the event's start
  (date and time). A plain task goes as a to-do due at local 00:00 on its due
  date [M9].

### D11. Flash budget

Estimates for `x4pro`:

| Part | Estimate |
| --- | --- |
| Notebook rule, `TaskMixed` refusal, the `taskRows` fix [H1], sample clean-up [H4] | 0.5 KB |
| `tidyTasks`: the split with flipped IDs, link re-point and copies, `writeNewItem` | 1.5 KB |
| Tag 6 clear with its own write, the hook at open, the one plain screen | 0.4 KB |
| Joplin import as tasks with no category, dated to-dos as task and event, role-aware re-import | 0.4 KB |
| Task Details: Event time and Remove event time; Move gone; Agenda rule | 0.6 KB |
| Strings | 0.2 KB |
| **Total** | **about 3.6 KB (range 3-5 KB)** |

The clean-up in task 4.6 should give back about 0.5 KB. With `pim-projects`
(about 36 KB still to come) the two need about 40 KB of the 70,878 B left
under the 97% limit (x4pro 6,286,114 B at 9fa21724), leaving about 31 KB.
Measured again before 3.1. Every firmware
task records `x4pro` flash, static RAM, free heap and the largest block,
and the default build, which must not change (`CROSSPDA_PIM`).

### D12. Testing

- **Fixtures** (`test/pim_fixtures/tasks/`, written by
  `sync/make_sync_fixtures.py`, read by C++ and Kotlin):
  - a store with a note-and-task (with a subtask, a category, a project link
    and a file), a task-and-contact, a trashed note-and-task [M5], a repeating
    note-and-task-and-event with a changed occurrence (X ends a plain note;
    Y is the task and event with the repeat, excluded dates and the type 3
    link) [H1, M1], and a task and event; the expected store after the tidy;
  - a split item whose X old firmware made mixed again, with an edited due
    date: the tidy carries the due date to the existing Y and X ends
    unmixed [H2];
  - a mixed item whose flipped ID is a deletion marker: Y gets a fresh ID
    [H2];
  - the same store with the tidy cut off after each write;
  - tasks and task-and-event items with notebooks, before and after the
    clear (tag 4 and other stamps unchanged);
  - an item with only unknown roles and a notebook, and one with no roles,
    left alone;
  - `card/`: a store log with 2,000 tasks in ten notebooks and 20 mixed
    items, for the emulator and the owner's timing (task 3.5), because
    `CMD:PIMSAMPLE` can't make mixed items once the refusal exists.
- **Host tests:** D1 for every role mix; the refusal; `taskRows` with tasks
  in no notebook; the sample clean-up; the tidy with a cut after each write
  then a re-run, and a second run that writes nothing; the clear; the
  Joplin import with no category, a midnight due as a plain task, a timed
  due as a task and event, and a re-import that finds a plain-task to-do
  [M3, M9]; the Agenda rule.
- **Hub tests:** the same rule, refusal and tidy against the fixtures, the
  tidy at the end of a sync session, and the tag-6-only write; the
  Tasks screen with no notebook column; the Task dialog with no Notebook
  row and a Time row.
- **Emulator:** the Tasks list and its filter, task Details with Event
  time, a task and event in the Calendar and Agenda, a split item from both
  ends, the plain screen with the `card/` store.
- **Owner checks on hardware:** update, check the time and the counts, then
  sync once with the updated hub.

## Order with `pim-projects` [M9]

- **Group 3 here starts after the `pim-projects` store tasks are done:**
  its 3.3 and 3.4 are committed (c8285e2d), and group 3 waits for its 3.5,
  which is being finished. Task 3.1 here then changes the three uses of
  `kNoNotebookRoles` to `inNotebook`, leaving the constant and
  `canBeMember` as `pim-projects` built them.
- **Device UI group 4 is coordinated with `pim-projects` group 4:** both
  change task Details (`PimRecordSettings.cpp`) and the new-item paths. One
  is finished before the other starts.
- **Hub:** `pim-projects` 5.1 and this change's 5.1 share the `inNotebook`
  helper in `Store.kt`; whichever is built first writes it.
- **Edits `pim-projects` needs** (for the coordinator; not made here):
  - design D11, "A new item joins the project and goes in the default
    notebook": a new task goes in no notebook; notes, events and contacts
    still go to the default notebook. The same in its "Decided" answer
    about items made in a project;
  - design D4's table row on notebook counts and the sample clean-up: the
    sample clean-up now also scans items with no notebook;
  - mock-up view d8 (generator `proj/gen3.py:527` and :532): the phone's
    "In Bathroom renovation, in the default notebook." becomes "In Bathroom
    renovation."; the caption "...goes to the default notebook, because
    projects have none." becomes "The new task is already in the project.
    Tasks have no notebook.";
  - tasks 5.1, the notebook-rule bullet: use the shared `inNotebook` helper
    (D1 here), not a project-and-file-only rule;
  - its `pim-item-screens` delta, wherever a new task from a project is said
    to go to the default notebook.

## Overlap with `hub-desktop-redesign` group 16

- **16.6 pane dividers:** removing the Tasks notebook column removes one
  divider. Build after 16.6.
- **16.7, 16.11:** the Calendar side table and Paste make tasks; they get no
  notebook.
- **16.12 Find:** the Look up box sits in the filter row rearranged here.
- **16.3 (done):** the Tasks `CategoryChooser` is reused.

## Risks / Trade-offs

- **Two copies tidying before a sync** (D5): the owner syncs once after
  updating.
- **Task notebooks are gone**, and the old notebook is not kept anywhere.
- **A split task has an empty body**; its text is in the linked note.
- **Old firmware writes the notebook back** on save until every copy is
  updated; a new copy clears it at its next open.
- **`pim-projects` code changes** (three call sites), covered by its tests.

## Migration Plan

D4 is the migration: no format version, no sync change. Update the hub and
the device, then sync once.

## Decided 2026-12-28

The owner's answers after the change of direction:

1. **A task gets a time in task Details** (Event time, Remove event time);
   the hub's Task dialog gets a Time row (D3; mock-up d4 and h2).
2. **The plain "Updating tasks..." screen is shown** when the tidy has more
   than 50 writes (D4).
3. **Joplin to-dos with a date and time become a task and event**, keeping
   the time; to-dos with only a date become plain tasks (D7, D10).
4. **Commit the plan and build it alongside `pim-projects`**, in the order
   above.

Earlier answers that still stand are in Context (1, 4, 6 and 7).
