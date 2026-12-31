# Design: pim-projects

Revised 2026-12-28 after the owner's answers (listed at the end). This
version replaces the first plan: files are now attached only to notes, the
device keeps no copy of attachment bytes, and PDFs, file sync and the
device file view moved to "Later".

## Context

The owner asked on 2026-12-28 for **Projects** on the device and in the hub:
one place that collects the tasks, events, notes and contacts of a piece of
work, with a status, a priority and a target date (status and priority
were dropped on 2026-12-31, D18). The owner's
sketch ("Project: Bathroom renovation") has tabs Overview, Tasks, Agenda,
Notes and Contacts, an overview card, and sections for open tasks,
appointments, notes, contacts and documents. The owner also wants files
(PDFs and others) attached to notes, kept on the hub for now.

What exists today, with the evidence:

- **Items are multi-role.** One item record (type `0x10`) carries any mix of
  the roles note, task, event and contact (role bits 1, 2, 4, 8, item tag 5).
  Each role owns a range of 256 tags. Unknown role bits and unknown fields
  are kept and written back (`docs/pim-record-format.md`, "0x10 Item" and
  the rules at the top). Items carry field stamps, so the hub merges them
  field by field ("Field stamps").
- **Every item is in exactly one notebook** (item tag 6, "Always written. If
  it names no existing notebook, the item is shown in the default
  notebook"). The device does this in `PimStore::notebookOf`
  (`lib/PimStore/include/PimStore.h:247-264`); the hub in `Store.notebookOf`,
  and the hub also replaces an all-zero notebook with the default one when
  it saves (`hub/shared/.../store/Store.kt:176`, `:315`).
- **Lists filter by role.** Notes, Tasks, Calendar and Contacts lists ask for
  their own role (`itemsInNotebook(id, roleMask)`, for example
  `lib/PimUi/src/PimContacts.cpp:64`; the hub's notebook queries test
  `Role.NOTE`, `Store.kt:318-322`). The device's link search uses fixed role
  tabs (`src/activities/pim/LinkSearchScreen.cpp:20`). So an item whose only
  role is unknown appears in no app list and in no notebook's list, on the
  device or the hub. The one call with all roles is sample-data clean-up
  (`lib/PimUi/src/PimSampleData.cpp:164`).
- **Links** (type `0x13`) join two items, or an item and a tag. Types 1-4 are
  attached, subtask of, occurrence of, has tag. "A reader keeps links of
  unknown types but does not show them" ("0x13 Link"). The hub's orphan
  sweep works for every link type (`hub/shared/.../sync/HubMerge.kt:98`,
  `:117`).
- **Notes already name attachments**: a Joplin resource link `[name](:/id)`
  is parsed as an Attachment run and shown as a placeholder with its name
  (`lib/PimUi/include/PimMarkdown.h:28`).
- **Device**: ESP32-S3, 8 MB PSRAM, 480 x 800 portrait screen, three buttons
  (`platformio.ini:432-461`). Frame (`lib/PimUi/include/PimFrameLayout.h`):
  status strip 32 px, title row 56, content 584, action bar 64 (Back plus up
  to three actions), app strip 64 (Agenda, Calendar, Contacts, Tasks, Notes).
- **Flash**: the last measurement (`SESSIONS.md`, 2026-12-27) was `x4pro`
  6,280,902 B of its 6,356,992 B limit (97% of the 6,553,600 B app slot), so
  **76,090 B are left**. The default X4 build was 5,454,925 B.
- **Hub store files**: `StoreFiles` reads whole files
  (`hub/shared/.../store/Files.kt:3`). The store folder is
  `%APPDATA%\CrossPDA` on Windows (`HubService.kt:29-37`).

## Goals / Non-Goals

**Goals**

- A project that tasks, events, notes and contacts can each belong to, with
  any number of projects per item, on the device and in the hub.
- A Project view on both, with dates and the members grouped by kind in
  one list (D18; status and priority were dropped on 2026-12-31).
- A project's target date in the Calendar and the Agenda on both.
- Files attached to notes in the hub. Their records pass through the device
  unchanged, so nothing is lost.
- No record format version change and no sync protocol version change.
- Within the device's flash, RAM and heap, measured at every firmware task.

**Non-Goals (this change)**

- Any file bytes on the device: no download, no storage, no file view.
- Moving file bytes between computers.
- PDFs in the Books app.
- Sub-projects, project templates, project notebooks.
- File bytes in backups.

Each of these has a short outline under "Later".

## Decisions

### D1. A project is an item with a new role, "project"

Role bit **16**, tag range **1280-1535**.

**Why an item and not a new record type (`0x15`):** an item already has a
title, a Markdown body (the description), tags, private, the trash, search,
links and field stamps. A new record type would have none of these. With no
stamps, two copies changing status and target date would lose one change.
There would be no trash, and the merge and every screen would need new code.

**Why it is safe with older copies:** see D4.

The apps never add the project role to an item that has another role, and
never add another role to a project. The store does not forbid it, because
the format allows any mix.

### D2. Project fields

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1280 | status | `u8` | 1 not started, 2 in progress, 3 done. Absent = 1. An unknown value is shown as "not started" and kept. |
| 1281 | priority | `u8` | 1 high, 2 medium, 3 low. Absent = 2 (medium). An unknown value is shown as medium and kept. |
| 1282 | start date | `date` | Optional. |
| 1283 | target date | `date` | Optional. Not before the start date. |
| 1284 | finished at | `timestamp` | Set when the status becomes done, removed when it goes back. |
| 1285 | — | — | Reserved for a project picture (Later). Never used for anything else. |

**Statuses** follow the sketch: Not started, In progress, Done. **The list
filter defaults to "Open"** (not started and in progress), so a finished
project leaves the list unless the user picks All or Done.

**Priority is its own three-value scale**, not the tasks' 1-5. The owner
wants words, so storing exactly three values means one word for each value
and no mapping to explain. Device and hub show the same words. Tasks are
unchanged.

**Superseded by D18 (2026-12-31):** status (1280), priority (1281) and
finished at (1284) are removed and their tags reserved: never written,
ignored and dropped on read. There is no Done and no status filter.

### D3. Membership is a link: "in project", type 5

| Link type | Meaning | from | to |
| --- | --- | --- | --- |
| 5 in project | The item belongs to the project | the member (task, event, note or contact) | the project |

- At most one "in project" link per pair. `to` must be a project. `from`
  must be a task, event, note or contact; it must not be a project (no
  sub-projects) or a file (files reach projects through their note, D6).
- Two copies can each add the same item to the same project before they
  sync, giving two links for one pair. They count as one membership, and
  removing the item from the project deletes both (added 2026-12-28 with the
  record format docs, task 1.1).
- Deleting a project for good deletes its links with labelled markers, as
  `deleteItem` does for every link; the members stay. Trashing a project
  keeps its links, so restoring it brings the members back.

**Why a link and not a repeated "projects" field on the item:** a repeated
field is one field with one stamp. If the device adds a task to project A
while the hub adds it to project B, the newer stamp would win and one
membership would be lost. Each link is its own record, so both survive.
Links are also already indexed in RAM on the device (`PimStore::linksOf`),
swept when an end is deleted, and hidden by older readers.

**Why a new type and not "attached" (type 1):** attached items appear in the
linked list on both views. A project with forty members would flood each
member's list, and older readers would show the project there.

Subtasks and changed occurrences are not members by themselves. The Tasks
tab shows each member task with its subtasks under it, and a repeating
event shows its dates as the Calendar does.

### D4. Projects are in no notebook

The owner decided that projects live outside notebooks and appear only in
the Projects app. They can still have tags.

**Rule:** a project's item tag 6 is written as the **all-zero ID**
("none" in the record format's value types). New readers ignore tag 6 for
any item with the project role, whatever it holds. The record format's
sentence "every item is in exactly one notebook" becomes "every item except
a project ...".

**Why all-zero and not a hidden system notebook:** a system notebook would
be a real record that old copies show in their notebook trees and pickers,
and the user could rename it, move items into it or delete it. It would
also need a fixed ID shared by all copies, or two copies would make two of
them. All-zero needs no record and is already defined as "none".

**Why the field is still written:** the format says tag 6 is always
written. Old readers treat an all-zero notebook as "names no existing
notebook", so they place the project in the default notebook. That only
matters where a reader lists items of every role, and none of the screens
does (Context: lists filter by role).

**What each copy shows:**

| Where | New firmware or hub | Old firmware | Old hub |
| --- | --- | --- | --- |
| Notes, Tasks, Calendar, Contacts lists and notebook views | Not shown | Not shown (no matching role) | Not shown (no matching role) |
| Notebook counts and "is this notebook empty" | Not counted (no notebook) | Counted: `deleteNotebook` and the sample-data clean-up ask for every role (`0xFF`, `PimOrganise.cpp:156`, `PimSampleData.cpp:164`). Harmless while tag 6 is all-zero or the default notebook, which can't be deleted anyway | Not counted |

`tasks-without-notebooks` (committed plan f6697007) widens this rule: tasks,
including tasks that are also events, are in no notebook too, through a
shared `inNotebook` helper that keeps this change's `kNoNotebookRoles` for
projects and files. Its sample-data clean-up therefore also scans items in
no notebook by their sample source, not only the sample notebooks
(`PimSampleData.cpp:164`); this change's clean-up of roles 16 and 32 is
covered by that scan.
| Global search | Shown as a project, opens the Project view | Shown by title; opens as a plain record with title and body | Not shown in any screen |
| Projects app | Shown | — | — |

If old firmware edits a project's title from search and writes the default
notebook into tag 6, nothing changes on new copies: they ignore tag 6 for
projects. **New hubs must skip the "zero notebook becomes the default" step
on save for projects** (`Store.kt:176`; this step is in `createItem`).
Inbox adoption on a first sync moves items whose notebook equals the hub's
default notebook ID (`pim-sync-protocol.md`, "Details settled"). **A new hub
skips items with the project or file role** (`adoptNotebook`,
`Store.kt:439-445`); an older hub may move such an item, which new readers
ignore.

**One edge case on old firmware:** a project moved from global search into
notebook N with old firmware's Move gets N in tag 6. Old firmware then
counts it in N and refuses to delete N, though N looks empty there. New
copies ignore tag 6 for projects, so nothing else changes, and the format
needs no change. New firmware leaves roles 16 and 32 out of
`deleteNotebook`'s check and the sample-data clean-up (task 3.1).

### D5. No progress

The owner dropped progress on 2026-12-28: no bar, no percentage and no
"4 of 10", on the device or in the hub. It was not clear how it would be
counted (repeating tasks, subtasks, events). A project shows plain counts
instead: in section headings, such as "Open tasks (4)", and in the hub's
tab labels. The counts come from the pass that builds the groups (D9), so
they cost nothing extra and are never stored.

The status is the user's own. It does not change by itself, even when
every task is done. (Superseded by D18: there is no status. The counts now
head the one list's sections, such as "Tasks (4)", and there are no hub
tab labels.)

### D6. Attachments: files belong to notes, and only the hub has the bytes

The owner decided that files are attached only to notes, and that a file
reaches a project only through a note that belongs to the project. There is
no project file store and no Files tab.

**Record:** an attachment is an item with a new role, **"file" (bit 32, tags
1536-1791)**, joined to its note by a new link type **6 "attachment of"**
(from the file, to the note). A file belongs to exactly one note, so there
is at most one such link per file. If a file still has several (copies made
them before syncing), the lowest link ID counts, as for occurrence-of links
(added 2026-12-28, task 1.1).

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1536 | file name | `text` | The original name with its extension, such as `Quote - tiler.pdf`. |
| 1537 | size | `i64` | Bytes. |
| 1538 | hash | 32 bytes | SHA-256 of the bytes. |
| 1539 | media type | `text` | Such as `application/pdf`. Optional. |
| 1540 | added on | `text` | The name of the computer that added the file, for "file not on this computer" (D8). |

A file item has notebook tag 6 written as all-zero and ignored (as D4). The
item's title is the name shown; it starts as the file name without its
extension and can be changed. Fields 1536-1540 are written once and never
changed. Replacing a file makes a new file item on the same note and
deletes the old one, so two copies can never disagree about one file's
bytes.

**Why an item and not a new record type:** the device store already keeps,
indexes, exports and applies items of any role, with unknown fields, and
the merge handles them. That is exactly the "pass through untouched"
behaviour v1 needs, with no new store code on the device. A new record type
would rely on paths for unknown record types that the sync has never used.

**Why a new link type and not "attached" (type 1):** the device lists
"attached" items on the note's view. Old firmware would show a file with no
known role as a blank linked item. Older readers hide link type 6.

**The note body** can also name the file with a Joplin-style link
`[Quote](:/<file ID>)`. The device already shows such links as a placeholder
with the name. The hub shows them as links that open the file.

**Lifetime:** a file follows its note.
- Note moved to the trash: its files stay and come back with it.
- Note deleted for good: its files are deleted too. On new firmware and the
  hub, `deleteItem` deletes them with labelled markers ("deleted with" the
  note), so the hub can bring them back if the note is kept elsewhere
  (hub-sync D8).
- Old firmware doesn't know this rule. The hub's orphan sweep deletes a file
  item whose note is deleted, as the device's `deleteItem` decides: only
  when the deleted note is the one the file's counting link (the lowest live
  link ID) names, or the file has no live type 6 link at all. A file whose
  other, non-counting note is deleted stays. As for any swept link, the file's type 6 link
  is labelled "swept for" the note (the deleted item it joined), and the
  file's marker is labelled "swept for" the note too, so bringing the note
  back brings the file and its link back.
- **A file with no live type 6 link** (its link was deleted while the note
  lives, or it never had one) is also an orphan. The hub sweeps it when a
  direction of a sync session ends, after its last batch, so a file is never
  swept while its link is still on the way. Its marker is labelled "swept
  for" the note its newest type 6 link named when that note is deleted;
  otherwise (the note still lives, or there was never a link) it is labelled
  "swept for" the file itself, so a later arrival of the note never brings
  it back (review 2026-12-31). **A late link brings it back:** if a type 6
  link arrives whose file was swept "for" itself and whose note lives, the
  hub brings the file back instead of sweeping the link (a relay cut between
  the file and its link, for example). The hub makes a file item and its
  link in one append (`createAttachedFile`), so it never leaves a file
  without its link itself. The device never sweeps in v1.

### D7. What syncs in v1, and what the device does with attachments

- **Records:** file items and type 6 links sync like any other record, in
  both directions, through the device. The device stores them as it stores
  any item, and they keep every field.
- **Bytes:** never leave the hub that has them in v1. There is no new sync
  message and no Hello flag.
- **On the device (new firmware):** file items are hidden from every list,
  search and link picker. Lists already filter by role; global search and
  the link search also leave out the file role. Deleting a note deletes its
  files (D6). Links in the body show as today's placeholders.
- **The note view names its attachments** (owner, 2026-12-28).
  Each file is listed by name (its title, which the hub can rename) and size
  with the mark "On the computer". As built (4.6), the attachment rows sit
  in the note's linked block on the first page, first, before linked items,
  not in a section under the body: the body is laid out in pages, and the
  linked block is the details model every record view shares. With three or
  more files, the linked items are behind the "N more" row. Tapping one only says "Open it on the
  computer." It uses the records the device already holds, so no bytes are
  needed, and costs about 1.5 KB of flash. Without it, a user can't tell on
  the device that a note has files.
- **On old firmware:** the same, except that global search can show a file
  item by its title, as for projects (D4). Accepted.

**The limit this gives, stated plainly:** with two hubs, a file added on hub
A reaches hub B as a record (through the device), **but not its bytes**. B
shows the attachment as "not on this computer" (D8) until the later change
moves bytes. The same happens after the hub's store folder is restored on a
new PC without its `files\` folder.

### D8. Attachments in the hub

- **Storage:** `<store folder>/files/<id>-<h8>.<ext>`, for example
  `%APPDATA%\CrossPDA\files\`. `<id>` is the file item's ID, `<h8>` the
  first 8 hex characters of the hash, and `<ext>` the lower-case extension
  if it is 1-8 ASCII letters or digits. Files are named by ID so that a
  rename changes nothing on disk and two files with one name can't clash.
  The hash part means stale bytes are never shown as the right ones.
- **No size limit** (owner). Large files are copied and hashed with a
  progress line; the copy can be cancelled.
- **A streaming file store** is added beside `StoreFiles`, which reads whole
  files and would be wrong for large ones.
- **Adding:** "Attach file..." in the note editor and the Notes info strip,
  or dropping files on a note. The file is copied into `files\`, hashed, and
  made a file item with an "attachment of" link to the note. In the Notes
  strip this saves at once, as the strip does. In a dialog it is part of the
  draft.
- **Showing:** the note shows an Attachments row of chips (icon, name, size)
  under the info strip. Each chip has Open, Save a copy..., Rename and
  Remove.
- **Opening:** the hub copies the file to `<store folder>/open/<id>/` under
  its title with the original extension (so a rename shows in the copy's
  name), marks the copy read-only, and asks the system to open it; a copy
  already there of the same size is opened again rather than rewritten. The folder is emptied
  when the hub starts. Editing the copy in another program can't change the
  stored bytes.
- **"Not on this computer":** a file record whose bytes the hub lacks is
  shown as a chip marked "not on this computer" (the text says it, so the
  chip need not be dimmed). Clicking it opens a small
  panel: "This file isn't on this computer. It was added on BEN-PC. Files
  don't move between computers yet." It offers **Locate file...**: the user
  picks a file on disk, and if its SHA-256 matches, it is copied in and
  works from then on. It also offers **Remove**.
- **Deleting:** when a file item is deleted for good, its bytes move to
  `files\deleted\`, and stay there while the item's deletion marker does, so
  a kept note can bring its file back. At start, after a clean open of a
  writable store only (no damaged regions, torn tail, damaged copies,
  damaged fields or unfinished restore), the hub tidies the folders: partial
  copies and `open\` are emptied; a live item's bytes stay or come back from
  `deleted\`; a deleted item's bytes move to `deleted\`; bytes of a live
  item with another hash are removed. **Bytes with no readable record are
  never deleted:** they move to `files\stray\` (review 2026-12-31), because
  a damaged log may have lost the record. That includes bytes in
  `deleted\` whose marker has gone (removed at compaction). `stray\` is
  plain files the user can open or delete.
- **Backups** stay log-only (owner). The `files\` folder is plain files that
  the PC's own backup covers. A restored file item whose bytes are gone shows
  as "not on this computer".

### D9. What a project shows

The same groups, in the same order, on both screens:

| Group | Members | Order |
| --- | --- | --- |
| Open tasks | task role, not done | due date (none last), then priority, then title |
| Events | event role; upcoming first, then "Earlier" | next date |
| Notes | note role | changed, newest first |
| Contacts | contact role | last name, as the Contacts app |

An item with two roles appears in each matching group. Private members
follow their own flag. A private project hides itself, not its members.
Only explicit members are shown; a note attached to a member task is not a
member.

The rules both apps follow (device: `projectGroups` in
`lib/PimUi/include/PimProjects.h`):

- **Open tasks** are open as in the Tasks list. A repeating task gives one
  row, dated as a tick handles it: its missed date if it has one, else its
  next. Ties go by priority, then title; tasks with no date come last.
- **Events** use the device's dates and times (D19), as the Agenda and
  Calendar show them; on the hub, the computer's local zone. An event is
  upcoming while it has an occurrence still going on today or later, sorted
  by that occurrence's date, then time (earliest first), then title, then
  ID; otherwise it is "Earlier", sorted newest first by its last
  occurrence, the later time first on one date, then title, then ID. The
  next date is looked for up to ten years ahead. A series with no date
  either way (it starts more than ten years ahead, or every date is
  excluded) is upcoming with no date, after the dated ones. A series' dates
  leave out excluded and replaced dates and include its changed occurrences,
  which count for the series' dates but are not members themselves. A
  changed occurrence in the trash or hidden as private still removes its
  original date, but isn't shown. A changed occurrence linked to the
  project itself is a single event with its own row (one with a rule of its
  own is a series). On the device the store gives an event's occurrences
  with `visitOccurrences` and `lastOccurrence`, in the same order as
  `eventOccurrences`, and the UI moves them into the device's days.
- **Notes** by change, newest first; **contacts** by last name, then first
  name, as the Contacts app.
- **Today unknown:** repeating tasks are open with no date, and every event
  is upcoming with no date.

**Tabs:** Overview, Tasks, Events, Notes, Contacts. The sketch's "Agenda"
is called **Events**, because both apps already use "Agenda" for the day
timeline. (Superseded by D18: no tabs and no Overview; the groups are the
sections of one list, headed Tasks, Events, Notes and Contacts. The name
Events stays.)

**No Documents card** (owner, 2026-12-28): a project's Overview does not
gather files. Files show only inside their notes, on the hub and, by name,
on the device (D7).

### D10. Target dates in the Calendar and the Agenda

A project's target date is shown as a **target marker** on its day: a flag
icon and "Target: Bathroom renovation". Tapping or double-clicking it opens
the project. Markers are shown for projects that are not done and not in
the trash; private projects follow the PIN rule. (Superseded by D18: there
is no Done, so every project not in the trash shows its marker.)

| Screen | Device | Hub |
| --- | --- | --- |
| Agenda | A row in the all-day part of the day, before the timed rows | The same, in the Agenda list |
| Calendar, Day | A row in the all-day strip | A chip in the all-day area |
| Calendar, Week | A line in the day's box, after all-day events | A chip in the all-day row |
| Calendar, Month | The day is marked as having items; the marker is listed when the day is opened | A line in the day cell |
| Calendar Tasks mode | Shown too, because a target date is a deadline | Shown too |

**A new row kind, not a fake event:** the marker is drawn from the project.
Nothing is written to the store, so a target date can't be edited or
deleted as if it were an event, and it moves when the project's target date
changes.

**Device cost and memory:** the store's index (`ItemSummary`) gets the
target date without growing. A project has no task role, so its unused
`dueDate` slot holds the target date. The time-index builder and the task
queries must check the role so that a project is never read as a task.
The Agenda and Calendar ask for target markers in a date range from that
index; no card reads are needed. A Done project sets `kDone` in its
summary (no task role), and an In progress one sets `kStarted`, the
summary's last free flag bit (128), so the Projects list and search show
the status without reading cards; no project flag means Not started. Like
the target date, this reuses room the summary already has: no RAM. About 4 KB of flash (D13).
(Superseded by D18: projects no longer set `kDone` or `kStarted`, and
`targetsBetween` no longer skips Done ones. The target date in `dueDate`
and the role check stay.)

### D11. Device screens

**Superseded in part by D18 (2026-12-31):** the Project view is one list
with no tabs, no Overview and no summary block; New becomes Link (New and
Existing); Status, Priority, Done and the Projects list's Show... are gone.
The bullets below that describe those parts are kept as history and marked.

All screens use the existing frame. The app strip does not change;
Projects opens from the Launcher.

- **Launcher:** a new app, Projects (`LauncherApp` id 13, appended to the
  enum, never renumbered). It is placed right after Notes on page 1 in
  the default order (owner, 2026-12-28). The device stores the Launcher
  order (area 4, tags 9 and 10) only after the user moves or hides an app,
  so an untouched Launcher has no stored order and gets the default. A
  stored order gets Projects at the end: `launcherOrderFrom` appends apps
  missing from both stored lists after the shown ones, in id order, so a
  list from before News ends News, Projects. Two empty stored lists count
  as no stored order. Settings > Launcher, whose list doesn't scroll, gets
  a second page for the extra row, and its title row names the page.
- **New project:** New in the Projects list asks for the title with the
  organiser's keyboard, then opens the new project's view. The project is
  Not started, Medium priority, with no dates; the rest is set in Details.
  (Superseded by D18: no status or priority is written.)
- **Projects list:** title "Projects". Each row shows the name, then the
  status and target date ("No target" when there is none). Show All lists
  Done projects with the others, by target date (owner, 2026-12-28). Action bar:
  Back, New, Search, Show... (the list bar rule). Show... picks Open (the
  default), All or Done. Sorted by target date (none last), then name.
  (Superseded by D18: rows show the name and target date; no Show...; the
  bar is Back, New, Search; the sort is unchanged.)
- **Project view:** laid out as the other record views (owner,
  2026-12-30): the title row says "Projects"; a tab row of 44 px with
  Overview, Tasks, Events, Notes and Contacts (widths from `fitSlots`);
  then, on the Overview's first page, the project's name in the views'
  title font (tapping it renames), the summary lines (each tap opens its
  choice) and the description (at most three lines, then "..."; tapping it
  opens the editor).
  Action bar: Back, New, Delete, Details (the record bar rule, owner's
  answer 11). (Superseded by D18: no tab row; the header is the name, the
  two dates and the description; the bar is Back, Link, Delete, Details.)
  - New offers Task, Event, Note, Contact and Existing item.... A new item
    joins the project without asking for a notebook (owner, 2026-12-28),
    because the project has none. A new task goes in no notebook, as every
    task does (`tasks-without-notebooks`; until that change, the store files
    it in the default notebook); a new event, note or contact goes
    in the default notebook. Existing item... opens the link search, and the chosen item
    joins the project. (Superseded by D18: Link with New and Existing.)
  - Details offers Title, Status, Priority, Start date, Target date,
    Description, Category, Private and Copy. There is no Move, because there
    is no notebook. (Superseded by D18: no Status or Priority.)
- **Overview tab** (superseded by D18: the one list's sections, with no
  tappable headings): a summary block (status, priority, start and target
  dates), then a section per group with its count in the heading, such as
  "Open tasks (6)". Every member is listed, in the D9 order. Tapping a
  heading opens its tab; tapping a row opens the item.
- **A long Overview pages, it doesn't scroll** (the e-ink rule for long
  screens, pim-navigation "Long screens page with Previous and Next"). Left
  and Right turn the page, and the page shows beside the arrows at the
  bottom, such as "1/3", as on the other views.
  A section that goes on to the next page repeats its heading there with
  "(continued)", and a page never ends with a heading alone. The tabs stay
  on every page. Left on the first page and Right on the last open the
  previous or next project in the Projects list's order, as other record
  views open the next item (owner, 2026-12-28). The member tabs page the
  same way, but stop at their first and last page (4.3), so a tab is never
  left for another project's Overview by a page turn. (D18 keeps this
  paging, with the previous and next project at the ends, for the one
  list.)
- **Empty states:** with no projects, the list says "No projects yet" and
  "Tap New to start one". A project with no members shows its summary, then
  "Nothing in this project yet" and "Tap New to add a task, event, note,
  contact or an existing item". An empty member tab says "No tasks in this
  project" (or events, notes, contacts). (Superseded by D18: no summary and
  no tabs; the hint names Link.)
- **Remove from project:** a long press on a row in the Overview or a member
  tab opens a popup with Open and Remove from project, as the Modify link
  popup does for links. The confirmation says "Remove "Order tiles" from
  Bathroom renovation? The task is kept." Unticking the project in the
  item's Details > Projects does the same, without asking, as other Details
  choices save at once.
- **Delete project:** Delete in the Project view asks first. The
  confirmation names the project and what it holds: ""Bathroom renovation"
  goes to Trash, where it can be restored for 30 days. Kept: tasks 6,
  events 3, notes 3, contacts 2. They leave the project only if it is
  deleted for good." (A label list, so no plural forms are needed.) This
  follows D3: members are never deleted or
  changed, and only the "in project" links go, when the project is deleted
  for good. While it is in the Trash, the links stay, so Restore brings the
  project back whole.
- **Edit project:** there is no separate edit screen; Details is the edit
  menu, as for other items. Status and Priority open a choice popup with the
  current value marked (superseded by D18: removed). Start date and Target date offer the choices of a
  task's Due date (`PimRecordSettings.cpp:365`): Today, Tomorrow, Week today,
  Other date... and No date. Other date... opens the device's date picker
  (`DatePickerScreen`: years, months, then days). A target date before the
  start date is refused with a message.
- **Global search** lists projects in their own "Projects" group, after
  Contacts (owner, 2026-12-28),
  with status and target date (superseded by D18: target date only);
  tapping one opens the Project view. The
  Projects list's own Search finds projects only.
- **Other tabs** (superseded by D18: their rows are the one list's
  sections; the Tasks section keeps this rule): (tick boxes on tasks),
  paged with Left and Right. The Tasks tab lists open tasks, as the
  Overview's group, by the D17 rule: members, and tasks with a member
  anywhere above them (up to the depth limit, as PimList.cpp
  inProjectTasks), each with its subtasks under it. So a member's own subtasks show
  there even when they are not members; the Overview's count is members
  only. Back from an item returns to the tab and page it was opened from
  (after D18: to the page).
- **Item views:** a "Projects" row lists the item's projects; tapping one
  opens it. Details gains Projects: a list of open projects with ticks, and
  New project....
  As built (4.4): the row is the first row of the linked block and appears
  only when the item is in a project; with several projects a tap lists
  them to choose from. The Details list puts the item's projects first,
  Done ones too, so it can leave them, then the other open projects.
  (Superseded by D18: the item's projects first, then every other project.)
- **No project picture on the device** (D12).

### D12. No project picture in v1

A picture is a file. Files now belong only to notes, and the device keeps
no file bytes in v1. So a picture would need either a second way to attach
files or bytes on the device, and the owner decided against both. Tag 1285
is reserved for it. **Recommendation:** no picture on either screen in v1.
Add it with the later file change, as an image attached to the project's
description or to a pinned note. The mock-up shows no picture.

### D13. Flash budget and its fallback

Estimates for v1, from similar earlier work:

| Part | Estimate |
| --- | --- |
| Store: two roles, notebook rule, link types 5 and 6, delete cascade, hiding files in search | 4 KB |
| Project queries (groups and their counts) | 2.5 KB |
| Projects list, Project view, five tabs, Details, Overview paging, empty states, delete text | 20.5 KB |
| Projects row, Details > Projects and Remove from project | 3.5 KB |
| Target markers in Agenda and Calendar | 4 KB |
| Attachment names on the note view (D7) | 1.5 KB |
| Launcher entry and paging in Settings > Launcher | 1 KB |
| Strings | 2 KB |
| **Total** | **about 39 KB** |

The **budget is 50 KB** (raised from 40 KB by the owner on 2026-12-30, after 4.3 reached about 38.6 KB with 4.4-4.7 still to build; each part is still measured). Dropping progress saves about 1 KB (the bars and their sums), but the Overview paging, Remove from project and the empty states add about 1.5 KB. If the estimate holds, about 35 KB of the 76,090 B stays free. The first plan
was about 44 KB; files and the picture are now off the device. Every
firmware task records `x4pro` flash, static RAM, free heap and largest
block, and the default build, which must not change (all code is under
`CROSSPDA_PIM`). If the budget runs out, in this order: (1) cut the Overview
to headings and counts, with no rows; (2) ask the owner to raise the limit
to 98%; (3) ask the owner about an X4 Pro partition table with larger app
slots, which needs a full USB flash. The picture, first in the old order,
is already out. (D18 replaces the tabs and the Overview with one list, which
should lower the total; task 4.8 measures it. Fallback (1) now means the
one list's sections with headings and counts only.)

### D14. Hub screens

The hub tasks build on hub-desktop-redesign: the dialog card and pickers
(D18, group 15), and the pane dividers, Cut, Paste and Find (D19, group 16).
They start after those groups are done.

**Superseded in part by D18 (2026-12-31):** the project page is one list
with sections and a type icon per row, not tabs, an Overview or cards; Add
is Link (New and Existing); there are no status or priority chips, no
Show filter, and no Status or Priority in the Project dialog.

- **Rail:** Projects, between Notes and Sync.
- **Layout:** the project list on the left (fixed slot 300 dp, 240-480, with
  a pane divider), with a Look up box, Show (Open, All, Done) and New
  project. The project page is on the right:
  - a header with the name, chips for status, priority and target date, the
    and Edit... (no progress bar, D5);
  - tabs Overview, Tasks, Events, Notes, Contacts;
  - Overview: cards for Open tasks, Upcoming events, Notes, Contacts and
    Description. Each card has a count, up to five rows, Show all and Add.
    No Documents card (D9).
- **Project dialog** (on the D18 dialog card): header "Project" and the
  title; tabs Project, Description, Links. Groups: Status (dropdown: Not
  started, In progress, Done); Priority (High, Medium, Low as a segmented
  control); Dates (Start and Target date fields); Organise (tags and
  private, with no notebook). Save, Cancel and Move to Trash as in D18.
- **Project chips:** the Organise group of every task, event, note and
  contact dialog gets a Projects row with chips and "+ Project" (a search
  pop-up with New project...). The Notes info strip gets project chips
  after the link chips. In dialogs they are part of the draft; in the strip
  they save at once.
- **Attachments** on notes, as in D8.
- **Calendar and Agenda** target markers, as in D10.
- **Toolbar** (hub-desktop-redesign D11, D19): on the Projects screen, New
  makes a project, Delete moves it to the trash (the question says that the
  members stay), and Find focuses Look up.

### D15. Older copies and other features

- Older copies keep the new roles, fields and link types (record format
  rules) and show projects and files nowhere but global search (D4, D7).
- Global search on new copies finds projects, with their own icon. It
  leaves out file items on the device; on the hub it finds them by name and
  opens their note.
- Export (pim-export) writes projects as items with their known fields, and
  file items as metadata without bytes.

### D16. Testing

- **Shared fixtures** (`test/pim_fixtures/`):
  - records for a project with every field and an all-zero notebook;
  - a file item with its type 6 link;
  - an "in project" link;
  - an item with an unknown future role bit (64);
  - a merge case where two copies add one task to two projects;
  - deleting a note that has a file (labelled markers);
  - the orphan sweep of a file whose note was deleted by old firmware.

  Both C++ and Kotlin pass them.
- **A pass-through test:** the device store receives file items and links,
  compacts, and sends them back byte for byte.
- **Host tests** for groups, counts and order (D9), Overview page breaks
  (no heading alone at a page end), the notebook rule
  (D4), the target-date index and its role check (D10), and the refusals of
  D3.
- **Emulator** for every device screen and for target markers in the Agenda
  and each Calendar view.
- **Owner checks on hardware:** a project made in the hub shows on the device
  with its members and target marker; a note with an attachment syncs
  through the device and back with the attachment intact.

### D17. The Tasks list filtered by project (owner 2026-12-30)

The owner asked for the Tasks list to be filtered by project as well as by
category, and chose to keep the category in the title bar and put the
project in Show... (option B of three; one picker with both groups, and
two rows in the title picker, were turned down).

- **Show...** gets a fourth row, "Project: All projects". Tapping it lists
  All projects, No project, then every project by name (Done ones too, so
  old work can still be found; superseded by D18: there is no Done). It is
  kept like the other Show... choices.
- **Which tasks:** a task is in a project when it, or any task above it, is
  a member (link type 5), so a project's subtasks stay with their parent.
  A project lists its tasks; No project lists the tasks in no project. The
  device and the hub share this rule (`pim::ui::inProjectTasks`, which looks
  up to the two subtask levels the lists show). The filter combines with the
  category, status and due range.
- **Title:** with a project chosen, the title reads the category label, a
  middle dot and the project name, such as "Work · Kitchen", cut with "..."
  when long, so the filter in use is always visible.
- **New task** while a project is chosen joins that project, as it already
  takes the shown category.
- **How:** on choosing a project, its members are read once into the
  sorted member list from `pim::ui::projectMembers` that the Tasks tab uses
  (4.3), and `memberTaskRows` lists from it (`TaskLister` searches it);
  nothing is read from the card per page.
  Estimated 1.5 KB of flash, inside D13; measured about 3 KB (task 4.7).
- **Hub:** the Tasks filter row gets a Project drop-down beside Category,
  with the same choices and the same rule.
- Superseded in part by D18 (2026-12-31): the project choices are every
  project by name; there is no Done to include.

### D18. One simple Project screen; no status or priority (owner 2026-12-31)

After using the device build of 4.2-4.5, the owner found the tabbed Project
view too complex, and said a project's status and priority are not needed.
The owner chose: one list with no tabs, the Link button of other item
pages for adding, and nothing special for a finished project. The hub
follows the same model. This decision replaces parts of D2, D5, D9, D10,
D11, D13, D14 and D17, which are marked "Superseded by D18" where they
differ; their text is kept as history. Task 4.8 builds it on the device;
5.1 and group 6 build the hub this way from the start.

**Why:** five tabs, an Overview that repeats the tabs, and a summary block
gave one project three ways to reach the same rows. One scrolling (paged)
list shows everything in one place. Status and priority were fields the
owner never set; without them a project is simply a name, dates, a
description and its items.

**The device Project view** (replaces the tabs, the Overview and the
summary block of D11):

- The title row says "Projects", as the other record views. The tab row
  is gone.
- **Header**, on the first page: the project's name in the views' title
  font (a tap renames), then the Start date and Target date lines (a tap
  opens the date choice, as before), then the description (at most three
  lines, then "..."; a tap opens the editor). A date that is not set shows
  "No date", the date choice's own wording.
- **Sections**, in the D9 order: Tasks, Events, Notes, Contacts. Each heading
  shows the type's icon, the name and the count, such as "Tasks (6)".
  Headings are not tap targets (there are no tabs to open).
- **Rows**: every row starts with its type's icon and ends with a thin
  dividing line under it, so each item is clearly marked and separated.
  Event, note and contact rows show the type icon from the list icons.
  **A task row's mark is its tick box**, which is the task's mark in every
  app and must stay tappable; a second task icon beside it would crowd the
  480 px row. The rest of each row is as the 4.3 member tabs drew it: tasks
  with priority, title, link mark and due or "Missed 2 Dec"; events with
  date and time or "Earlier"; notes with the link mark; contacts with the
  Contacts list's name form (no company, to keep the card reads of 4.3 out
  of the one list).
- **Tasks section**: the open tasks of the 4.3 Tasks tab, by the same D17
  member rule (members, and any task above which a member sits, up to the
  depth limit, as PimList.cpp inProjectTasks; each with its subtasks nested
  under it, two levels), with tick boxes that tick in place.
  The heading counts the task rows shown (open subtasks under a member
  included), so it never contradicts the rows: an open subtask of a done
  member would otherwise sit under "Tasks (0)".
- **Empty sections are left out.** A project with no items shows the header,
  then "Nothing in this project yet" and a hint naming Link.
- **Paging**: the list pages with Left and Right and shows "1/3" beside the
  arrows (the base's page bar), with "(continued)" headings and no heading
  alone at a page end, as the 4.2 Overview paging does. **Left on the first
  page and Right on the last still open the previous or next project** in
  the Projects list's order (owner answer 18). It still fits: with no tabs
  there is no member tab that had to stop at its ends (the 4.3 rule), so the
  one list behaves as the Overview did, and the code exists.
- **Action bar**: Back, Link, Delete, Details (the record bar rule; Link in
  New's place).
- **Link** opens the "Link" popup with New and Existing, as on task, event
  and note views (pim-apps-ui D40, `PimRecordScreen::showLink`). New offers
  Note, Task, Event and Contact; the new item joins the project, with the
  notebook rule of D11 (a task in no notebook; an event, note or contact in
  the default notebook). Existing opens the usual link search with its
  Notes, Tasks, Events and Contacts tabs, leaving out the project's members
  and project and file items (as 4.2); the chosen item joins the project.
  Opened over Share or another screen, Link goes straight to the search, as
  other views do. This replaces the New menu with "Existing item...".
- **Long press** on a row: Open and Remove from project, as built in 4.4.
- **Details**: Title, Start date, Target date, Description, Category,
  Private, Copy. No Status, no Priority, no Move.
- **Delete**: unchanged (D11), naming the members kept.

**No status or priority anywhere** (replaces D2's status, priority and
finished at, and the parts of D10 and D11 that use them):

- No Status or Priority lines, popups, chips or dialog fields; no Done.
  A project stays in the Projects list until it is deleted, and its target
  marker shows while the project exists and is not in the Trash (private
  projects follow the PIN rule).
- **Projects list**: each row is the name, then "Target: 30 Sep 2025" or "No
  target" (the word keeps it from being read as the start date). **Show... is removed** from the Projects list, because its only
  choices were status choices; the action bar is Back, New, Search. The
  previous/next project order uses the whole list.
- **Sort** (list, previous/next, item Details > Projects, the Tasks list's
  Project choices, global search): target date (none last), then title
  ignoring case, then exact title, then ID. This is the 4.1 sort without
  the status filter, so no new code.
- **Global search** shows a project with "Target: 30 Sep 2025" (or "No target").
- **Item Details > Projects** lists every project, the item's own first,
  then the others; there is no Done group to add back.
- **The summary** (`ItemSummary`) no longer marks projects with `kDone` or
  `kStarted`; bit 128 is free again. `targetsBetween` returns every listed
  project with a target date in the range.
- **New project** writes only the title (and the role and the all-zero
  notebook); no status or priority fields.

**Record format** (replaces D2's tags 1280, 1281 and 1284):

- Tags **1280** (status), **1281** (priority) and **1284** (finished at)
  become **reserved**: never written again, and never used for anything
  else. A reader that finds them **ignores them and drops them**: the item
  is stored and written back without them and without their field stamps.
  This is a deliberate exception to "unknown fields are kept", allowed
  because these tags are known and retired, and the only data that has them
  is temporary test data from builds 4.1-4.5 (owner: no migration needed).
- Tags 1282 (start date), 1283 (target date) and 1285 (reserved for a
  picture) are unchanged.
- **The hub must never write them either.** The hub has no project code yet
  (5.1 is not built), so it is built without them, and it drops them on read
  as the device does, so test data from the device does not live on in the
  hub's store.
- No record format version change and no protocol change: a field that was
  optional is simply never written.

**The hub project page** (replaces D14's header chips, tabs, Overview
cards and the Project dialog's Status and Priority):

- The page is one list: a header with the name, the start and target
  dates and Edit..., the description under it, then the sections Tasks,
  Events, Notes and Contacts with counts in their headings, each row with
  its type icon and a divider (task rows with their tick box). Empty
  sections are left out; an empty project says "Nothing in this project
  yet".
- **Add** is **Link**, a button in the page header with New (Note, Task,
  Event, Contact) and Existing (the hub's link search, with the same four
  kinds). Both make the item join the project. There is no "Add existing..."
  per tab, and no Show all.
- The project list has Look up and New project, and **no Show** filter.
- The Project dialog has the tabs Project, Description and Links, and the
  groups Dates and Organise. No Status dropdown and no Priority segmented
  control.

**Flash:** the device change should save flash: the tab row, the
Overview's tap layout, two popups and their strings, the status and
priority code, the summary flags and the Show... popup go, while the
section icons and dividers reuse existing drawing. Task 4.8 measures it.

**The mock-up** (referenced in D12 and in the As-built notes of 4.4 and
4.5) predates this decision. Its tabs, Overview, status and priority are
no longer the plan; it is not updated. Where it and D18 differ, D18 wins.

## Risks / Trade-offs

- **Flash:** about 76 KB left before this change. D13 sets a 40 KB budget
  and a fallback order the owner controls.
- **A second hub can't open attachments added elsewhere** (D7) until the
  later change. "Locate file..." is the way round it.
- **Old firmware lists projects and files in global search** (D4, D7).
  Accepted: nothing is lost, and the device and hub are updated together.
- **Reusing `dueDate` for target dates** (D10) needs every task query to
  check the role. Host tests cover each query.
- **Reusing `kDone` for a Done project** (D10): every reader of `kDone`
  must check the task role. (Gone with D18: projects no longer set it.)
- **Dropping retired tags on read** (D18): tags 1280, 1281 and 1284 are an
  exception to "unknown fields are kept". Accepted because they are known,
  retired tags held only by test data; host tests pin that they go.
- **Notes, events and contacts placed in the default notebook when made
  from a project** (D11): the user may want them elsewhere. They can be
  moved as usual. Tasks have no notebook (`tasks-without-notebooks`).

## Migration Plan

No migration: new roles, fields and link types need no format version, and
no sync message changes.

## Open questions

None. Every question has an owner answer (below).

## Later (not in this change)

1. **Attachment bytes on the device and between computers.** A file step
   at the end of a session, after both Done messages, only when both
   Hellos set a flag bit. Bytes move in 64 KiB chunks, one unacknowledged
   at a time, into `.part` files that resume after a cut and are checked by
   SHA-256. The chunk buffer is in PSRAM. Device storage is
   `/CrossPDA/files/<id>-<h8>.<ext>`, already hidden from the Library and
   the file browser. A floor of free card space is kept, and the user can
   stop the step without losing records. Bytes reach a second hub through
   the device. Which attachments the device downloads is decided then.
2. **The device file view:** open EPUB, TXT, MD, XTC and XTCH in the reader
   and BMP, JPG and PNG in the viewer. A tappable `[name](:/id)` link.
3. **PDFs in the Books app (agreed direction):** the hub converts PDFs
   attached to notes into XTCH copies sized for the 480 x 800 screen. They
   sync with the file step and open in the Books app, which already reads
   XTCH. No PDF engine on the device.
4. **A project picture** (tag 1285), once files can be on the device.
5. **File bytes in hub backups.**

## Owner answers applied (2026-12-28)

1. No sub-projects. 2. Statuses Not started, In progress, Done. 3. Priority
High, Medium, Low (2 and 3 superseded by D18, 2026-12-31: no status or
priority). 4. No notebook; tags allowed. 5. Files attached only to
notes. 6. Attachments in v1 on the hub, no device copy. 7. PDFs later, by
hub conversion to XTCH. 8. No file bytes in backups. 9. Target dates in the
Calendar and Agenda. 10. Tab named Events; no Files tab. 11. The usual
device action bar. 12. Flash fallback order unchanged. 13. No progress
bars; plain counts only (D5). 14. No Documents card on the hub.
15. The device names a note's attachments (D7). 16. Projects after Notes
on page 1 of the Launcher, unless the user rearranged it. 17. New items
made in a project are made without asking for a notebook: notes, events and
contacts go to the default notebook, and tasks go in no notebook (as
`tasks-without-notebooks` decided for every task). 18. Left and
Right at the ends of a long Overview open the previous or next project
(kept by D18 for the one list). 19. Show All sorts Done projects with the
others (superseded by D18: no Show... and no Done). 20. Projects come after
Contacts in global search.

## Owner answers applied (2026-12-31)

See D18. One list with no tabs; Link with New and Existing in place of
New; nothing special for a finished project; status and priority removed
on the device and in the hub; the hub follows the same model and is built
straight away. Answer 10's tab names and the Overview of answer 18 are
superseded; the name Events stays.
