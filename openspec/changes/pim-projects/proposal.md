# Proposal: pim-projects

## Why

Real work spans the four apps. A bathroom renovation has tasks, visits from
the plumber, notes, and the people doing the work. Today the only way to tie
them together is to link items one by one, and there is no single place to
see how a piece of work is going. On 2026-12-28 the owner asked for
**Projects**: a way to collect tasks, events, notes and contacts, and show
them together in one Project view, on the device and in the hub. The owner
also wants files such as quotes and plans attached to notes, kept on the hub
for now.

## What Changes

- **A project is an item with a new role**, "project" (role bit 16):
  - Its fields: a start date and a target date. It has no status and no
    priority (owner, 2026-12-31, design D18; the tags first planned for
    them are reserved, never written, and dropped on read).
  - It is in no notebook: its notebook field holds "none" and new readers
    ignore it. It appears only in the Projects app.
  - It keeps what items have: a title, a Markdown description, tags,
    private, the trash, search and per-field merge.
- **"In project" is a new link type (5)** from an item to a project. Any
  task, event, note or contact can be in any number of projects. Projects
  can't be inside projects.
- **No progress bars** (owner, 2026-12-28): a project shows plain counts,
  such as "Open tasks (4)".
- **Target dates** show as markers in the Calendar and the Agenda, on the
  device and in the hub.
- **Attachments on notes (hub only):**
  - A file is an item with a new role, "file" (bit 32), linked to its one
    note by a new link type (6).
  - The bytes stay in the hub's store folder. There is no size limit.
  - The records sync through the device unchanged. The device hides them and
    keeps no bytes. The device's note view lists attachment names marked
    "On the computer" (owner, 2026-12-28).
  - A hub that has the record but not the bytes shows "not on this
    computer", with Locate file....
- **Device:**
  - a Projects app on the Launcher;
  - a Projects list;
  - a Project view that is one list: a header (name, dates, description),
    then Tasks, Events, Notes and Contacts sections with a type mark and a
    dividing line per row, and the action bar Back, Link, Delete, Details,
    where Link offers New and Existing as on other item views (owner,
    2026-12-31, design D18);
  - a Projects row on every item view;
  - target markers in the Agenda and the Calendar.
- **Hub:**
  - a Projects screen in the rail, whose project page is the same one
    list with Link (New and Existing);
  - a Project dialog on the item dialog card;
  - project chips in item dialogs and the Notes strip;
  - attachments on notes;
  - target markers.
- **Docs:** `docs/pim-record-format.md` gets the two roles, two link types
  and the notebook rule. There is no format version change and no protocol
  change.
- **Later, not in this change:** attachment bytes on the device and between
  computers, a device file view, PDFs in the Books app (the hub converts
  them to XTCH), a project picture, and file bytes in backups.

## Capabilities

### New Capabilities

- `pim-projects`: projects as items with no notebook, their fields,
  membership through "in project" links, what a project
  shows, and target markers.
- `pim-attachments`: files attached to notes, their records, where the hub
  keeps the bytes, and how copies without the bytes behave.

### Modified Capabilities

- `pim-sync` (from hub-sync): attachment records pass through the device
  unchanged.
- `pim-item-screens` (from pim-apps-ui): the device's Projects list, Project
  view, the Projects row on item views, and target markers in the Calendar.
- `pim-home` (from pim-apps-ui): the Projects app on the Launcher, and
  target markers in the Agenda.
- `hub-app` (from hub-sync and hub-desktop-redesign): the hub's Projects
  screen, the Project dialog, project chips, attachments and target markers.

## Impact

- **Firmware** (`CROSSPDA_PIM`, X4 Pro only):
  - `lib/PimStore`: roles, link types, the notebook rule, the delete
    cascade, and target dates in the index;
  - `lib/PimUi` and `src/activities/pim`: new screens, rows and markers;
  - `lib/I18n`: strings.

  The estimate is about 39 KB of `x4pro` flash, against a 40 KB budget.
  About 76 KB is left (`SESSIONS.md`, 2026-12-27; design D13).
- **Hub** (`hub/shared`, `hub/desktop`):
  - the Kotlin store: roles, link types, the notebook rule, and a streaming
    file store;
  - the new screen, chips, attachments and markers.

  The hub tasks start after hub-desktop-redesign groups 15 and 16.
- **Shared fixtures:** new cases in `test/pim_fixtures/`.
- **No change** to the sync protocol, the SD card layout or backups.
