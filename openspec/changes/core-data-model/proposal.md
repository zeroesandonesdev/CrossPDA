# Proposal: core-data-model

## Why

CrossPDA adds a Palm-style personal information manager (Notes, Tasks, Calendar,
Contacts) to the Xteink X4 Pro running a CrossPoint fork. The four apps must share
one store, so that a note can be attached to a task, the task can be put on the
calendar with the note still attached, and a contact can be linked to notes.
Every later step depends on this store being right first: the device apps, the
desktop app with sync, the Joplin plugin and the Android app. Changing the
stored format after real data exists means converting users' stores, so its
shape and its sync-readiness are settled now, before any screens exist.

## What Changes

- Add an on-device PIM store, kept on the SD card, holding **items**. Each item
  has a title, a Markdown body, and any combination of four **roles**: note,
  task, event, contact. Roles are added and removed without creating copies.
- Add a nested **notebook** tree. Every item is in exactly one notebook, and
  notebooks act as categories for all four apps. Add **tags** (any number per
  item). Tags are kept in the data model but get no device screens in this step.
- Add two-way **links** between items: attached notes, subtasks (ordered),
  changed occurrences of a repeating event, and tag membership.
- Add **repeat rules**: Palm-level repeats for events (a subset of iCalendar
  rules, with deleted and changed occurrences), and fixed-schedule repeats for
  tasks where only the latest missed occurrence is shown.
- Make every stored record **sync-ready from day one**: a random 128-bit ID, the
  copy that last changed it, a version that survives clock disagreements, and a
  deletion marker instead of outright removal. Nothing syncs in this change.
- Give every item a **private flag** (hidden by the screens behind a PIN) and an
  optional **source** (email, web page or shared text; from; date; reference),
  so things shared from other apps keep where they came from.
- Add a **trash**: deleted items can be restored for 30 days.
- Add **whole-store backups** on the SD card (on request, weekly, and before
  any firmware update), because until the desktop app exists the SD card is
  the only copy of the user's data.
- Point **over-the-air updates** at CrossPDA's own releases. The inherited
  CrossPoint updater (`src/network/OtaUpdater.cpp`) would otherwise install
  stock CrossPoint and remove the organiser.
- Give events an optional **location** (used later for weather).
- Keep all reading and writing of store files in one layer, so that on-SD
  encryption can be added later without touching the rest.
- Run two early hardware checks that later steps depend on: waking from deep
  sleep on a timer (for alarms), and typing with a Bluetooth keyboard.
- No user-visible screens. This change delivers the store, its tests on the PC,
  and the hardware check results.

## Capabilities

### New Capabilities

- `pim-items`: items, their four roles, and the fields of each role (note, task,
  event, contact).
- `pim-organisation`: the notebook tree, the default notebook, and tags.
- `pim-links`: two-way links between items, their types, and ordering.
- `pim-recurrence`: repeat rules for events and tasks, deleted and changed
  occurrences, and missed-occurrence behaviour for tasks.
- `pim-store`: keeping data on the SD card: durability across power loss, IDs,
  versions, deletion markers, trash, backups, and the queries the apps rely on.
- `firmware-updates`: where over-the-air updates come from, and making sure
  updating or flashing a new build never loses data or settings.

### Modified Capabilities

None. CrossPoint has no OpenSpec specs, and no existing reader behaviour changes.

## Impact

- **New code:** a PIM store library under `src/pim/` (or `lib/` if host testing
  needs it), with GoogleTest host tests under `test/pim_*`, following
  `test/clipping_store`.
- **SD card:** a new top-level `/CrossPDA/` folder. Not under `/.crosspoint/`,
  because CrossPoint documents deleting that folder as a safe cache reset.
- **Memory:** the item index and, within a budget, note text are held in PSRAM
  (8 MB on the X4 Pro).
- **Program space:** the free space is about 1.2 MB (the stock `x4pro` build uses
  81.8% of its 6.4 MB slot). The store must stay small; see design.md.
- **One change to inherited CrossPoint code:** the OTA release location in
  `src/network/OtaUpdater.cpp`. No other reader, settings or network changes. Existing CrossPoint `Storage` (`HalStorage`),
  `Serialization`, `esp_fill_random` and `TrustedTime` are reused.
- **Out of scope:** all screens (see the `pim-apps-ui` change), sync between
  copies, the desktop and Android apps, Joplin and other plugins, encryption,
  and firing alarms (only alarm settings are stored here).
