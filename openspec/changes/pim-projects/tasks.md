# Tasks: pim-projects

Planned 2026-12-28 and revised the same day after the owner's answers.
Nothing is built yet. Device-only checks are marked **(device)** and are the
owner's.

**Every firmware task records**:
- the `x4pro` flash size, against design D13's 40 KB budget and the
  6,356,992 B limit;
- static RAM;
- free internal heap and the largest free block at the Launcher, before and
  after;
- the default X4 build size, which must not change (all code is under
  `CROSSPDA_PIM`).

The starting point is `x4pro` 6,280,902 B and default 5,454,925 B
(`SESSIONS.md`, 2026-12-27). Measure again before 3.1, because other work
may have moved it.

The hub UI tasks (group 6) start after hub-desktop-redesign groups 15 and 16.
Attachment bytes on the device, PDFs and the project picture are not tasks
here (design, "Later").

## 1. Record format docs

- [x] 1.1 Add to `docs/pim-record-format.md`:
  - role bits 16 (project) and 32 (file) in item tag 5;
  - the project fields (tags 1280-1284, with 1285 reserved) and the file fields (tags 1536-1540), with their rules (design D2, D6);
  - the notebook rule for projects and files: tag 6 is all-zero and ignored (D4);
  - link type 5 "in project" and type 6 "attachment of", with their from, to and refusals (D3, D6);
  - the delete cascade from a note to its files (D6);
  - spec coverage lines for `pim-projects` and `pim-attachments`.

  No format version change, and no change to `docs/pim-sync-protocol.md` beyond a line that file items are ordinary records. Verify by review with the owner, and that `openspec validate pim-projects` passes
  - As built (2026-12-28): roles 16 and 32 in item tag 5; the Project role and File role tables; "Project and file items have no notebook" (tag 6 all-zero, ignored, not counted, no bar to deleting a notebook; a new hub's Inbox adoption skips them); link types 5 and 6 in the link table (type 4 moved back into it) with their rules; the delete cascade; the hub's sweep of files (whose note is deleted, or with no live type 6 link at the end of a direction; type 6 link and file both "swept for" the note, plain marker if no note); coverage lines. One line under "Versioning" in `docs/pim-sync-protocol.md`. After review, the rules for two type 5 links on one pair and several type 6 links on one file, the sweep labels and the no-link orphan rule are also in design D3, D4 and D6.

## 2. Shared fixtures

- [x] 2.1 Extend the reference script and `test/pim_fixtures/`, and document every case in `test/pim_fixtures/README.md`:
  - a project with every field and an all-zero notebook;
  - a project whose notebook field names the default notebook (old firmware);
  - a file item with its type 6 link;
  - an "in project" link;
  - an item with an unknown future role bit (64);
  - a merge where two copies add one task to two projects;
  - deleting a note that has a file (labelled markers);
  - the orphan sweep of a file whose note was deleted by old firmware.

  Verify by hand review against D2-D6
  - As built (2026-12-28): `sync/make_sync_fixtures.py` also writes `test/pim_fixtures/projects/`: `store.json` (cases 1-5, plus a repeated type 5 link and a file with two type 6 links), `delete/note-with-file.json` and seven `merge/` cases (6, 7 twice, 8 twice, and 9 twice for files with no live link, swept at the end of the direction); documented in the README. Its reference hub sweeps files as the format says. The new cases sit outside `logs/` and `sync/`, so no current test reads them until 3.1, 3.2 and 5.1. Regenerating leaves every existing `sync/` file byte for byte the same; repeated runs with different `PYTHONHASHSEED` give identical files.

## 3. Firmware store (C++, `lib/PimStore`)

- [x] 3.1 Project and file roles in `PimItem`: role bits, fields, decode and encode, and removing a role's whole range. Write tag 6 as all-zero for both and ignore it on read (D4). Refuse a target date before the start date, and any change to file fields 1536-1540. Leave roles 16 and 32 out of `deleteNotebook`'s "is it empty" check (`PimOrganise.cpp:156`) and out of the sample-data clean-up (`PimSampleData.cpp:164`, `:181`). The fixtures of 2.1 load and write back byte for byte. Verify host tests; measure (D13)
  - As built (2026-12-28): `PimItem` has roles 16 and 32 (`kNoNotebookRoles`), the five project fields as optionals (unknown status or priority kept, shown as the default by `shownProjectStatus()` and `shownProjectPriority()`), `setProjectStatus()` for `projectFinishedAt`, and both role ranges in `kRoleRanges`. File fields stay raw fields (`rawField()`, `kFileNameTag`, `kFileSizeTag`): the device never reads the hash, media type or added on, and `Item` stays small. `normaliseItem` writes tag 6 as zeros for both roles; `notebookOf` returns zeros and `itemsInNotebook` leaves them out, which covers `deleteNotebook` and the sample-data clean-up. `validateItem` refuses a target before the start (`TargetBeforeStart`); `saveItem` refuses any change to tags 1536-1540, adding or removing the file role included (`FileChanged`; a failed read of the stored item fails without it). Tests: `test/pim_store/ProjectsTest.cpp` reads `projects/store.json` (every expectation, decode and encode to the same fields, compaction byte for byte, export). x4pro 6,282,610 -> 6,286,098 B (+3,488 B for 3.1 and 3.2 together, of D13's 40 KB); static RAM 117,060 B unchanged; default 5,454,925 B unchanged. Heap at the Launcher needs the device: no new persistent allocation (`ItemSummary` and the store's indexes are unchanged); `Item` grows by about 40 B.
- [x] 3.2 Link types 5 and 6:
  - at most one per pair;
  - for type 5, `to` must be a project and `from` a task, event, note or contact;
  - for type 6, `from` must be a file, `to` a note, with one per file;
  - `deleteItem` on a note deletes its files with labelled markers;
  - helpers `projectsOf(item)`, `membersOf(project)` and `attachmentsOf(note)` over `linksOf`.

  Verify host tests, including the two-projects merge fixture; measure
  - As built (2026-12-28): `LinkType::InProject` and `AttachmentOf`, known to `linksOf` (every existing caller filters by type). `addToProject`, `removeFromProject` (deletes every link of the pair), `attachFile`, and `projectsOf`, `membersOf`, `attachmentsOf` over `linksOf` (visible items, each once; results in PSRAM vectors the caller owns). `attachmentLink` picks a file's lowest-ID link. `deleteItem` on a note first deletes each file whose chosen link names it, as for changed occurrences, so the markers match `projects/delete/note-with-file.json` byte for byte. Only a deleted item not taken by a cascade takes changed occurrences; any note that is not a file takes its files, so a series takes a changed occurrence's files labelled with the occurrence. Files take nothing and a link from an item to itself is skipped, so the depth is at most series, occurrence, file, and links in a cycle can't recurse without end; `attachFile` also refuses a file that is a note. Known minor point, not fixed: `emptyTrash` and `purgeTrash` can count one item too few when a cascade has already deleted an item later in their list (only a logged count). The unused APIs cost no flash yet (the linker drops them). Tests: the refusals, cycles of type 6 and type 3 links (two file notes attached to each other, a self-link, an A-B occurrence loop), a series taking its changed occurrence's file, two projects from two copies (the device side of `merge/two-projects`), the duplicate pair and two-note file cases of `store.json`, deleting a project keeps its members. Whole host suite: 2,300 tests pass.
- [x] 3.3 The project target date in `ItemSummary::dueDate` for project items, and a role check in the time index and every task query, so that a project is never read as a task (D10). Add a query for the target markers in a date range. Target markers must ignore the Agenda and Calendar notebook filter (`PimAgenda.cpp:112-116`, `shown()`), because projects have no notebook. Verify host tests for each task query, the range query, and a marker shown while a notebook filter is set; measure
  - As built (2026-12-28): `summarise` puts a project's target date in `ItemSummary::dueDate` and its Done status in `kDone`, only when the item has no task role (an item with both, which the apps never make, is read as the task). The role check is in one place, `ItemSummary::isTask()`, `taskDueDate()` and `targetDate()`: `tasksDueOn`, `tasksDueBetween` and `repeatingTasksDue` use them, and so do the Tasks list (`PimList.cpp`) and the Agenda's undated tasks (`PimAgenda.cpp`); every other task query already asks for the task role. The time index holds created, changed and completed times only; a project's finished at is not in the summary, so it is never a task's completion (tested). `PimStore::targetsBetween(from, to)`: listed projects not Done, in no particular order (PimUi orders them in 4.5), from the summaries alone (no card reads, no notebook argument); an empty range gives none. `tasksDueOn` and `tasksDueBetween` read the date only through `taskDueDate()`. The notebook test (`TargetMarkerQueryTakesNoNotebook`) checks only that a project's notebook is zero and that the query takes no filter; the Agenda-level test is 4.5's. Tests: `ProjectsTest.cpp` (`AProjectIsNeverReadAsATask`, `TargetMarkersInADateRange` with Done, trashed, private, an empty range, moved target and back from Done, `StoreFixtureTargetMarkers`) and `test/pim_ui/PimProjectsTest.cpp` (Tasks list, Calendar Tasks mode and the Agenda day leave out projects; `TargetMarkerQueryTakesNoNotebook`). x4pro 6,286,114 -> 6,286,150 B (+36 B for 3.3 and 3.4 together; `targetsBetween` has no caller yet and the linker drops it); static RAM 117,060 B unchanged; default 5,454,925 B unchanged. No new allocation: `ItemSummary` does not grow; `targetsBetween` returns a PSRAM vector the caller owns.
- [x] 3.4 Pass-through: receive file items and links, compact, restore from a backup, then export and compare byte for byte. Global search and the link search leave out the file role. Verify host tests; measure
  - As built (2026-12-28): no store change was needed for pass-through: receive, compaction and restore copy records whole or field by field, whatever the role. `PimStore::search` skips items with the file role (this covers global search and `linkableMatches`), and `canLink` in `PimLinks.cpp` leaves them out of `linkableItems`, so a file that is also a note never shows in the link picker's Notes tab. Interpretation: "export" is the sync export (`idsToSend` and the stored record); the notes exporter goes by notebook, and file items have none. Tests: `FilesAndTheirLinksPassThrough` takes the two file items and three type 6 links of `projects/store.json` as a hub batch: byte for byte after receiving and after compaction, then every field but the stamps after a backup and `restoreBackup`, and all in `idsToSend`; `SearchLeavesOutFiles`; `SearchAndLinkSearchLeaveOutFiles` (`searchRows`, `linkableItems` and `linkableMatches`, all roles and the Note tab). Whole host suite: 2,312 tests pass. Sizes: see 3.3.
- [x] 3.5 Project queries in `lib/PimUi`: the four groups in their order, with their counts (D9), and private members hidden until the PIN is entered. A repeating task gives one row, dated as a tick handles it (its missed date if any, else the next), as the Tasks list. Event dates are the device's (D19). Results go in a PSRAM vector that the caller frees. Verify host tests (a task-and-event in two groups, a repeating task listed once with its missed or next date, an empty project); measure
  - As built (2026-12-28): `lib/PimUi/include/PimProjects.h`, `projectGroups(store, times, project, today, out)` fills `ProjectGroups` (four PSRAM vectors of `ProjectRow`, owned by the caller, cleared first; `count(group)` is the vector's size, never stored). `ProjectRow` holds the date, an event's device start `time`, and the flags `earlier` (an event with no occurrence on or after today), `missed` (a repeating task's missed date) and `repeating` (in the store's repeat index, `PimStore::hasRepeat`). Members come from `membersOf` (explicit links only), less trashed ones and private ones while hidden (`listed()`); an item with two roles goes in each matching group; nothing reads a member's notebook. Open tasks use `taskOpen()`, now one predicate in `PimList.h` shared with the Tasks list's `TaskLister`; a repeating task's row has its missed date if any, else its next (`missed` set), so it agrees with `handleTaskOccurrence` and the Tasks list's order; ordered by date (none last), priority, title. Events: the first occurrence still going on today or later, in device days through `EventTimes::toDevice` (D19), by date and time; then Earlier ones newest first; a series with no date either way (starting more than ten years ahead, or all excluded) is upcoming with no date, after the dated ones. Two new store calls, zone-free, with a function pointer and context (no `std::function`): `PimStore::visitOccurrences(event, from, to, visit, context)` walks one event's occurrences in start order, as `eventOccurrences` gives them: a series' dates (excluded and replaced dates left out) merged with its listed changed occurrences, a changed occurrence hidden while its series is trashed, and one with a rule of its own walked as a series; `PimStore::lastOccurrence(event, date, accept, context, out)` offers them latest first (the exact reverse order), looking back as `previousOccurrence` does, until `accept` takes one. The next date is looked for up to `kEventLookAheadDays` (3,653, ten years) ahead. `skipDates()` (with an optional window, so `eventOccurrences` still scans only excluded dates in range) and `changedOccurrences()` serve `eventOccurrences`, `producesDate` and both new calls, each building its lists once per event; `kZoneSlackDays` moved to `PimEventTime.h`. Notes by change, newest first; contacts by `contactBefore`. `today` 0: repeating tasks open with no date, events upcoming with no date. Allocation: the caller's result vectors and `membersOf`'s temporary vector; per event member, one PSRAM skip vector (excluded and replaced dates) and one PSRAM vector of its changed occurrences in each store call, freed on return. No internal-RAM allocation: the callbacks take a pointer to a stack context. Tests (`test/pim_ui/PimProjectsTest.cpp`): groups, order and counts; a task-and-event in two groups; a repeating task with a missed date, then ticked to its next; an ended repeating task with only a missed date, then not listed; a moved occurrence giving the series its next date (the replaced date skipped); every future date moved, then Earlier at the last moved date; a New York event near midnight on a UTC device; an ongoing multi-day repeating occurrence, a series more than ten years ahead, Earlier ties, events with today unknown; contacts whose last-name order differs from title order; a series whose last date is excluded; a trashed moved occurrence (not shown, its date still skipped); time ties on one date, upcoming and Earlier; private members after the PIN; an empty project. `ProjectsTest.cpp` `VisitOccurrencesMatchesEventOccurrences`: excluded, moved, trashed, private and own-rule changed occurrences and a trashed series, with private hidden and shown, give the same occurrences both ways. Whole host suite: 2,328 tests pass. x4pro 6,286,150 -> 6,286,290 B (+140 B, in code that already ships: `skipDates` (86 B) and `taskOpen` (47 B) are now shared out-of-line functions, called from `eventOccurrences`, `producesDate` and `TaskLister::open` (34 B); `projectGroups`, `visitOccurrences`, `lastOccurrence` and `changedOccurrences` have no caller until 4.2, so the linker drops them); static RAM 117,060 B unchanged; default 5,454,925 B unchanged.

## 4. Device UI (`src/activities/pim`, `lib/PimUi`)

- [ ] 4.1 Projects on the Launcher (`LauncherApp` 13), placed after Notes in the default order and in a stored order equal to the old default, otherwise at the end; and paging in Settings > Launcher (pim-home delta). The Projects list with its rows (name, status, target date), Show... (Open, All, Done), sort and the "No projects yet" state. New project. Global search lists projects in their own group after Contacts (D11). Verify host tests for sort and filters, the emulator screens, and the i18n and clipping gates; measure
- [ ] 4.2 The Project view:
  - the title row;
  - the five tabs, with widths from `fitSlots`;
  - the Overview: summary block, then the four sections with counts in their headings, paged with Left and Right, "1/3" in the title row, "(continued)" headings and no heading alone at a page end; Compute `ProjectGroups` when the project is opened and after edits, not on every draw;
  - the empty project state;
  - the record action bar;
  - New (Task, Event, Note, Contact, Existing item...): a new task in no notebook, a new event, note or contact in the default notebook (D11);
  - Details, without Move, with the Status and Priority popups and the date picker for both dates;
  - Delete with the confirmation that names the members kept (D11).

  Verify the emulator with the longest real labels and with a project that has no members; measure
- [ ] 4.3 The four member tabs, using each app's rows, ticking tasks in place, and paging with Left and Right. The Tasks tab uses a member-set `TaskLister` (an `IdSet` of members in place of the notebook set), and the Overview's Open tasks must agree with it. Align the repeat icon: `ProjectRow::repeating` comes from `PimStore::hasRepeat`, while the Tasks list's rows use `kRepeats`. Verify the emulator; measure
- [ ] 4.4 The Projects row on item views, Details > Projects (tick boxes, New project...), and Remove from project by a long press on a project's rows, with its confirmation (D11). Verify the emulator on a task, an event, a note and a contact; measure
- [ ] 4.5 Target markers in the Agenda (all-day part) and the Calendar Day, Week and Month views, in both modes; tapping one opens the project (D10). The markers come from `PimStore::targetsBetween`, added beside the `tasksDueBetween` feed and not through it, and must not pass through the Agenda's notebook filter (`shown()`); the Calendar Tasks-mode count in `PimProjectsTest.cpp` `NoTaskQueryListsAProject` changes when they are added. Verify the emulator on each view, that a Done project shows no marker, and a host test of an Agenda day with a notebook filter set that still shows the marker; measure
- [ ] 4.6 (D7, owner 2026-12-28) Attachment names on the note view, marked "On the computer". Verify the emulator with a synced note that has two files; measure

## 5. Hub shared store (Kotlin, `hub/shared`)

- [ ] 5.1 `Item.kt` and `Store.kt`:
  - the two roles and their fields;
  - the notebook rule through the shared `inNotebook` helper of `tasks-without-notebooks` (project and file always out; note and contact in; an event in unless it is also a task), written by whichever change is built first: no "zero becomes default" step for items not in a notebook (`Store.kt:176`), `notebookOf` not used for them, and `Item.kt` `normaliseItem` zeroing their tag 6;
  - the refusals;
  - link types 5 and 6;
  - the note-to-file delete cascade;
  - the orphan sweep for files: a file whose note is deleted, and at the end of a direction a file with no live type 6 link (D6);
  - Inbox adoption: `adoptNotebook` (`Store.kt:439-445`) leaves out items with role 16 or 32.

  The fixtures of 2.1 pass. Verify `./gradlew :shared:test`
- [ ] 5.2 A streaming file store beside `StoreFiles`: copy in with progress and cancel, SHA-256 while copying, open for reading, delete, list. Folders `files/`, `files/deleted/` and `open/`. Bytes are kept until the deletion marker is removed, and stray bytes are deleted at start (D8). Verify shared tests with large in-memory files

## 6. Hub UI (`hub/desktop`)

- [ ] 6.1 The Projects screen: the rail entry, the project list with Look up, Show and New project, the pane divider, and Find focusing Look up. Verify desktop tests and `SourceRulesTest`
- [ ] 6.2 The project page: the header with chips and Edit...; the five tabs; the Overview cards with counts, Show all and Add (no Documents card, D9). Verify desktop tests at the 960 dp minimum width and with an empty project
- [ ] 6.3 The Project dialog on the D18 dialog card: Status, a Priority segmented control, Dates, and Organise without a notebook; the Description and Links tabs; Save, Cancel and Move to Trash. Verify desktop tests for the date problem and unsaved changes
- [ ] 6.4 Project chips in every item dialog's Organise group (part of the draft) and in the Notes info strip (saved at once), with the "+ Project" search and New project.... Add existing... on each project tab. Verify desktop tests for Cancel and Save
- [ ] 6.5 Attachments on notes: the chip row, Attach file..., drag and drop, Open through `open/`, Save a copy..., Rename, Remove, and replacing a file. The "not on this computer" chip and panel, with Locate file... (hash check) and Remove (D8). Verify desktop tests with a fake file system, including a record without bytes
- [ ] 6.6 Target markers in the hub's Agenda and every Calendar view (D10). Verify desktop tests
- [ ] 6.7 An accessibility pass on the new screens: names, focus order, and contrast as in hub-desktop-redesign 15.11. Verify `A11yTest`

## 7. Wrap-up

- [ ] 7.1 Record the final sizes (flash, RAM, heap) against D13 in `HANDOVER.md` and `SESSIONS.md`, and update `HANDOVER.md` for Projects and attachments. Verify by review
- [ ] 7.2 Run every check once more: `ctest`, the Kotlin shared and desktop tests (twice, as before), the i18n and clipping gates, clang-format, and `openspec validate pim-projects`

## 8. Owner checks

- [ ] 8.1 **(device)** Make a project in the hub with members and a target date. Sync, then check the device's Projects list, Overview, tabs and target marker in the Agenda and Calendar
- [ ] 8.2 **(device)** Make a project on the device, add an existing task and a new note, sync, and check them in the hub
- [ ] 8.3 **(device)** Sync a note with an attachment through the device and back, and check that the hub still opens the file
- [ ] 8.4 Use Projects on the device and in the hub for a few days, and say what to change
