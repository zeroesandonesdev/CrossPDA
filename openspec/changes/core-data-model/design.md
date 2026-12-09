# Design: core-data-model

## Context

See proposal.md for why. The constraints that shape the design:

- **Hardware (X4 Pro):** ESP32-S3, 8 MB PSRAM, about 320 KB internal RAM
  (CrossPoint's stock build uses 34.5% of it), SD card over 1-bit SDMMC.
- **Program space is the tight resource.** The `x4pro` app slot is 6.4 MB, and
  stock CrossPoint uses 81.8% of it, leaving about 1.2 MB for everything CrossPDA
  adds.
- **Existing patterns to reuse:** `src/ClippingStore.cpp` (records in memory,
  text in a side file on SD, file access through `Storage`),
  `lib/Serialization`, `esp_fill_random`, `lib/TrustedTime` (a clock that never runs
  backwards, seeded from the BM8563 RTC), and GoogleTest host tests built with
  CMake from `test/` (see `test/clipping_store`).
- **Measured target data:** the owner's Joplin library is 360 notes, 112
  notebooks and 1.25 MB of note text. The median note is 0.6 KB, 90% are under
  5.7 KB, and the largest is about 270 KB. Attachments are not synced.
- **Later implementations:** the desktop and Android apps (Kotlin
  Multiplatform) will hold copies of the same data. The C++ store and the Kotlin
  code must agree on the meaning of every field, versions and deletion markers.

## Goals / Non-Goals

**Goals:**
- One store behind all four apps, matching the specs in `specs/pim-*`.
- Safe against power loss and partial SD writes, which are common on a
  battery-powered device that sleeps aggressively.
- Fast to open and query at the measured size, and acceptable at 10x that size.
- Small: aim for under 120 KB of added program code for the store and
  recurrence logic.
- A record format that the Kotlin apps can read and write, documented and backed
  by shared test files.

**Non-Goals:**
- Sync, conflict resolution and expiry of deletion markers (a later change).
- Encryption. The file layer is kept in one place so it can be added later.
- Screens, alarms firing, weather, and the Today widgets (the `pim-apps-ui`
  change).
- A general query language. The store answers the fixed set of questions the
  apps need.

## Decisions

### D1. An append-only log of records, not SQLite

All records are appended to `/CrossPDA/records-<N>.log` (D2). Each entry is a complete new
version of one record (item, notebook, tag, link, settings) or a deletion
marker. At open, the log is read once from start to end, and the latest version
of each ID wins and is kept in PSRAM.

Why:
- **Power-loss safety for free.** Nothing is overwritten in place. A torn final
  entry fails its checksum and is ignored, so the previous version stands. That
  satisfies the "fully applied or not at all" requirement without a journal.
- **It already looks like sync.** Each entry carries an ID, an origin and a
  version, which is exactly what sync later exchanges.
- **Small code.** An append, a scan and a compaction are a few hundred lines,
  against hundreds of KB for SQLite.

Alternatives considered:
- *SQLite:* robust and queryable, but adds roughly 400-600 KB of program code
  (about half the free space) and needs a VFS layer over `Storage`. Rejected for
  program space.
- *ClippingStore-style rewrite of a fixed-record file on every save:* simple, but
  rewrites the whole file per change and needs `.tmp`/rename for safety. It
  doesn't scale to variable-size contacts and links. The log keeps
  ClippingStore's spirit (records in memory, text on SD) without the rewrites.
- *One file per item (like Joplin's sync format):* easy to inspect, but FAT on an
  SD card handles thousands of small files and renames slowly, and a save would
  no longer be a single append.

### D2. Compaction rewrites the log to its live set

The log grows with every edit. When dead entries exceed both 50% of the file and
1 MiB, or when asked, the store compacts. Logs are numbered generations,
`records-<N>.log`; the live log is the highest-numbered complete one.

1. Write the latest version of every record (including deletion markers) to
   `records-<N+1>.log`, then append a "compaction complete" entry that holds the
   record count and a checksum, and sync.
2. From then on, append new edits to `records-<N+1>.log`.
3. Delete every generation except `records-<N+1>.log` and `records-<N>.log`,
   which stays as the backup until the next compaction. Damaged generations
   already have their copy: the open that found the damage made it, or refused
   saves (and so compaction) if it could not.

Each append syncs (D10), so the new file is on the card once the marker's
append returns. Compaction keeps records only; meta entries other than the
header and marker are not copied. If writing the new file fails, it is removed,
or emptied if it can't be removed, since a complete-looking file would hide
later saves; failing both, the store refuses saves.

On open, the store appends to the highest-numbered log whose first section
ends with a valid "compaction complete" entry (generation 1 needs none). Any
higher-numbered logs without one (a compaction cut short, or a damaged marker)
are loaded as well: the latest version of each record wins, so loading them can
never lose an edit. They are not deleted at open; the next completed compaction
writes their records into its new generation and then removes them. Generation
numbers are never reused: the next one is the highest existing number plus 1,
complete or not. A power cut at any step therefore leaves the old log in use
(possibly with an incomplete newer one loaded alongside it) or the complete new
one, with no lost records.

A damaged file is copied to `damaged-<N>-<k>.log` the first time its damage is
found (once per generation, not on every open), and again before a damaged end
is trimmed. A save cut off at the end (an entry right after the last good one
that runs past the end of the file) is not damage: it is trimmed without a copy.
A complete entry with a bad checksum is damage, even at the end. A read error
counts as damage, and since the unread part may hold saved records, the store
then refuses saves rather than trimming anything. A log left empty by a power cut
while it was created gets its header written again. The format is at version 1;
there is no older format to upgrade yet.

Why no renames: SdFat's rename writes the new directory entry, then removes the
old one, so a power cut between the two leaves two names sharing one cluster
chain; deleting either name would then free clusters the other still uses.
Deletes are not atomic either: SdFat frees the clusters before it marks the
name deleted, so a torn delete leaves a name pointing at freed clusters. That is
why numbers are never reused, and a generation is deleted only after a newer
one is complete. This replaces the `.tmp`/`.bak`
renames that `ClippingStore` uses.

### D3. Entry format: a fixed header plus tagged fields

```
 +--------+--------+----------+----------+-------------------------------+--------+
 | magic  | length | type     | flags    | 16-byte ID | 8-byte origin    |        |
 | 2 B    | 4 B    | 1 B      | 1 B      | 8-byte version                | ...    |
 +--------+--------+----------+----------+-------------------------------+--------+
 | fields: repeated [tag 2 B][length 4 B][bytes]                         | CRC32  |
 +-----------------------------------------------------------------------+--------+
```

- **Tagged fields** (tag, length, value) let unknown fields be skipped and kept
  as raw bytes, which the unknown-fields requirement needs. Different versions of
  the firmware and the Kotlin apps can then read each other's records.
- **Tag numbers are assigned once and never reused.** They are documented in
  `docs/pim-record-format.md`, which is the contract for the Kotlin apps.
- **Text is UTF-8, integers are little-endian.** Dates are `YYYYMMDD` as a
  32-bit integer; local times are minutes since midnight. A floating date-time is
  the pair. These are unambiguous and easy to compare, and need no time zone
  library.
- **The CRC32** covers the header and fields. `magic` lets the reader find the
  next entry after a damaged one by scanning forward.

### D4. Bodies live in the log; PSRAM holds the index and, within a budget, the text

At open, each live item gets a short summary in PSRAM: ID, notebook, title,
roles, times, dates, priority, flags and body length (`pim::ItemSummary`).
Lists and queries use only summaries. Opening an item reads the full record
from the SD card. Bodies are also cached in PSRAM, for search, while the total
stays under a **4 MB text budget**, which is about 3x the owner's whole
library. Search reads other bodies from SD, so it is slower but still correct.

Why summaries, not whole items: a whole item with every role's fields is about
700 B in memory before any text, which would be about 7 MB at 10,000 items.

Why: at the measured size the whole store fits in memory, making search and
listing instant. The budget keeps PSRAM available for CrossPoint's reader, which
also uses it (fonts, cover grid).

Estimated memory per item: a 120 B summary, about 32 B of map node and bucket,
the log's own index entry (about 64 B) and any title over 15 bytes. That is
about 220 KB at 1,000 items (plus up to 4 MB of cached text) and about 2.2 MB
at 10,000 items. Task 8.1 measures the real figure on the device.

A contact's title is its display name, and the summary's `lastNameAt` marks
where the last name starts, so the contact list sorts by last name, then first
name, without reading the card (pim-apps-ui D29). The Contacts screens keep
the title in step with the name fields.

### D5. Notebook subtree queries use the in-memory tree

Notebooks are few (112 measured), so the tree is kept in memory with child
lists. A subtree query collects the notebook IDs below the requested one, then
filters the in-memory item index by notebook and role. No query reads the SD
card except bodies that are over the budget.

Rules the specs leave open:
- A notebook is "empty" if it has no child notebooks and no items outside the
  trash. A trashed item in a deleted notebook shows in the default notebook
  when restored.
- An item whose notebook no longer exists counts as being in the default
  notebook; a notebook whose parent no longer exists shows at the top level.
- The store never holds English text: the firmware calls
  `ensureDefaultNotebook()` after open with the translated "Inbox" name. It
  also repairs a store left with no valid default (a cut during setup). The
  name is stored once, in the language in use at the time.
- Notebook walks stop at a repeat, so a loop made by two synced moves can't
  hang a query.

### D6. Links are their own records, indexed from both ends

A link record holds `from`, `to`, `type` and a sort position. Two in-memory maps
(item ID to its outgoing links, and item ID to its incoming links) give the
two-way view. Tags use the same mechanism: a tag is a record, and tagging is a
`has-tag` link. Tags therefore get IDs, versions and deletion markers without
extra code. Link types: `attached`, `subtask-of`, `occurrence-of`, `has-tag`.

Where synced copies disagree, the store chooses so that every copy gets the
same answer: of two subtask-of links from one child, the one with the lower
link ID is the parent; of two tags with the same name, the lower tag ID is
used. Moving a subtask rewrites its link (same ID), so the last move wins.
Attachment is one link per pair, whichever way round it was made.

Memory: about 250-330 B per link (the link, the log's index entry and two
index lists), so about 1.5 MB at 5,000 links; task 8.1 measures it.

### D7. Versions are hybrid logical clocks

A version is 64 bits: 48 bits of milliseconds since 1970 plus a 16-bit counter.
A new version is `max(now, last version's time part)`; if that equals the last
time part, the counter is incremented. Versions therefore always increase on
this copy even if the clock goes back, and sort roughly by real time across
copies. `now` comes from `TrustedTime`, which says whether the time is known at
all and never reports a time below one already seen; `VersionClock` alone
guarantees that versions increase. A version from another copy with a clock far
in the future raises this copy's versions to that time until real time catches
up; order stays correct, so this is accepted (sync may later limit drift).
Versions at the very top of the 48-bit range are ignored as bad data. The last version issued is recovered at open from the highest
version in the log, so it needs no separate storage.

### D8. IDs from the hardware random generator

IDs and the copy ID come from `esp_fill_random()`. It is a true random source
while Wi-Fi or Bluetooth is running, and pseudo-random otherwise. IDs must be
unique, not secret, so that is enough: record IDs are 128 bits and copy IDs 64
bits, and the generator runs continuously, so two devices creating a store at
human-timed moments will not draw the same stream. (Mixing in the Wi-Fi MAC
was considered and not done: it would put a hardware ID into synced data.) The store does not call `bootloader_random_enable()`: ESP-IDF warns
it is unsafe while anything else uses the ADC, and the battery monitor does.
The store takes its random source and clock as interfaces (`PimIds.h`), so host
tests use fakes; the device versions are in `src/device/PimDevice.cpp`.

### D9. Repeats are worked out on demand, never stored as occurrences

Rules are parsed from RRULE text into a small struct when the record loads. For
a requested range, the expander works out the first period (day, week, month
or year) that can overlap the range and walks only through the range, so an
old series costs no more than a new one. It drops excluded dates and dates
replaced by changed occurrences, and adds the changed occurrences in the range.
The engine (`lib/PimStore/include/PimRecurrence.h`) is pure functions with no
store dependency, which is what the shared RRULE fixtures of D12 test.
Only the subset in `pim-recurrence` is accepted; anything else is rejected
rather than half-supported. A repeating task stores its rule plus the
`last handled` date, and "missed" and "next" are calculated from those.

### D10. One file-access layer

All reads and writes of `/CrossPDA/` go through one interface, `pim::FileSystem`
(`lib/PimStore/include/PimFileSystem.h`); `pim::SdFileSystem` implements it over
`Storage`. It has no rename (see D2). A failed append may leave a prefix even with
the power on (card full), so the store truncates back to the last good size
before writing again. If the truncate also fails, the store stops writing and
reports the error; the next open rescans. The scan at open skips damage
anywhere. A read error (which a torn truncate can leave at the end) makes the
store refuse saves until the card is checked, rather than risk trimming saved
data. The analysis above is for FAT32; exFAT cards (over
32 GB) use a different SdFat path to be checked on hardware. Encryption can
later be added inside this layer alone.
Host tests swap it for an in-memory fake that can simulate a torn write at any
byte, which is how the power-loss requirement is tested.

### D11. Code location

The store goes in `lib/PimStore/`, not `src/`. Like other `lib/` libraries, it
then builds both into the firmware and into host tests, with no reader
dependencies. Host tests go in `test/pim_store/`, `test/pim_recurrence/` and so
on, registered in `test/CMakeLists.txt`. PIM screens later go in
`src/activities/pim/`.

Only X4 Pro builds include the organiser. A shared `[crosspda]` section in
`platformio.ini`, used by `x4pro` and both `x4pro-gh_release` envs, adds
`PimStore` to `lib_deps` and defines `CROSSPDA_PIM=1`. Firmware code that uses
the store goes behind `#if CROSSPDA_PIM`. PlatformIO adds a `lib/` library to
any env whose sources include its header, ignoring `#if`, so the flag (not
`lib_deps`) is what keeps other boards free of it: when the first call site
lands, check that the `default` env's size is unchanged.

Inside `lib/PimStore/`, `src/*.cpp` must build on the PC with no Arduino or SD
headers: host tests compile exactly those files (`test/pim_store`). Code that
touches the device (the `Storage` adapter of D10) goes in `src/device/`, which
PlatformIO still builds into the firmware but the host tests leave out.

### D12. Shared test files for the Kotlin apps

`test/pim_fixtures/` holds small example logs with their expected contents as
JSON, plus RRULE cases with their expected occurrences. The C++ tests use them
now; the Kotlin apps will reuse them in step 3, so both implementations are
checked against the same examples.

### D13. Trash is a flag, not a move

A trashed item keeps its notebook and links, and gains a `trashed at` time.
Queries skip trashed items and links that touch them. Restoring clears the time.
Purging (after 30 days, on Empty Trash, or on delete-from-trash) is the
permanent deletion already defined, leaving deletion markers. Purge runs when
the store opens. Joplin also has a trash with a deleted time, so this maps
across later.

### D14. A backup is a compacted log

A backup is the compaction output (D2) written to
`/CrossPDA/backups/YYYY-MM-DD-HHMMSS.log` instead of replacing the live log.
The time is in the name so two backups on one day (a manual one and a
pre-update one) don't collide, and names sort oldest first. The store has no
time zone, so the caller passes the local date and time. A backup's header
says generation 0. It is the same format, so restoring is "copy it into place
as a new generation and reopen", and no second format has to be maintained.
A `restore.pending` file names the generation being copied in; if a power cut
leaves it partial, the next open deletes it and loads the store as it was. A
backup cut short by a power cut has no final "compaction complete" entry, so
it is not listed and is deleted at the next prune; a restore first reads the
whole file and checks it. The newest backup is never pruned, even if a clock
set back makes its name sort oldest. Risks of names from the local clock: a
clock set far ahead pauses weekly backups until that date, and a repeated
second (a DST change) makes `backupNow()` fail on the name clash.
A backup written before a firmware install is named `...-HHMMSS-update.log`
and counted separately: the newest two are kept, they don't push out regular
backups (weekly, on request, the safety copy before a restore), and they
don't count as the weekly backup. Decided 2026-12-07 because a few failed
install attempts in a row would otherwise push out every weekly backup. The
kind is in the name rather than a subfolder (one list for the restore screen)
or the header (pruning would have to open every file).
The desktop app can later read the same file.

### D15. OTA release location is a build setting

The release URL in `src/network/OtaUpdater.cpp` becomes a build flag
(`CROSSPDA_RELEASES_URL`) pointing at the CrossPDA fork's GitHub releases. If
the flag is empty, the updater is disabled and says so. This is the one change
to inherited CrossPoint code in this change; it is made early (task group 2)
so no CrossPDA build ever ships pointing at stock CrossPoint.

## Risks / Trade-offs

- **[Log growth on SD between compactions]** → The compaction thresholds bound
  the file to about twice the live size. At the measured size, a compaction
  rewrites about 2 MB, which takes a second or two on SD.
- **[Open time grows with the log]** → A full scan at 2-3 MB should be well
  under 2 seconds. If the store grows tenfold, add a snapshot of the index next
  to the log. That isn't needed now.
- **[SD write wear and FAT corruption on power loss]** → Appends touch the end of
  one file. Compaction creates and deletes files but never renames (D2). The
  previous generation limits loss to the last compaction window even if FAT is
  damaged.
- **[PSRAM contention with the reader]** → The 4 MB text budget, and bodies
  dropped from memory when over it. Measure PSRAM use with a book open as part of
  the hardware tasks.
- **[Kotlin and C++ disagreeing on the format]** → The record-format document
  and the shared fixtures (D3, D12).
- **[Program space]** → Measure the firmware size after each task group. If the
  store goes over its 120 KB budget, review it before building more.
- **[Alarm wake and Bluetooth keyboard may not work on this hardware]** → Both
  are checked early (tasks group 1). If either fails, the `pim-apps-ui` change is
  adjusted before its screens are designed, not after.

## Migration Plan

New feature, with no existing PIM data to migrate. The format version starts at
1. Rollback means reflashing stock CrossPoint; the `/CrossPDA/` folder is ignored
by it and stays on the card.

## Open Questions

- **Exact compaction thresholds:** tune on the device after measuring open and
  compaction times. They don't affect the format or the specs.
