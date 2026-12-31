# Tasks: tasks-without-notebooks

Planned 2026-12-28; revised the same day after an independent review and
again after the owner's change of direction (task and event allowed, a
simple one-time tidy, no sync safeguards). Nothing is built yet.
Device-only checks are marked **(device)** and are the owner's.

**Every firmware task records**:
- the `x4pro` flash size, against design D11's estimate (about 3.6 KB, range
  3-5 KB; about 31 KB stays free with `pim-projects`) and the 6,356,992 B limit, and what is left for `pim-projects`;
- static RAM;
- free internal heap and the largest free block at the Launcher, before and
  after;
- the default X4 build size, which must not change (all code is under
  `CROSSPDA_PIM`).

The starting point was `x4pro` 6,286,114 B (commit 9fa21724). Measure again
before 3.1, because `pim-projects` is moving it.

**Order (design, "Order with `pim-projects`"):** group 3 starts after the
`pim-projects` store tasks are done: its 3.3 and 3.4 are committed
(c8285e2d), and group 3 waits for its 3.5. Group 4 is
coordinated with `pim-projects` group 4: one is finished before the other
starts. Group 6 starts after `hub-desktop-redesign` group 16.

## 1. Record format docs

- [x] 1.1 In `docs/pim-record-format.md`:
  - tag 5's row: note, event and contact combine freely; the task role is alone or with event only (design D2);
  - tag 6's rule: the item is in a notebook only as design D1 says; every other item writes all-zero and readers ignore it. This replaces "Project and file items have no notebook", keeping its old-reader notes; an item with no roles or only unknown roles keeps its stored tag 6, which may name a deleted notebook, harmlessly;
  - the one-time tidy: the split of note-and-task and task-and-contact items, with the field and link tables (the event goes with the task), the flipped IDs and what happens when one is taken, and the tag 6 clear (D4);
  - the spec coverage list.

  Verify with a review against design D1, D2 and D4
- [x] 1.2 In `docs/pim-sync-protocol.md`: Inbox adoption skips items that are not in a notebook (D1); a note that both copies should sync once after updating (D5). Verify with a review

## 2. Shared fixtures

- [ ] 2.1 `test/pim_fixtures/tasks/`, with the README updated, written by the extended `sync/make_sync_fixtures.py` (design D12):
  - a store with a note-and-task (with a subtask, a category, a project link and a file), a task-and-contact, a trashed note-and-task, a repeating note-and-task-and-event with a changed occurrence, and a task and event; the expected store after the tidy (the event, its repeat and the occurrence link go to the task);
  - a split item that old firmware made mixed again with an edited due date, and a mixed item whose flipped ID is a deletion marker;
  - the same store with the tidy cut off after each write;
  - tasks and task-and-event items with notebooks, before and after the clear, with tag 4 and other stamps unchanged;
  - an item with only unknown roles and a notebook, and one with no roles, left alone;
  - `card/`: a store log with 2,000 tasks in ten notebooks and 20 mixed items.

  Verify both the C++ and Kotlin tests read them (they fail until groups 3 and 5 are done), and that regenerating leaves every existing fixture byte for byte the same. The fixtures and generator are written (2026-12-31; `card/` is made with `--card DIR`, not committed); the "both read them" check lands with 3.2 (C++) and 5.2 (Kotlin)

## 3. Firmware store (`lib/PimStore`, `lib/PimUi`)

- [x] 3.1 The notebook rule and the refusal, with what depends on them:
  - `kNotebookRoles` and `inNotebook()` in `PimItem.h` (D1); `normaliseItem` (`PimItem.cpp:208`), `notebookOf` (`PimOrganise.cpp:58`) and `itemsInNotebook` (:181) use it; `kNoNotebookRoles` and `canBeMember` unchanged; `createItem` (`PimStore.cpp:309`) fills the default notebook only for an item in a notebook;
  - `ItemError::TaskMixed` in `validateItem`, from the saved item alone: task with note, or task with contact (D2);
  - `taskRows` lists tasks with no notebook: `TaskLister::listed()` (`PimList.cpp:143`) skips the notebook test for an item not in a notebook, and no notebook set is built for a zero root (D6);
  - `clearSampleData` (`PimSampleData.cpp:164`) also deletes sample items not in a notebook, found by `kSampleReference`; `CMD:PIMSAMPLE` makes tasks with no notebook (D6);
  - the Joplin import saves to-dos with no note role, no notebook and no category (`PimImportJoplin.cpp:103-133`; tags not applied at `PimImport.cpp:174` for to-dos): a due date only, or a due at local 00:00, gives a plain task; any other due time gives a task and event starting and ending at that time (D7).

  Verify host tests: D1 and the refusal for every role mix; `taskRows` lists a task with no notebook, a task and event, a subtask of one, and a task still in an old notebook; the sample clean-up removes a sample task and keeps a real one; a Joplin to-do imports as a task with no category, a date-only or midnight to-do as a plain task, and a timed to-do as one task and event at its time; the `pim-projects` tests unchanged; a notebook holding only old tasks can be deleted. Measure
- [x] 3.2 `tidyTasks` (D4):
  - the work list first, in a PSRAM `PVector` of `{RecordId, kind}` (about 34 KB for 2,000 items), freed at the end; hidden private and trashed items included;
  - the split: X loses the task and event roles, Y takes task, and event if X had it, with the event fields, tags 9 and 10 and the type 3 links; trashed at copied; source fields (tags 32-36) copied;
  - Y's ID: worked out in a fixed order (XOR 0x01, 0x03, ...); a live task there is reused, its task fields replaced by X's, by a diff-stamped write; anything else is taken; the same for link IDs; no copy of a category or project link Y already has;
  - every write through `writeItem(..., validate=false)`, failures logged; X saved last;
  - the tag 6 clear through `clearNotebookField` (tag 4 untouched; items with no roles or only unknown roles left alone).

  Verify host tests with the fixtures of 2.1: the expected store, a cut after each write then a re-run, a second run that writes nothing, the old-firmware re-mix, the deletion-marker case; measure
  - Built as `PimStore::tidyWork()`, `tidyStep()` and `clearNotebookField()` (`PimTidy.cpp`), tested by `test/pim_store/TidyTest.cpp` (the four `tidy/` cases, a power cut after each entry the C++ run appends, and a stored task with odd fields that only tag 6 changes on). Every split comes before the first tag 6 clear, so the count of writes doesn't depend on item order (record format and fixtures say so). The split re-encodes X and Y through `writeItem`; the tag 6 clear works on the stored entry.
- [ ] 3.3 The hooks (D4): one hook in `src/main.cpp`'s first-loop-pass block (:1515-1539) after both branches, with a once-per-boot flag, after `runPendingBackup()` and `begin()`'s backup check, never on a recheck wake; in `PimService::checkStoreChanges()` after a sync session, before the reload; after a restore. The one plain "Updating tasks..." screen when the work list has more than 50 items, drawn under a `RenderLock` for that draw only; the store lock per item; the watchdog fed per item. Verify the emulator with the `card/` store, a sync that brings a mixed item, and the i18n and clipping gates for "Updating tasks..."; measure
  - Code done: `PimService::tidyIfDue()`, due after `begin()` and after every `reloadAfterStoreChange()` (sync and restore); `src/main.cpp` runs it right after `checkStoreChanges()` and after `begin()` in the first-loop-pass block. A backup first when there are splits; failed steps stay due (3 runs a boot); background sync waits while it is due; a full redraw after the wait screen (design D4). The i18n build gates, clipping selection and highlight checks, translation spacing and confirmation translation tests pass. **Not yet checked on the emulator.**
- [x] 3.4 Joplin re-import and iCalendar (D7): Joplin's role mask becomes note or task (`PimImport.cpp:19-20`, used at :122-129); the role-aware source match in the sink (`PimImport.cpp:122-177`); iCalendar stops passing a notebook for VTODOs. Verify host tests: a re-import finds a plain-task to-do and makes no second one; a re-import after the tidy updates the task with the new due date and the note stays a note; measure
  - Sizes for 3.1-3.4 (2026-12-31): X4 Pro flash 6,333,518 B (+7,384 B over 6,326,134 B; the tidy's own symbols 5,722 B, the rest the 3.1/3.4 import, list and sample changes and two strings); RAM 117,068 B, unchanged; no new internal-heap allocation (the work list is PSRAM). Default (X4/X3) build unchanged: 5,455,011 B, RAM 67,920 B, same symbols.
- [ ] 3.5 **(device)** Time the tidy: copy the `card/` store to the card (after a backup), update, and record the first open's time, the log growth, peak PSRAM during the tidy, and the internal free heap and largest internal block before and after the tidy (the serial `Tasks tidy:` line gives the time)

## 4. Device UI (`src/activities/pim`, `lib/PimUi`; coordinated with `pim-projects` group 4)

- [ ] 4.1 Tasks list: the title bar's category filter stays the only category filter (`TasksListScreen.cpp:82-85`); Show... keeps status, due dates and sort (the Project row is `pim-projects` 4.7). Verify the emulator with the `card/` store; measure
  - No code change needed: the Tasks list already lists every task with a zero root and has only the title bar's category filter (`pim-projects` 4.7 added the Project row). **Emulator check not done** (agents may not run it).
- [ ] 4.2 New tasks with no notebook from every place (`TasksListScreen.cpp:100`, `TaskViewScreen.cpp:160`, `PimRecordScreen.cpp:333-339`, `CalendarScreen.cpp:278` and :297, `ShareScreen.cpp:148`, `PimScreen.cpp:447`); Move goes from task Details and from Event Details for a task and event (`PimRecordSettings.cpp:67`). Verify the emulator on each path; measure
  - Code done: `PimScreen::newTask()` has no notebook parameter, so every caller makes tasks with no notebook (Tasks list, task view, record New task, contact view, button action, project view); the Calendar's new to-do and Share's new task too. Move shows only for an item in a notebook (`inNotebook()`), so not for a task or a task and event. **Emulator check not done.**
- [ ] 4.3 Task Details: Event time (the event time choices; adds the event role) and Remove event time; the task view's Time line (D3). Verify the emulator: a task given a time shows in the Calendar and the Agenda with its tick box, and removing the time takes it off; the i18n and clipping gates for the new strings; measure
  - Code done: task Details has Event time (on a task with a time, the event time choices; on one without, the same popup with only All day and Start, on the due date, today without one, the date picker without a clock) and, once it has a time, Remove event time (after a confirmation; the start's date becomes the due date when the task repeats or has none; excluded dates cleared; changed dates stay one-off events). On a task with a time, Repeat opens the event's Repeat and Due date no longer restarts the repeat. The task view's line is "Time" and opens Event time. Helpers `startAllDayEvent()` and `removeEventTime()` (`PimEventEdit`) with host tests `PimEventEdit.TaskEventTime` and `PimEventEdit.RemovingARepeatingTaskTime` (weekly and monthly, due date different from the start). Two new strings (`STR_PIM_REMOVE_EVENT_TIME`, `STR_PIM_REMOVE_TIME_CONFIRM`); `scripts/gen_i18n.py` run; gates passed 2026-12-31: `test_i18n_build_gates`, `test_clipping_selection_text`, `test_clipping_highlight_planes`, `test_translation_spacing`, `test_confirmation_translations`. **Emulator check not done.**
- [x] 4.4 Agenda: `PimAgenda.cpp` `shown()` passes items not in a notebook; the task categories still apply (D6). Verify host tests with a timeline notebook set, for a task and a task and event; measure
  - `shown()` passes an item not `inNotebook()`; host test `PimAgenda.TasksShowWhateverTheNotebooks` (a task and a task and event shown with a timeline notebook set, a plain event hidden; the task categories still apply). A task and event follows the Agenda's task categories, not the event ones (D6); `PimAgenda.TimedTaskFollowsEvents` became `PimAgenda.TimedTaskFollowsTasks`.
- [ ] 4.5 A split item from both ends (existing linked-items rows); notebook counts and "is it empty" leave out tasks. Verify the emulator with the fixture store; measure
  - No code change needed: the Attached link from the task to the note shows in both views' linked rows, and the store's notebook counts and empty check leave out tasks since 3.1 (`Notebooks.OldTasksBlockNoNotebook`). **Emulator check not done.**
- [ ] 4.6 Clean-up: remove the note-and-task and task-and-contact branches (for example `PimRecordSettings.cpp:72-75`); keep the task-and-event code. Verify the emulator on each view; measure
  - Code done: "Task settings" shows only on an event view of a task and event; the other mixed-role branches were already unreachable (no other note-and-task or task-and-contact code found in `src/activities/pim` or `lib/PimUi`). **Emulator check not done.**
  - Sizes for 4.1-4.6 after the review fixes (2026-12-31): X4 Pro flash 6,334,490 B (+972 B over 6,333,518 B, against the D11 estimate of 0.6 KB for Task Details and the Agenda rule plus part of the 0.2 KB strings; folding the add-time popup into `editEventTime()` saved 862 B of the first version's +1,708 B); RAM 117,068 B, unchanged; no new heap allocation. Default (X4/X3) unchanged: 5,455,011 B, RAM 67,920 B, same symbols.

## 5. Hub store (`hub/shared`)

- [x] 5.1 The `inNotebook` helper in `Store.kt` (`notebookOf` :368, `createItem` :171-176, the notebook queries) and in `Item.kt` `normaliseItem` (:158), which zeros tag 6 for an item not in a notebook, shared with `pim-projects` 5.1; the `TaskMixed` refusal in `createItem` and `saveItem` for the hub's own edits (D1, D2). Verify shared tests with the fixtures
  - [x] Regenerate the sync transcripts (`test/pim_fixtures/sync/transcripts/`, by `PimSyncTest` with `PIM_SYNC_WRITE_TRANSCRIPTS=1`) and `projects/store.json` and `projects/merge/two-projects.json` with tasks in no notebook (`python3 -I test/pim_fixtures/sync/make_sync_fixtures.py`)
  - [x] Then remove the firmware tests' stand-ins for them: `addInNotebook` in `test/pim_sync/SessionTest.cpp`, and the `inNotebook` filters in `test/pim_store/ProjectsTest.cpp` `StoreFixtureReadsAsExpected`
- [x] 5.2 `tidyTasks` in Kotlin, at store open and at the end of every sync session, with the same rules as 3.2 and giving the same records as the C++ side apart from versions, times and fresh IDs; the tag 6 clear through a tag-6-only `Store.writeRecord` (`Store.kt:111`) with tag 4 unchanged; Inbox adoption skips items not in a notebook (D4). Verify shared tests with the fixtures of 2.1 and a `SyncHarness` test where a mixed item from old firmware is split at the end of the session

## 6. Hub UI (`hub/desktop`, after `hub-desktop-redesign` group 16)

- [x] 6.1 Tasks screen: remove `Panels.TASK_NOTEBOOKS` (`Screens.kt:26`, :74) and `TaskNotebooks` (`AppWindow.kt:310`, :1073), and the notebook root of `taskLines` (`TasksData.kt:92-120`, `AppModel.kt:2322`); the filter row as design D8. Verify `TasksTest`
- [x] 6.2 Task dialog: no Notebook row (`TaskWindow.kt:280`, `TaskDraft.notebook` `TasksData.kt:298`, `taskDraftOf` :307); a Time row that adds or removes the event role (D3); the Event dialog hides its Notebook row for a task and event; every new-task path with no notebook (`AppModel.kt:903-908`, :1123, :1175, :1313 `linkNewIn`, :1394, :1867, :1919); no notebook in the details pane or the status bar for a task (`AppWindow.kt:619`). Verify `EditingTest` and `DetailsTest`
- [x] 6.3 Notes: a split note's info strip shows its task as a link chip that opens the Task dialog. Verify a desktop test with the fixture store
- [x] 6.4 Clean-up, the hub's counterpart of 4.6: remove note-and-task and task-and-contact code; keep task and event. Verify the desktop tests

## 7. Wrap-up

- [x] 7.1 Update `HANDOVER.md` and `SESSIONS.md`; note in `joplin-plugin` that its to-do mapping follows design D10; check that `pim-projects` has the edits listed in design, "Order with `pim-projects`"; archive this change only after `core-data-model` and `pim-apps-ui`, because its MODIFIED and REMOVED deltas need their specs
  - Done 2026-12-31: HANDOVER.md and SESSIONS.md updated (6c22b0a2); joplin-plugin's proposal notes the D10 to-do mapping; pim-projects has the listed design, task and spec edits (D11, D4 sample clean-up, 5.1 notebook rule). The mock-up generator (`proj/gen3.py`) is not in the repo, so view d8's caption is not changed. Archive waits for `core-data-model` and `pim-apps-ui`.

## 8. Owner checks

- [ ] 8.1 **(device)** Update a device whose store has mixed items and tasks in notebooks: the time, the counts, the Tasks list and its filter, a split note and its task, a task given a time in the Calendar
- [ ] 8.2 **(device and hub)** Update the hub too, then sync once: each mixed item is one note (or contact) and one task on both
