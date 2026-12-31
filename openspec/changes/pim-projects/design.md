# Design: pim-projects

Revised 2026-12-28 after the owner's answers (listed at the end). This
version replaces the first plan: files are now attached only to notes, the
device keeps no copy of attachment bytes, and PDFs, file sync and the
device file view moved to "Later".

## Context

The owner asked on 2026-12-28 for **Projects** on the device and in the hub:
one place that collects the tasks, events, notes and contacts of a piece of
work, with a status, a priority and a target date. The owner's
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
- A Project view on both, with status, priority, dates and the
  members grouped by kind.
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
every task is done.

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
  item whose note is deleted. As for any swept link, the file's type 6 link
  is labelled "swept for" the note (the deleted item it joined), and the
  file's marker is labelled "swept for" the note too, so bringing the note
  back brings the file and its link back.
- **A file with no live type 6 link** (its link was deleted while the note
  lives, or it never had one) is also an orphan. The hub sweeps it when a
  direction of a sync session ends, after its last batch, so a file is never
  swept while its link is still on the way. Its marker is labelled "swept
  for" the note its newest type 6 link named, or is plain if it never had
  one. The device never sweeps in v1.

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
  Under the body, an "Attachments" section lists each file by name and size
  with the mark "On the computer". Tapping one only says "Open it on the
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
- **Opening:** the hub copies the file to `<store folder>/open/` under its
  original name and asks the system to open the copy. The folder is emptied
  when the hub starts. Editing the copy in another program can't change the
  stored bytes.
- **"Not on this computer":** a file record whose bytes the hub lacks is
  shown as a dimmed chip with a "not here" mark. Clicking it opens a small
  panel: "This file isn't on this computer. It was added on BEN-PC. Files
  don't move between computers yet." It offers **Locate file...**: the user
  picks a file on disk, and if its SHA-256 matches, it is copied in and
  works from then on. It also offers **Remove**.
- **Deleting:** when a file item is deleted for good, its bytes move to
  `files\deleted\`. They are removed when the item's deletion marker is
  removed (the existing marker rule, hub-sync D8), so a kept note can bring
  its file back. At start, the hub deletes byte files whose ID has no live
  record.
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
timeline.

**No Documents card** (owner, 2026-12-28): a project's Overview does not
gather files. Files show only inside their notes, on the hub and, by name,
on the device (D7).

### D10. Target dates in the Calendar and the Agenda

A project's target date is shown as a **target marker** on its day: a flag
icon and "Target: Bathroom renovation". Tapping or double-clicking it opens
the project. Markers are shown for projects that are not done and not in
the trash; private projects follow the PIN rule.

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

### D11. Device screens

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
- **Projects list:** title "Projects". Each row shows the name, then the
  status and target date ("No target" when there is none). Show All lists
  Done projects with the others, by target date (owner, 2026-12-28). Action bar:
  Back, New, Search, Show... (the list bar rule). Show... picks Open (the
  default), All or Done. Sorted by target date (none last), then name.
- **Project view:** laid out as the other record views (owner,
  2026-12-30): the title row says "Projects"; a tab row of 44 px with
  Overview, Tasks, Events, Notes and Contacts (widths from `fitSlots`);
  then, on the Overview's first page, the project's name in the views'
  title font (tapping it renames), the summary lines (each tap opens its
  choice) and the description (at most three lines, then "..."; tapping it
  opens the editor).
  Action bar: Back, New, Delete, Details (the record bar rule, owner's
  answer 11).
  - New offers Task, Event, Note, Contact and Existing item.... A new item
    joins the project without asking for a notebook (owner, 2026-12-28),
    because the project has none. A new task goes in no notebook, as every
    task does (`tasks-without-notebooks`; until that change, the store files
    it in the default notebook); a new event, note or contact goes
    in the default notebook. Existing item... opens the link search, and the chosen item
    joins the project.
  - Details offers Title, Status, Priority, Start date, Target date,
    Description, Category, Private and Copy. There is no Move, because there
    is no notebook.
- **Overview tab:** a summary block (status, priority, start and target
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
  left for another project's Overview by a page turn.
- **Empty states:** with no projects, the list says "No projects yet" and
  "Tap New to start one". A project with no members shows its summary, then
  "Nothing in this project yet" and "Tap New to add a task, event, note,
  contact or an existing item". An empty member tab says "No tasks in this
  project" (or events, notes, contacts).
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
  current value marked. Start date and Target date offer the choices of a
  task's Due date (`PimRecordSettings.cpp:365`): Today, Tomorrow, Week today,
  Other date... and No date. Other date... opens the device's date picker
  (`DatePickerScreen`: years, months, then days). A target date before the
  start date is refused with a message.
- **Global search** lists projects in their own "Projects" group, after
  Contacts (owner, 2026-12-28),
  with status and target date; tapping one opens the Project view. The
  Projects list's own Search finds projects only.
- **Other tabs:** the rows of the matching app (tick boxes on tasks),
  paged with Left and Right. The Tasks tab lists open tasks, as the
  Overview's group, by the D17 rule: members, and tasks whose parent is a
  member, each with its subtasks under it. So a member's own subtasks show
  there even when they are not members; the Overview's count is members
  only. Back from an item returns to the tab and page it was opened from.
- **Item views:** a "Projects" row lists the item's projects; tapping one
  opens it. Details gains Projects: a list of open projects with ticks, and
  New project....
  As built (4.4): the row is the first row of the linked block and appears
  only when the item is in a project; with several projects a tap lists
  them to choose from. The Details list puts the item's projects first,
  Done ones too, so it can leave them, then the other open projects.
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
is already out.

### D14. Hub screens

The hub tasks build on hub-desktop-redesign: the dialog card and pickers
(D18, group 15), and the pane dividers, Cut, Paste and Find (D19, group 16).
They start after those groups are done.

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

- **Show...** gets a fourth row, "Project: All". Tapping it lists All
  projects, No project, then every project by name (Done ones too, so old
  work can still be found). It is kept like the other Show... choices.
- **Which tasks:** a task is listed when it is a member (link type 5), or
  when the task it is a subtask of is a member, so a project's subtasks
  stay with their parent. No project lists tasks for which neither is true.
  The filter combines with the category, status and due range.
- **Title:** with a project chosen, the title reads the category label, a
  middle dot and the project name, such as "Work · Kitchen", cut with "..."
  when long, so the filter in use is always visible.
- **New task** while a project is chosen joins that project, as it already
  takes the shown category.
- **How:** on choosing a project, its members are read once into the
  sorted member list from `pim::ui::projectMembers` that the Tasks tab uses
  (4.3), and `memberTaskRows` lists from it (`TaskLister` searches it);
  nothing is read from the card per page.
  Estimated 1.5 KB of flash, inside D13.
- **Hub:** the Tasks filter row gets a Project drop-down beside Category,
  with the same choices and the same rule.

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
  must check the task role.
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
High, Medium, Low. 4. No notebook; tags allowed. 5. Files attached only to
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
Right at the ends of a long Overview open the previous or next project.
19. Show All sorts Done projects with the others. 20. Projects come after
Contacts in global search.
