# CrossPDA record format

This is the byte-level format of the CrossPDA organiser store: the log files in
`/CrossPDA/` on the SD card. The firmware (`lib/PimStore/`) and the later desktop
and Android apps must all follow it. The design reasons are in
`openspec/changes/core-data-model/design.md` (D1–D3, D6–D9, D13, D14); the
additions for sync (field stamps, settings area 13, the sync file, the restore
modes) in `openspec/changes/hub-sync/design.md` (D3, D5, D11, D13, D15, D16);
the project and file roles and link types 5 and 6 in
`openspec/changes/pim-projects/design.md` (D1-D4, D6).
How copies exchange these records is in `docs/pim-sync-protocol.md`.

**Format version: 1.**

Rules that never change:

- **A tag number is assigned once and never reused,** even if its field is later
  dropped. New fields get new numbers.
- **A reader keeps fields it does not know** and writes them back unchanged when
  it saves that record again.
- **Integers are little-endian.** Text is UTF-8 with no terminator and no
  byte-order mark, stored exactly as given.

## Files

| File | Contents |
| --- | --- |
| `/CrossPDA/records-<N>.log` | The log. `N` is the generation, a decimal number from 1 with no leading zeros. New entries go to the highest complete generation (design D2). A reader loads that one and every higher-numbered one (left by a compaction cut short); the latest version of each record wins. Lower ones are ignored. |
| `/CrossPDA/damaged-<N>-<k>.log` | A copy of generation `N`, kept before a damaged file is changed or deleted; `k` counts from 1. Not read by the store. |
| `/CrossPDA/backups/YYYY-MM-DD-HHMMSS.log`, `…-HHMMSS-update.log` | A backup: a compacted log in the same format, header generation 0, ending with a "compaction complete" entry (design D14). Named from the device's local date and time (no zone) when written. A file without that last entry is a partial backup and is ignored, then deleted; the newest four complete regular ones are kept. A backup written before a firmware install is named `YYYY-MM-DD-HHMMSS-update.log` and counted separately: the newest two are kept, so repeated install attempts can't push out regular backups. Firmware older than this rule ignores `-update.log` files. |
| `/CrossPDA/sync-peers-<N>.log` | The sync file: pairings, their keys and the knowledge vector (see *Sync file* below). Not part of the log, not synced, not in backups. |
| `/CrossPDA/restore.unfinished` | Present only while a restore is writing, or after one was cut short (see *Restore*). Holds the backup's file name. |
| `/CrossPDA/restore.pending` | Written only by firmware before `hub-sync` (restore was then a byte copy; see *Restore* below); still honoured at open. Present only while a backup is being copied in as a new generation: 4 bytes, that generation number (u32, little-endian). At open, if the named generation has no header or no matching "compaction complete" entry (a partial copy), it is not loaded and is deleted; then this file is deleted. If that delete fails, or the generation can't be read, this file stays, the generation is not loaded, and the check runs again at the next open; while it can't be read, saves are refused. |

A log is a sequence of entries. It starts with a log header entry. A log made by
compaction (generation 2 and later) then holds the compacted records followed by
a "compaction complete" entry; after that come the entries appended by later
edits. Generation 1 has no "compaction complete" entry.

Every entry is a complete record version, a deletion marker, or one of the two
meta entries. When reading, the entry with the highest version for an ID wins;
if two entries for an ID have the same version, the one with the higher origin
(compared as unsigned bytes in stored order) wins. Meta entries are not records
and take no part in this, but their versions count when finding the highest
version in the log, which starts this copy's clock above it (design D7).

**Store copy ID.** Each store copy (a device or an app) has its own copy ID. It
is the origin of the live log's header. A backup's header carries the copy ID of
the copy that wrote it. Restoring never changes the copy ID (see *Restore*
below), and "Reset sync identity" is the only way to take a new one (see
*Copied stores* below). The copy ID lives on the card with the store, so
copying the store folder or cloning the card gives two machines one copy ID:
**restore from a backup instead of copying the store folder or cloning the
card.**

## Entry layout

| Offset | Size | Field | Notes |
| --- | --- | --- | --- |
| 0 | 2 | magic | Bytes `0xD7 0x3A`. |
| 2 | 4 | length | Total entry length in bytes, from the magic to the end of the CRC. |
| 6 | 1 | type | Record type, see below. |
| 7 | 1 | flags | Bit 0: deletion marker. New entries set the other bits to 0. An entry with a bit set that the reader doesn't know is kept unchanged (and written back by compaction) but not used. |
| 8 | 16 | ID | Record ID: 128 random bits. All zeros for meta entries. |
| 24 | 8 | origin | Copy ID of the store copy that wrote this version. |
| 32 | 8 | version | Hybrid-clock version, see below. |
| 40 | … | fields | Zero or more fields. |
| length − 4 | 4 | CRC32 | Little-endian. Covers every byte from the magic to the end of the fields. |

- The smallest entry is 44 bytes (no fields). The largest is 1 MiB (1,048,576
  bytes), enough for a 512 KB body with room to spare.
  Any other value in `length` means a damaged entry.
- **CRC32** is the common IEEE one (as in zlib and PNG): reflected polynomial
  `0xEDB88320`, start value `0xFFFFFFFF`, final XOR `0xFFFFFFFF`.
- **Damage.** If the CRC is wrong, the length is out of range or the entry runs
  past the end of the file, the reader reports damage, then searches forward
  byte by byte for the next magic whose entry has a correct CRC, and continues
  from there. A read error counts as damage; the scan stops there.
- **Damaged fields.** If the CRC is correct but the fields do not exactly fill
  the space between the header and the CRC, the entry counts as damaged too.
- **Deletion marker:** flags bit 0 set, the record's own type and ID, the copy ID
  of the copy doing the deletion as origin, a new version, and no fields,
  except a **labelled marker** (`hub-sync`; see *Labelled deletion markers*).
  Flags bit 0 alone makes an entry a deletion; readers ignore a marker's
  fields except where that section says.

### Field layout

Each field is:

| Size | Contents |
| --- | --- |
| 2 | tag |
| 4 | value length in bytes |
| n | value |

- **Tags are numbered per record type**: tag 1 of an item and tag 1 of a
  notebook are different fields.
- Writers put fields in ascending tag order. A field marked *repeated* below may
  appear several times; its order is kept. Any other field appears at most once;
  if a reader finds it more than once, the last one counts, except tag 65520
  (field stamps): there the first one counts.
- **Absent fields.** A field that is absent has no value (for example, no due
  date), and the tables give the default where there is one. For `text` fields,
  absent and empty mean the same; writers leave empty text fields out.
- Unknown fields are kept with their tag, length and bytes, and are written back
  in the same order relative to each other.
- **A known tag with a value of the wrong size** is ignored and reported as
  damage, and is dropped when the record is next saved; the rest of the record
  still loads.
- **Tag 65520 (`0xFFF0`) is reserved in every record type for field stamps**
  (see *Field stamps* below). Items and settings records use it; in any other
  record type it is kept as an unknown field and not used. Tags 65521
  (`0xFFF1`, "deleted with") and 65522 (`0xFFF2`, "swept for") are reserved
  for labelled deletion markers and appear only there. Fields go in ascending
  tag order, so these come last.

### IDs, copy IDs and versions

- **Record ID:** 16 random bytes. As text it is 32 lowercase hexadecimal
  characters, the bytes in stored order (`^[0-9a-f]{32}$`).
- **Copy ID:** 8 random bytes, made once when a store is created. As text, 16
  lowercase hexadecimal characters.
- **Version:** a 64-bit number. The high 48 bits are milliseconds since
  1970-01-01 UTC; the low 16 bits are a counter. Each new version on a copy is
  higher than every version that copy has issued, even if the clock goes back
  (design D7). If the counter would pass 65535, the time part is moved on by
  1 ms and the counter restarts at 0. Versions compare as unsigned numbers.
- **Received versions move the clock** (`hub-sync` design D17): a copy that
  receives entries in a sync moves its clock above each received version
  before writing it, so anything it writes afterwards wins over what it
  received.

## Value types

| Type | Size | Encoding |
| --- | --- | --- |
| `bool` | 1 | 0 = false; writers use 1 for true, and readers treat any other value as true. |
| `u8`, `u16`, `u32` | 1, 2, 4 | Unsigned integer. |
| `i64` | 8 | Signed integer, two's complement. |
| `text` | any | UTF-8. |
| `id` | 16 | A record ID. An all-zero ID means "none". |
| `date` | 4 | `u32` holding YYYYMMDD, e.g. 20270116. A year of 0000 means no year (a birthday such as 00000314). |
| `time` | 2 | `u16` minutes since local midnight, 0–1439. |
| `timestamp` | 8 | `i64` milliseconds since 1970-01-01 UTC. |
| `position` | 8 | `i64` sort key; lower comes first. Writers leave gaps so an item can be placed between two others. |

A floating (local) date-time is a `date` field plus a `time` field.

## Record types

| Type | Record | Spec |
| --- | --- | --- |
| `0x01` | Log header (meta) | `pim-store` |
| `0x02` | Compaction complete (meta) | design D2 |
| `0x10` | Item | `pim-items` |
| `0x11` | Notebook | `pim-organisation` |
| `0x12` | Tag | `pim-organisation` |
| `0x13` | Link | `pim-links` |
| `0x14` | Settings | `pim-store`, `pim-items` |

Types `0x03`–`0x0F` are reserved for meta entries, `0x15` and up for future
records. A reader keeps records of unknown types and writes them back during
compaction. Compaction does not copy meta entries other than the log header
and the "compaction complete" entry, so a new meta type must come with a new
format version.

### `0x01` Log header

The first entry of every log file. ID is all zeros; origin is the copy that
wrote the file.

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1 | format version | `u16` | 1 for this document. A reader that finds a higher number opens the store read-only. |
| 2 | generation | `u32` | Matches `N` in the file name; 0 in a backup, and in a generation restored from one. Readers use the file name. |

### `0x02` Compaction complete

Written once, after the compacted records of a new generation. ID is all zeros.

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1 | record count | `u32` | Number of entries between the log header and this entry. |
| 2 | checksum | `u32` | CRC32 of every byte of the file before this entry. |

### `0x10` Item

The note, event and contact roles combine freely. The task role is alone or
with the event role only (*Which roles combine* below). When a role is removed,
every field in that role's tag range is removed, including fields this version
does not know. Fields outside the role ranges are kept.

**Common fields** (tags 1–31):

| Tag | Field | Type | Spec requirement |
| --- | --- | --- | --- |
| 1 | title | `text` | Items have a title and a Markdown body |
| 2 | body | `text` (Markdown) | Items have a title and a Markdown body |
| 3 | created | `timestamp` | Items have a title and a Markdown body |
| 4 | changed | `timestamp` | Items have a title and a Markdown body |
| 5 | roles | `u8` bit set: 1 note, 2 task, 4 event, 8 contact, 16 project, 32 file | Note, event and contact combine freely; the task role is alone or with the event role only (`tasks-without-notebooks` *Items carry any combination of four roles*, *A task is never a note or a contact*); `pim-projects` *A project is an item with the project role*; `pim-attachments` *A file is attached to exactly one note*. Unknown bits are kept. Absent = no roles. |
| 6 | notebook | `id` | Always written. The item is in a notebook only as *Which items are in a notebook* below says; then, if tag 6 names no existing notebook, the item is shown in the default notebook. Every other item writes the all-zero ID ("none"), and readers ignore tag 6. |
| 7 | private | `bool` | Items can be marked private. Absent = false. |
| 8 | trashed at | `timestamp` | Deleting moves items to the trash first. Absent = not in the trash. |
| 9 | repeat rule | `text`, RRULE | Supported repeat patterns; repeat rules use iCalendar form. See *Repeat rules* below. |
| 10 | excluded date | `date`, repeated | Deleting one occurrence |

**Source fields** (tags 32–47), all optional; spec *Items can record their
source*:

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 32 | source kind | `u8` | 1 email, 2 web page, 3 shared text, 4 book, 5 import, 0 other. |
| 33 | source from | `text` | Who it was from or written by. |
| 34 | source date | `timestamp` | The original date. |
| 35 | source reference | `text` | E.g. an email message ID or a web address. |
| 36 | source hash | 8 bytes | Import (source kind 5) only: a 64-bit FNV-1a hash of the item as last read from its file, little-endian (pim-apps-ui 12.1). A re-import that reads the same hash leaves the item alone, so edits made on the device stay; a different hash updates it from the file. The store keeps it as an unknown field. |

A note of highlights sent from the reader (spec `reader-to-notes`) has source
kind 4 (book); source from is the book's name and, when known, " — " and the
author (shown as "From the book %s"); source reference is the book file's
path on the card. In one-note-per-book mode the reader finds the book's note
again by its title (the book's name) and this reference together. Notes with
source kind 4 teach the keyboard no words.

**Note role** (tags 256–511):

| Tag | Field | Type | Spec requirement |
| --- | --- | --- | --- |
| 256 | note position | `position` | Note role keeps a manual position |

**Task role** (tags 512–767); spec *Task role fields* unless noted:

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 512 | due date | `date` | Absent = no due date. |
| 513 | priority | `u8` | 1 (highest) to 5. Absent = 1, as the spec's *Default priority* scenario requires. |
| 514 | done | `bool` | Absent = false. |
| 515 | completed at | `timestamp` | Set when marked done, removed when marked not done. A repeating task is never marked done: completing an occurrence sets this and tag 517. |
| 516 | floating | `bool` | Absent = false. |
| 517 | last handled occurrence | `date` | Repeating tasks: latest occurrence completed or skipped (spec *Repeating tasks follow a fixed schedule*). |

**Event role** (tags 768–1023); spec *Event role fields* unless noted:

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 768 | all day | `bool` | Absent = false. All-day events have no time fields. |
| 769 | start date | `date` | Required. |
| 770 | start time | `time` | Required for timed events. |
| 771 | end date | `date` | Absent = the start date. Not before the start date. For all-day events the end date is included: 1–8 August is stored as 20270801 to 20270808 (iCalendar's DTEND would be 9 August). |
| 772 | end time | `time` | Timed events. Absent = the start time. The end is not before the start. |
| 773 | time zone | `text` | IANA name such as `Europe/London`. Absent or empty = floating (spec *Event times are local with an optional time zone*). |
| 774 | location | `text` | Spec *Events can have a location*. |
| 775 | alarm | `u32`, repeated | Minutes before the start (spec *Events store alarm offsets*). |

**Contact role** (tags 1024–1279); spec *Contact role fields*:

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1024 | first name | `text` | |
| 1025 | last name | `text` | |
| 1026 | company | `text` | |
| 1027 | job title | `text` | |
| 1028 | phone | `u8` label + `text`, repeated | Labels: 0 other, 1 work, 2 home, 3 mobile, 4 main, 5 fax, 6 pager. In the order added. |
| 1029 | email | `u8` label + `text`, repeated | Labels: 0 other, 1 work, 2 home. In the order added. |
| 1030 | street | `text` | Postal address, may hold several lines. |
| 1031 | city | `text` | |
| 1032 | region | `text` | County or state. |
| 1033 | postcode | `text` | |
| 1034 | country | `text` | |
| 1035 | birthday | `date` | Year 0000 = no year. |
| 1036 | anniversary | `date` | Year 0000 = no year. |
| 1037–1040 | custom 1–4 | `text` | Values only; the labels are store-wide (settings, below). |

A reader treats an unknown phone or email label number as 0 (other) for display
but keeps the stored number.

**Project role** (tags 1280–1535); spec `pim-projects` *Project fields*
(design D2):

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1280 | *(reserved)* | — | Was status (retired 2026-12-31, design D18). Never written. A reader ignores it and drops it, with its field stamp, when it stores the item. Never used for anything else. |
| 1281 | *(reserved)* | — | Was priority (retired 2026-12-31, design D18). As 1280. |
| 1282 | start date | `date` | Optional. |
| 1283 | target date | `date` | Optional. Not before the start date: a writer refuses such a change. |
| 1284 | *(reserved)* | — | Was finished at (retired 2026-12-31, design D18). As 1280. |
| 1285 | *(reserved)* | — | For a project picture (design "Later"). Never used for anything else. |

A project has no status and no priority. Tags 1280, 1281 and 1284 held
them in early test builds; dropping them on read is a deliberate exception
to the rule that unknown fields are kept, because they are known, retired
tags and only test data has them. The device and the hub never write them.

The apps never add the project role to an item that has another role, and
never add another role to a project. The store does not refuse it, because
the format allows any mix. A project's title is its name and its body its
description; it can be private, tagged (link type 4) and trashed as any item.

**File role** (tags 1536–1791); spec `pim-attachments` (design D6). A file
item records an attachment of a note. Its bytes are not in the store:

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1536 | file name | `text` | The original name with its extension, such as `Quote - tiler.pdf`. |
| 1537 | size | `i64` | Bytes. |
| 1538 | hash | 32 bytes | SHA-256 of the bytes. |
| 1539 | media type | `text` | Such as `application/pdf`. Optional. |
| 1540 | added on | `text` | The name of the computer that added the file. |

- Tags 1536–1540 are written once, when the file item is made, and **never
  changed**: a writer refuses any change to them. Replacing a file makes a new
  file item on the same note and deletes the old one, so two copies can never
  disagree about one file's bytes.
- The item's title is the name shown. It starts as the file name without its
  extension and can be changed.
- A file item belongs to exactly one note, through one link of type 6
  "attachment of" (see *`0x13` Link*).

**Which items are in a notebook** (`tasks-without-notebooks` design D1;
`pim-projects` design D4, D6). An item is in a notebook if and only if:

1. it has neither the project nor the file role; and
2. it has the note or contact role, or the event role without the task role.

So notes, contacts and plain events are in a notebook. Tasks (with or
without the event role), projects, files, items with no roles and items with
only unknown roles are in no notebook. In short: project and file always take
an item out; note and contact put it in; an event is in unless it is also a
task.

- A writer writes tag 6 of an item in no notebook as the **all-zero ID**
  ("none"). A reader ignores tag 6 of such an item, whatever it holds: the
  item is not listed or counted in any notebook, and does not stop a notebook
  from being deleted.
- An item with no roles, or with only unknown roles, keeps its stored tag 6:
  writers never edit such items, and the tidy below leaves them alone. Its
  tag 6 may name a notebook that was deleted later; that is harmless, because
  it is never read.
- **Older readers.** Firmware older than `pim-projects` (for projects and
  files) or `tasks-without-notebooks` (for tasks) reads the all-zero ID as
  "names no existing notebook" and so places the item in the default
  notebook, and it may write the default notebook's ID into tag 6 when it
  saves the item. New readers still ignore it, and the tidy clears it again.
- Inbox adoption (`docs/pim-sync-protocol.md`, "Details settled") moves
  items whose tag 6 equals the hub's default notebook ID. A new hub skips
  every item in no notebook (tasks, projects, files, and items with no roles
  or only unknown roles); an older one may move such an item, which new
  readers ignore.

**Which roles combine** (`tasks-without-notebooks` design D2). A writer
refuses to save an item with the task role and the note or contact role
(task and event is one item and is allowed). The check uses only the item
being saved. The apps never make task with project or file; such an item is
not refused, and the tidy splits it only if it also has the note or contact
role. A received item with a refused mix is stored as received and split by
the tidy below at the next open, or at the end of the sync session.

**The one-time tidy** (`tasks-without-notebooks` design D4). Each copy runs
it at the next open, and after every sync session (and, on the device, after
a restore). It reads every item, hidden private and trashed ones included.
When nothing needs doing it writes nothing, so running it again is safe. It
does two things, every split before the first clear.

1. **Split note-and-task and task-and-contact items.** An item X with the
   task role and the note or contact role becomes a note (or contact) X and
   a linked task Y. If X also has the event role, the event goes with the
   task: X would otherwise be an event with no start, and a task with a time
   is one item.

   | What | X (the note or contact) | Y (the task) |
   | --- | --- | --- |
   | ID | X | worked out from X, first XOR 0x01 (see below) |
   | Roles (tag 5) | X's roles without task and event | task, plus event if X had it |
   | Title, private (tags 1, 7) | kept | copied |
   | Trashed at (tag 8) | kept | copied |
   | Body (tag 2) | kept | none (the note is linked) |
   | Notebook (tag 6) | kept; all-zero if X is in no notebook after the split (a note and project) | all-zero |
   | Task fields (tags 512–767) | removed | moved |
   | Event fields (tags 768–1023) | removed | moved, if X had the event role |
   | Repeat rule, excluded dates (tags 9, 10) | removed | see below |
   | Source fields (tags 32–36) | kept | copied, so a re-import finds the task |
   | Note position, contact fields, other fields | kept | none |
   | Created, changed (tags 3, 4) | as for any write | now, for a new Y |

   | Link | What happens |
   | --- | --- |
   | New type 1 "attached", from Y to X | made; ID worked out from X, first XOR 0x02 |
   | Type 2 "subtask of", X at either end | X replaced by Y; same link ID |
   | Type 3 "occurrence of", to X | `to` replaced by Y, same link ID, if Y takes the event role; else kept |
   | Type 4 "has tag" from X | kept, and a copy from Y, unless Y already has a live link of that type to that tag; ID worked out from the link's ID, first XOR 0x01 |
   | Type 5 "in project" from X | kept, and a copy from Y as for tags (at most one per pair) |
   | Types 1, 6 and unknown types | kept on X |

   - **Order:** write Y; write the new link; re-point the subtask and
     occurrence links; write the tag and project copies; last, write X
     without the task and event roles and their fields. Each write is one
     log entry, stamped as any save is (only fields that differ from the
     stored entry get a new stamp; tag 4 changes only when another field
     does). A cut-off run therefore leaves X still mixed, and the next run
     finds what it already wrote by its IDs.
   - **Tags 9 and 10** (repeat rule and excluded dates) always leave X: a
     note or contact keeps no repeat. A new Y takes them if X had the event
     role or Y has a due date; otherwise they are dropped. A reused Y (below)
     gets X's tags 9 and 10 in place of its own if X has the event role, or
     if X holds either tag and Y has an event start or a due date; otherwise
     it keeps its own.
   - **Worked-out IDs.** Y's ID is X with its first byte XOR 0x01; if that
     is taken, XOR 0x03, then 0x05, and so on up to 0xFF. An ID is free if
     no record has it, and can be **reused** if it holds a live item with the
     task role and no note or contact role. Anything else there (a deletion
     marker, a record of another type, a note, a contact, a mixed item)
     counts as taken and is skipped. A link's ID is worked out the same way
     from its base (X, first XOR 0x02, then 0x04, 0x06, ...; or the copied
     link's ID, first XOR 0x01, then 0x03, ...); a live link there of the
     same type to the same record can be reused and is rewritten if its
     other fields differ. If every ID is taken, X is left mixed.
   - **A reused Y** (after a cut-off run, or when older firmware gave X the
     task role back after an earlier split): its task fields are replaced
     by X's current task fields; if X has the event role, Y gains it and its
     event fields are replaced by X's; its tag 6 is set to all-zero. It is
     written with the usual diff, so a plain resume stamps nothing new.
     Its title, body and other fields stay.
   - The IDs are worked out in a fixed order, so a run cut off by a power
     cut finds what it already wrote, and two copies that split the same item
     make the same task and links. They still do not make the two copies'
     edits agree: copies that tidy the same item before they sync may keep
     either one's version of a field (design D5).
2. **Clear tag 6 on tasks.** Every item with the task, project or file role
   that is in no notebook and whose tag 6 is not all-zero gets tag 6
   cleared. Only tag 6 and its field stamp change; tag 4 and every other
   field stay. Items with no roles or only unknown roles are left alone.

### Repeat rules

Tag 9 holds iCalendar RRULE text without the `RRULE:` prefix, using only
`FREQ`, `INTERVAL`, `BYDAY`, `BYMONTHDAY` and `UNTIL`, for example
`FREQ=WEEKLY;INTERVAL=2;BYDAY=SA;UNTIL=20270731`. `UNTIL` is a local date in
`YYYYMMDD` form and is included. Writers put the parts in the order FREQ,
INTERVAL, BYDAY, BYMONTHDAY, UNTIL, and leave out `INTERVAL=1`. The meaning
follows RFC 5545:

- Weeks start on Monday (this matters for `INTERVAL` above 1 with several
  days).
- `WEEKLY` without `BYDAY` repeats on the start's weekday; `MONTHLY` without
  `BYDAY` or `BYMONTHDAY` repeats on the start's day of the month.
- `MONTHLY` takes either one `BYMONTHDAY` (1–31) or one `BYDAY` with an
  ordinal 1–4 (such as `2TU`). A day a month lacks (the 31st, or 29 February
  for `YEARLY`) is skipped, not moved.
- A stored rule outside this subset (for example from a newer version) makes
  the item a single event or task, and the item can't be saved until the rule
  is changed.
- Repeating tasks ignore excluded dates; they use tag 517 instead.
- The hub converts other calendar forms (`COUNT`, `UNTIL` with a time) to
  and from this subset. The series starts on the event's start date,
or for a task without the event role, on its due date; a rule is only valid
when that field is present. The rule is kept while the item has the task or
event role, and removed with the last of them.

### `0x11` Notebook

Spec *Notebooks form a nested tree*.

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1 | name | `text` | |
| 2 | parent | `id` | Absent, or names no existing notebook = top level. |
| 3 | position | `position` | Order among siblings. |

### `0x12` Tag

Spec *Items can carry any number of tags*.

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1 | name | `text` | Unique, ignoring ASCII case (A–Z only); other characters must match exactly. If synced copies made two tags of one name, the lowest ID is used. |

### `0x13` Link

A link joins two different items, or an item and a tag (design D6). Spec
*Links connect two items and are visible from both ends* unless noted.

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1 | from | `id` | |
| 2 | to | `id` | |
| 3 | link type | `u8` | See below. |
| 4 | position | `position` | Subtask order under its parent (spec *Subtasks are ordered items linked to a parent*). Absent = 0. |
| 5 | original date | `date` | Changed occurrences only: the date it replaces (spec *Changing one occurrence*). |

| Link type | Meaning | from | to |
| --- | --- | --- | --- |
| 1 attached | A shared attachment | the item it is attached to (e.g. the task) | the attached item (e.g. the note) |
| 2 subtask of | A subtask | the subtask | its parent |
| 3 occurrence of | A changed occurrence | the changed occurrence item | the repeating series |
| 4 has tag | Tagging | the item | the tag |
| 5 in project | The item belongs to the project (`pim-projects` D3) | the member: a task, event, note or contact | the project |
| 6 attachment of | The file is attached to the note (`pim-projects` D6) | the file item | the note |

A changed occurrence is an event-only item with no repeat rule. Its link's
original date (tag 5) is not produced by the series while the item exists,
even in the trash. Deleting it adds that date to the series' excluded dates
(tag 10), so the date stays free. Deleting the series deletes its changed
occurrences. If one item has several occurrence-of links, the lowest link ID
counts.

**In project (type 5).** An item can belong to any number of projects, each
through its own link, so memberships added on two copies are both kept.
- At most one per pair: a writer refuses a second "in project" link between
  the same member and project. If synced copies made two, they count as one
  membership, and removing the item from the project deletes both.
- A writer refuses the link unless `to` has the project role and `from` has
  the task, event, note or contact role. `from` must not have the project role
  (no sub-projects) or the file role (a file reaches a project only through
  its note).
- Deleting a project for good deletes its "in project" links with labelled
  markers, as for every link of a deleted item; the members are not changed.
  Moving a project to the trash keeps its links, so restoring it brings the
  members back.

**Attachment of (type 6).**
- A writer refuses the link unless `from` has the file role and `to` has the
  note role, and refuses a second one for the same file. If a file has
  several, the lowest link ID counts.
- **A file follows its note.** Moving the note to the trash keeps its files
  (they are not trashed) and restoring it brings them back. Deleting the note
  for good deletes its files. `deleteItem` on a note first deletes each of its
  files as it deletes a series' changed occurrences: the file's links (the
  type 6 link included) get markers labelled "deleted with" the file, then
  the file item gets a marker labelled "deleted with" the note. Then the
  note's other links and the note itself are deleted as usual (see *Labelled
  deletion markers*).
- Firmware older than `pim-projects` doesn't know this rule: deleting a note
  there leaves its files. The hub's orphan sweep deletes a file item whose
  note is deleted, labelled "swept for" the note (*Labelled deletion
  markers*).
- **A file with no live type 6 link** (its link was deleted while the note
  lives, or it never had one) is an orphan too. When a direction of a sync
  session ends (after its last batch, so a file is never swept while its link
  is still on the way), the hub's sweep deletes it: labelled "swept for" the
  note its newest type 6 link named, from a live entry or a labelled marker,
  or with a plain marker if it never had one. The device never sweeps
  (`pim-projects` v1).

A reader keeps links of unknown types but does not show them.

### `0x14` Settings

Settings records use fixed IDs, so every copy of a store agrees on which record
holds which settings: bytes 0–14 are zero and byte 15 is the area number. Each
area's fields are listed in its own section. Areas 2 and up hold the screens'
settings (`pim-apps-ui` design D13).

| Area | Settings |
| --- | --- |
| 1 | Store (below) |
| 2 | Appearance and formats (below) |
| 3 | Home and timeline (below) |
| 4 | Navigation and buttons (below) |
| 5 | Weather (below) |
| 6 | Clock (below) |
| 7 | Security and typing (below) |
| 8 | Calendar views (below) |
| 9 | New items (below) |
| 10 | Learned words (below) |
| 11 | Clock state, kept on this device (below) |
| 12 | Calculator, kept on this device (below) |
| 13 | Shared security: the PIN, synced (below) |
| 14 | Automatic sync, kept on this device (below) |
| 15 | Reserved. |

Settings that may need to stay on one device (buttons, security) have areas
of their own, so sync can leave those areas out. A missing field, or a value
outside its range, means the default. Fields with unknown tags are kept when
a setting is changed, but an unknown value of a known tag is not: a new
choice for an existing setting needs a new tag.

**Area 1, store:**

| Tag | Field | Type | Spec requirement |
| --- | --- | --- | --- |
| 1 | default notebook | `id` | A default notebook receives new items |
| 2–5 | custom contact label 1–4 | `text` | Custom contact field labels are shared. Absent = the app shows its own (translated) default label. |

**Area 2, appearance and formats** (spec `pim-appearance`):

| Tag | Field | Type | Values (default first) |
| --- | --- | --- | --- |
| 1 | density | `u8` | 1 = Medium, 0 = Small, 2 = Large |
| 2 | full refresh | `u8` | 0 = on app switch, 1 = every N screen changes, 2 = only when asked |
| 3 | N for full refresh | `u8` | 15 (default), 1–99; used only when tag 2 is 1 |
| 4 | 24-hour clock | `bool` | true; false = 12-hour. Not read: CrossPoint's own clock format setting decides, so the two can't disagree (owner decision, 2026-12-07). Still written with its default, so older and newer copies read it. |
| 5 | first day of the week | `u8` | 1 = Monday ... 7 = Sunday |
| 6 | date order | `u8` | 0 = day-month-year, 1 = month-day-year, 2 = year-month-day |
| 7 | reader status bar position | `u8` | 0 = bottom (default), 1 = top. Any other value, or a field that isn't one byte, reads as bottom. (A reading strip briefly used this tag on 2026-12-12; it never shipped.) |

**Area 3, home and timeline** (specs `pim-home`, `pim-timeline`):

| Tag | Field | Type | Values (default first) |
| --- | --- | --- | --- |
| 1 | *(retired)* | `u8` | Was the home screen (0 = Today, 1 = Launcher). The home screen is now always the Launcher: firmware no longer writes this tag and drops it when read. Do not reuse tag 1. |
| 2 | pinned notebook | `id`, repeated | In the order pinned, at most 8 (spec `pim-navigation` notebook picker; Today's pinned-notebooks widget). Absent = none. |
| 3–8 | timeline shows: past events, completed tasks, notes created or edited, future events, tasks due, birthdays and anniversaries | `bool` | true (spec `pim-timeline` "What the timeline shows is configurable"). Since the Agenda view (design D40): tags 3 and 6 are kept but not used; tags 4 and 7 are its Tasks choice (both = All, 4 only = Completed only, 7 only = Due only), and both false is read as both true |
| 9 | timeline notebook | `id`, repeated | The timeline shows only these notebooks and the notebooks below them; at most 16. Absent = every notebook. A notebook that no longer exists is ignored; if none is left, every notebook is shown. |
| 10 | Agenda days back ("Past events") | `u16` | 7, 0–7 (0 = None); a larger value (older firmware allowed up to 365) is read as 7 |
| 11 | Agenda days ahead ("Future events") | `u16` | 7, 0–7 (0 = None); a larger value is read as 7 |
| 12 | Now block widgets | `bytes` | The shown widgets' ids, top to bottom, each once: 0 = date, clock and battery, 1 = book being read, 2 = schedule, 3 = due tasks, 4 = recent notes, 5 = pinned notebooks, 6 = birthdays this week, 7 = quick note, 8 = weather (the default place's, then rain warnings for outdoor events). Default 0, 1, 2, 3. Always written; empty = no widgets. Ids this firmware doesn't know (a newer one's widgets) are skipped, so writing the area back drops them; a repeated id means the default (spec `pim-home` "Today is a timeline with a Now block") |
| 13 | schedule widget days | `u8` | 1 (today), 1–7: the days from today it lists |
| 14 | due tasks widget | `u8` | 1 = today and overdue, 0 = today, 2 = all open tasks, undated ones included |
| 15 | weather on day headers | `bool` | true: the timeline's headers for today and the next 6 days show the default place's weather (spec `pim-timeline`) |
| 16–19 | Agenda categories: tasks, events, notes, contacts | `bytes` | Absent = every category (the default). Otherwise a flags byte (bit 0 set: items with no category are shown; other bits must be 0) followed by the shown categories' tag IDs, 16 bytes each, at most 16 (a reader ignores any more). Tags whose names differ only in case count as one category. Written only when not every category. A field of another size or with other flag bits is read as every category; a tag that no longer exists is ignored, and if nothing shown is left the kind shows every category. Birthdays and anniversaries follow tag 19 (spec `pim-timeline` "Agenda by category") |

**Area 4, navigation and buttons** (spec `pim-navigation`):

| Tag | Field | Type | Values |
| --- | --- | --- | --- |
| 1–6 | button action: Home tap, Home hold, Left tap, Left hold, Right tap, Right hold | `u8` | 0 = None, 1 = Agenda (was Today), 2 = Launcher, 3 = Calendar, 4 = Contacts, 5 = Tasks, 6 = Notes, 7 = Quick note, 8 = Open reader (was Continue reading), 9 = Library, 10 = Previous, 11 = Next, 12 = Jump to today, 13 = Search, 14 = Sync, 15 = Refresh screen, 16 = Confirm, 17 = Toggle frontlight, 18 = New task, 19 = New note, 20 = New contact, 21 = New event, 22 = Calculator, 23 = Weather |
| 7 | recent notebook | `id`, repeated | Picked in the notebook picker, newest first, at most 3. Kept on this device. |
| 8 | button action: Home double tap | `u8` | As tags 1–6 |
| 9 | Launcher apps shown | `bytes` | App ids in the Launcher's order: 0 = Calendar, 1 = Contacts, 2 = Tasks, 3 = Notes, 4 = Weather, 5 = Clock, 6 = Calculator, 7 = Books, 8 = Trash, 9 = Settings, 10 = Sync, 11 = Files, 12 = News, 13 = Projects. Kept on this device. |
| 10 | Launcher apps hidden | `bytes` | App ids, as tag 9. Kept on this device. |

A button field is written only when the user chose an action other than the
default. Absent = the default: Home tap is Launcher, Home double tap is None and
Home hold is Agenda; Left and Right taps are Previous and Next; holds are None.
Each button offers a fixed list (design D40; `PimButtons.cpp`): a stored action
its button no longer offers (3–7, 9 and 12–14 everywhere, 7 = Quick note
dropped by the owner on 2026-12-17; Agenda (1) on Left and Right; anything but
Launcher, Agenda, Refresh screen, Confirm, Toggle frontlight, Open reader and
None on Home; Toggle frontlight (17) on a board without a frontlight) is read
as the default, and kept until another choice is saved. In the Calendar, Left and Right holds turn pages, whatever they are set to.

Tags 9 and 10 are written together, and only when the Launcher differs
from the default; absent = the default, and so are both tags empty. The
default shows every app, in id order, except that Projects (13) comes right
after Notes (3). When read, ids above 13 and repeats are dropped, Settings
(9) is always shown, and apps in neither list (added by newer firmware and
read by this one, or new in this firmware) are put after the shown apps, in
id order, so they appear on the Launcher's last page: a list stored before
News and Projects ends with News, then Projects. The Launcher shows the apps 12 to a page. An id
this firmware doesn't know is dropped from either list, so an app that
newer firmware hid is shown again by newer firmware after this firmware
saves the Launcher: it reads as an app in neither list.

**Area 5, weather** (specs `pim-weather`, `pim-home` "Weather source is a
user setting"):

| Tag | Field | Type | Values (default first) |
| --- | --- | --- | --- |
| 1 | weather source | `u8` | 1 = Device, 0 = Off, 2 = Hub, 3 = Both. With Device, nothing is fetched until a place is saved. |
| 2 | stale age | `u8` | 3, 1–48 hours: an older forecast is fetched again on Today |
| 3 | saved place | `bytes`, repeated | In the user's order, at most 10: `i16` latitude and `i16` longitude in hundredths of a degree (rounded, -9000–9000 and -18000–18000), then the name, 1–40 bytes of UTF-8; a longer name is cut to 40 bytes at a character boundary. A place with no name, a position out of range, or the position of an earlier place is dropped. Absent = no places. |
| 4 | default place | `u8` | 0; the index of the default place in tag 3's order. Past the end = the first place. |
| 5 | rain warning threshold | `u8` | 50, 1–100 (%): outdoor events at least this likely to be wet are warned about |
| 6 | wet hour threshold | `u8` | 50, 1–100 (%): the quick answers' rain chance for a wet hour (0.5 mm of rain is wet too) |
| 7 | temperature unit | `u8` | 0 = °C, 1 = °F |
| 8 | wind unit | `u8` | 0 = mph, 1 = km/h, 2 = m/s |

The Current place (spec `pim-weather` "Current location comes from the
phone") is delivered by the hub and is not stored here.

**Area 6, clock** (spec `pim-clock`):

| Tag | Field | Type | Values |
| --- | --- | --- | --- |
| 1 | world clock place | `u8`, repeated | In the user's order, at most 8: an index into CrossPoint's time zone table (`src/util/Timezones.cpp`, append only, as CrossPoint's own time zone setting stores it). A repeated index is dropped; one past the end of this firmware's table is kept but shown only for removal. Syncing this area with other software would need the time zone name map of `pim-apps-ui` design D19. Absent = no places. |
| 2 | alarm | `bytes`, repeated | At most 10: `u16` minute of the day (0–1439, local time), `u8` repeat days (bit 0 = Monday ... bit 6 = Sunday; 0 = once), `u8` flags (bit 0 = on), then the label, 0–40 bytes of UTF-8 (cut at a character boundary). An alarm with a minute past 1439 is dropped. Read back sorted by time. |
| 3 | recent timer | `u32`, repeated | Seconds, 1–86400, newest first, each once, at most 5 |
| 4 | flash light for alarms | `bool` | false; flash the frontlight when an alarm, timer or event notice shows (Settings, Organiser). Absent = false. |

**Area 7, security and typing** (specs `pim-text-entry` and
`pim-security`):

| Tag | Field | Type | Values (default first) |
| --- | --- | --- | --- |
| 1 | word list | `text` | `en-GB`; the common-words file used, `/CrossPDA/words/<name>.txt`. 1–32 of `A`–`Z`, `a`–`z`, `0`–`9`, `-`, `_`; anything else means the default. |
| 2 | auto-capitalise | `bool` | true |
| 3 | double-space full stop | `bool` | true |
| 4 | PIN | `bytes` | **Read only when area 13 does not exist** (stores written before `hub-sync`); setting or removing the PIN writes area 13 and drops this tag. absent = no PIN. 52 bytes: `u32` PBKDF2-HMAC-SHA256 iterations (1–100,000; 10,000 when set by this firmware), a 16-byte random salt, then the 32-byte hash of the PIN's ASCII digits (4–8 of them). The digits are never stored. A field of another length or count is kept unchanged and read as a PIN no entry matches, so private records stay hidden; a new PIN or Remove replaces it. |
| 5 | lock on wake | `u8` | 0 = off, 1 = every wake, 2 = after more than tag 6's minutes asleep. Used only with a readable PIN (area 13 tag 1, or tag 4 above when area 13 does not exist). |
| 6 | lock minutes | `u16` | 15, 1–1,440; the minutes asleep for tag 5's value 2. The Security page offers 1, 5, 15, 30, 60 and 240. |
| 7 | owner information | `text` | absent = none. Up to 64 bytes of UTF-8 (longer is cut on a character), drawn on every sleep screen, e.g. "If found please call 07700 900000". |

**Area 8, calendar views** (spec `pim-item-screens`):

| Tag | Field | Type | Values (default first) |
| --- | --- | --- | --- |
| 1 | Day view start hour | `u8` | 8, 0–23 |
| 2 | Day view end hour | `u8` | 18, 1–24; must be after the start hour, or both take their defaults |
| 3 | Month view titles | `bool` | false = marks for a day's items; true = the start of their titles (portrait only: landscape always shows marks) |
| 4 | last view used | `u8` | 0 = Day, 1 = Week grid, 2 = Week boxes, 3 = Month; the Calendar reopens in it (or in the row's first view, if it was taken out) |
| 5 | view row | `bytes` | the shown views' ids (as tag 4), left to right; 1–4 bytes, each id once, else all four in id order. Always written. A view a newer firmware adds is hidden in a row saved before it. |
| 6 | last mode used | `bool` | false = Events, true = Tasks; the Calendar reopens in it |

Whether private records are shown is not stored: it is kept in RAM and
cleared by sleep (`pim-apps-ui` design D16). Whether the device is locked,
when sleep began and the PIN's wrong tries are not stored either: they are
kept in RTC memory, which survives sleep and restarts but not power loss. Whether the last view used
stays on one device is decided with sync.

**Area 9, new items** (spec `reader-to-notes` for highlights; tag 1 was
templates, removed 2026-12-14):

| Tag | Field | Type | Values (default first) |
| --- | --- | --- | --- |
| 1 | *(retired)* | `id` | Was the templates notebook. Templates were removed (owner, 2026-12-14): firmware no longer writes this tag and drops it when read. Do not reuse tag 1. |
| 2 | highlight notes | `u8` | 0 = one note per book, 1 = one note per highlight. Not written at 0; another value reads as 0. |
| 3 | highlight notebook | `id` | absent = the default notebook; where new highlight notes go. Not written when none. A notebook that no longer exists means the default notebook. |
| 4 | highlights to notebook | `u8` | 0 = off, 1 = on: each highlight made in a book also goes to a note (one per book or one per highlight, by tag 2). Not written at 0; another value reads as 0. |
| 5 | library covers | `u8` | 0 = List, 1 = Covers: the Library's view (`pim-apps-ui` 30.5). Not written at 0; another value reads as 0. |

**Area 10, learned words** (spec `pim-text-entry` "The user's words are
learned", `pim-apps-ui` design D12):

| Tag | Field | Type | Values |
| --- | --- | --- | --- |
| 1 | learned words | `bytes` | UTF-8 lines `word<TAB>count<LF>`, sorted by the word with `A`–`Z` folded. At most 3000 lines; count 1 to 2^32−1. Lines that don't parse are dropped. Absent = no words. |

**Area 11, clock state** (spec `pim-clock`), kept on this device: what the
stopwatch, timer and snooze are doing. Times are `i64` milliseconds since
1970 UTC, so the stopwatch and timer keep counting while the device sleeps.
Only fields in use are written.

| Tag | Field | Type | Values |
| --- | --- | --- | --- |
| 1 | stopwatch start | `i64` | When the running stopwatch was started; absent = stopped. A negative time is dropped. |
| 2 | stopwatch banked | `i64` | Milliseconds counted before tag 1's start (time before a stop); absent = 0 |
| 3 | lap | `u32`, repeated | The stopwatch's milliseconds at each lap, oldest first, at most 20 |
| 4 | timer end | `i64` | When the running timer ends; absent = not running |
| 5 | timer left | `u32` | Milliseconds left on a paused timer, at most 86 400 000; absent = not paused |
| 6 | timer duration | `u32` | Seconds, 0–86400: the duration last started (or added by +5 min) |
| 7 | snooze | `bytes` | `i64` when the snoozed alarm rings again, `u16` its minute of the day (0–1439), then its label (0–40 bytes of UTF-8). It rings with that time and label whatever happens to the alarms meanwhile. A snooze that came due while the device slept rings late, once, on the next organiser screen. Absent = no snooze. |

**Area 12, calculator** (spec `pim-calculator`), kept on this device: the
memory and the number shown, so both survive sleep. Written when the memory
changes and when the Calculator closes. Both fields are always written.

| Tag | Field | Type | Values |
| --- | --- | --- | --- |
| 1 | memory | 8 bytes | IEEE 754 double, little-endian. Not finite, magnitude 1e100 and over, or a field that isn't 8 bytes reads as 0; below 1e-99 reads as 0. |
| 2 | number shown | 8 bytes | The same; shown again with no sum pending. 0 after an error. |

**Area 13, shared security** (spec `pim-security`; `hub-sync` design D13),
**synced** between paired copies in both directions:

| Tag | Field | Type | Values |
| --- | --- | --- | --- |
| 1 | PIN | `bytes` | absent = no PIN. The same 52-byte form as area 7 tag 4 (PBKDF2-HMAC-SHA256 iterations, salt, hash), with the same rule for a field of another length. |

- **Which PIN counts:** if an area 13 record exists (any version), its tag 1
  is the PIN, and absent means no PIN; only if there is no area 13 record does
  area 7 tag 4 count (stores written before this change). Setting or removing
  the PIN writes area 13 (tag 1 present or absent) and drops area 7 tag 4.
- **Moving an existing PIN** (decided 2026-12-24 after review, main agent
  default): when the device opens a store that has area 7 tag 4 and no area 13
  record, it writes area 13 with that PIN and drops area 7 tag 4, so a PIN set
  before `hub-sync` reaches paired copies. The hub writes area 13 **only when
  its user sets or removes the PIN**: an area 13 record written by default
  would mean "no PIN" and, being newer, could remove the device's PIN.
- Both copies can change it; the field with the newer stamp wins (*Field
  stamps*, below). A PIN changed on another copy arrives at the next sync;
  until then this copy keeps using its old one.
- **Hide again:** when a received area 13 record changes the PIN, the copy
  hides private items again, as at a lock, so the new PIN is needed to see
  them.

**Area 14, automatic sync** (`hub-desktop-redesign` design D14), kept on
this device: when the device syncs on its own. Both fields are always written.

| Tag | Field | Type | Values |
| --- | --- | --- | --- |
| 1 | mode | `u8` | 0 Off (default), 1 when plugged in, 2 plugged in and on battery, 3 always live. Past 3 reads as Off. |
| 2 | interval | `u8` | Minutes between syncs on battery for mode 2: 15, 30 (default) or 60. Any other value reads as 30. |

## Field stamps

Items (`0x10`) and settings records (`0x14`) carry, in tag 65520, the version
at which each of their fields last changed. This lets any copy merge two
versions of a record **field by field** without keeping old versions
(`hub-sync` design D5; owner approved the encoding on 2026-12-24). Notebooks,
tags and links carry no stamps: they have few fields and stay whole-record
newest-wins. Meta entries carry none either.

**Value of tag 65520:**

| Size | Field | Notes |
| --- | --- | --- |
| 8 | stamped-for | `u64`: the entry version these stamps were written with. |
| 8 | base | `u64`: the stamp of every field not listed below. |
| 10 × n, or 34 | entries | One per listed field, in ascending tag order, each tag at most once (see below). |

Each entry is one of:

| Size | Entry | Contents |
| --- | --- | --- |
| 10 | any field but the body | `u16` tag, `u64` version of its last change |
| 34 | an item's body (tag 2) | `u16` 2, `u64` version of its last change, 8-byte copy ID of the copy that made that change, `u64` based-on version, 8-byte based-on copy ID |

- **A field is a tag.** A repeated field (such as excluded dates, item tag 10)
  is one field: all its values together carry one stamp. Unknown fields are
  fields by their tag too.
- **A listed tag with no field in the record** means the field was removed at
  that version. Removing a role lists every tag of that role it removed.
- **The body's origin and based-on:** if the body has no entry, its stamp is
  the base, its origin is the entry's origin, and it is based on nothing
  (version 0, all-zero copy ID). A writer must add the body entry whenever
  those implied values would no longer be right (for example when another copy
  saves the record and so changes the entry's origin).
- **A new record** writes stamped-for = base = its version and no entries
  (16 bytes).
- **Valid stamps:** the value is valid only if its length is exactly 16 plus
  its entries, the tags ascend, and stamped-for equals the entry's version.
  Otherwise the stamps are **absent**. A value of the wrong size counts as
  damage (as any known tag) and is replaced on the next save.
- **Absent stamps** (every record written before this change, and records
  edited by firmware that doesn't know stamps): every field counts as stamped
  at the entry's version; the body's origin is the entry's origin and it is
  based on nothing. Such a record then merges by the normal field rules
  below; as all its fields carry one stamp, it usually takes or loses every
  field together. Bodies with different texts from different origins always
  produce a conflict note, so nothing typed is lost.
- **No format version bump.** Firmware that predates stamps keeps tag 65520 as
  an unknown field and writes it back unchanged, so it still opens and saves
  the store. If it edits the record, stamped-for no longer matches the entry's
  version and the stamps count as absent.

**What a writer does on every save** of an item or settings record:

1. Read the stored version of the record (its winning entry) and its stamps
   (absent stamps as above).
2. For each field (by tag, known or unknown), compare the new value with the
   stored one. A field that changed, appeared or disappeared gets the new
   version as its stamp; every other field keeps its stamp.
3. **The body** keeps its entry if unchanged. If it changed: version = the new
   version, origin = this copy, and based-on = the previous body stamp (version
   and origin), unless the previous body stamp's origin is this copy, in which
   case based-on stays as it was (consecutive edits on one copy keep the same
   based-on).
4. Write base unchanged (from the stored stamps, or the stored entry's version
   if they were absent), list every field whose stamp differs from base, and
   set stamped-for to the new version.

**Received records** (from sync) are written with their stamps exactly as
received; a copy never re-stamps a record it didn't edit. Restoring a backup
is an edit: it stamps every restored field at the new version (*Restore*).

**Merging two versions** (the hub does this, design D6; the device never
merges):

- Each field takes the value with the newer stamp.
- **Equal stamps with different values** (two copies issued the same hybrid
  version; stamps carry no copy ID) take the value from the record with the
  higher origin, as whole-record ties are broken (owner approved, 2026-12-24).
- **Bodies conflict** when their texts differ, their stamps differ, their
  origins differ, and neither is based on the other's stamp (version and
  origin). A conflict keeps
  the body with the newer stamp on the item and saves the other as a conflict
  note (design D7).

**Cost:** 16 bytes per item or settings record, 10 more per field changed since
it was created, and 34 once the body has been edited; nothing in the
in-memory index.

## Labelled deletion markers

`hub-sync` design D8, decided 2026-12-24. When a record is deleted because an
item is deleted, its marker says so, so the hub can bring it back exactly if
the item is kept:

| Tag | Name | Value | Written by |
| --- | --- | --- | --- |
| 65521 | deleted with | `id` (16 bytes) | `deleteItem` on every marker of a link, changed occurrence or file item it deletes: the ID of the item whose deletion took it. A changed occurrence's or file's own links name the occurrence or file. |
| 65522 | swept for | `id` (16 bytes) | The hub's orphan sweep on every link marker it writes: the ID of the deleted item the link joined (for a file's type 6 link, the note). Also on the marker of a file item it sweeps (`pim-projects`): the ID of the file's note; a file that never had a note gets a plain marker. |

- A labelled marker also keeps **the deleted record's last fields**, unchanged
  and in their usual order (an item's tag 65520 included). The label goes in
  tag order: after every kept field with a lower tag, before any kept field
  with a higher one (an unknown tag above 65521). Its type and ID are the
  record's as for any marker. If the record can't be read, or the marker
  would pass the entry size limit, a plain marker (no fields, no label) is
  written instead.
- The item's own marker, and markers from a user's own unlink or delete, carry
  no label and no fields.
- **Reading:** the entry is a deletion marker in every way (flags bit 0); the
  record is gone. Only the hub's merge reads the label and the kept fields
  (design D8). A label whose value isn't 16 bytes is ignored; the marker still
  deletes. Readers that predate this change already ignore marker fields (the
  firmware's index checks only the flags, `lib/PimStore/src/PimStore.cpp`)
  and compaction copies entries byte for byte
  (`lib/PimStore/src/PimLog.cpp`, `Log::writeSnapshot`), so labels survive
  older firmware and last as long as the marker. No format version bump.
- **Bringing back** item X: every record whose winning entry is a marker
  labelled X (either tag) is written again as a new version from the kept
  fields, every field stamped at that version (a new tag 65520 replaces the
  kept one).

## Sync file

`/CrossPDA/sync-peers-<N>.log` (on the desktop, the same name in its store
folder) holds this copy's pairings and its knowledge vector (`hub-sync` design
D3, D9, D11). It uses **the log's entry layout** (magic, length, type, flags,
ID, origin, version, fields, CRC32; *Entry layout* above), so a torn or
damaged entry is found the same way, and the same codec reads it. It is not a
store log: its record types below are its own, and the store never loads it.

- **Generations:** `N` counts from 1, as for the log. The copy reads the
  highest generation that is complete; generation 1 is complete as soon as it
  has its header, a higher one only once it has its "complete" entry (as for
  the log: entries appended after it don't make it incomplete).
  Higher, incomplete generations (a cut rewrite) are ignored and deleted at
  open, so their number is used again by the next rewrite (the log's cut
  compactions work the same way). Files are never renamed (store rule).
- **Whose file:** a generation whose header origin is not this copy's copy ID
  (Reset sync identity cut short between the log's compaction and the new
  sync file) is not used: its pairings and vector are dropped and a new
  generation with neither is written. A card clone keeps the copy ID, so this
  does not catch clones (see *Copied stores*).
- **Unreadable:** if the size or bytes of the highest generation can't be
  read, no file is deleted and the copy refuses to save pairings or its
  vector until a later open reads it.
- **Appends:** new entries go at the end of the generation in use. The latest
  entry (by version) for an ID wins.
- **Rewrite:** when the file passes 16 KB, the copy writes the winning entries
  into generation `N + 1`, then a "complete" entry; only then is the old
  generation deleted (at the next open).
- **Not synced, not in backups.** A backup holds only the log.
- **Keys on the card (owner, 2026-12-24):** the pairing keys are stored in
  clear here. Anyone holding the card holds them, as they already hold every
  record; a cloned card carries the pairings (see *Copied stores*).

**Entry types:**

| Type | Entry | ID |
| --- | --- | --- |
| `0x01` | Header: tag 1 format version (`u16`, 1), tag 2 generation (`u32`) | all zeros |
| `0x02` | Complete: tag 1 entry count (`u32`), tag 2 CRC32 of every byte before it (`u32`), as the log's | all zeros |
| `0x30` | Pairing | the pairing ID |
| `0x31` | Knowledge vector | all zeros |

Origin is this copy's copy ID and version a new version from this copy's
clock, so later entries win.

**Pairing (`0x30`).** A deletion marker (flags bit 0, no fields) removes the
pairing.

| Tag | Field | Type | Notes |
| --- | --- | --- | --- |
| 1 | pairing key | 32 bytes | `HKDF-SHA256` output from pairing (`docs/pim-sync-protocol.md`); the PSK, discovery and confirm keys are derived from it when needed. |
| 2 | peer copy ID | 8 bytes | The other copy's copy ID; replaced when an authenticated session shows a new one (design D10). |
| 3 | peer name | `text` | Up to 64 bytes. |
| 4 | peer vector | `bytes` | The other copy's vector from its last Done, in the protocol's vector encoding; absent = empty. Used only to decide when deletion markers may be removed (design D8). |
| 5 | peer areas | `bytes` | The other copy's settings-area list from its last Done, one byte per area, ascending; absent = none yet. |
| 6 | address | `text` | Device only: the hub's last address, e.g. `192.168.1.20:47321`. |
| 7 | last session | `timestamp` | When the last complete session with this pairing ended; absent = never. |
| 8 | peer's own highest | `u64` | The highest version received from the peer's own copy ID; used to detect copied stores (design D16). Raised after each durable batch from that peer; reset to 0 with tag 4 when the peer's copy ID changes. Absent = 0. |
| 64 | Inbox adoption pending | `id` | Hub only (added 2026-12-25): the hub's default notebook at the Hello of the pairing's first session, kept until the adoption is done or the first session ends with Done (design D13). |
| 65 | device area 1 | `bytes` | Hub only: the device's settings area 1 entry (a whole log entry) as received while an adoption is pending; removed with tag 64. |

**Knowledge vector (`0x31`).** Tag 1: the vector, in the protocol's encoding,
holding every origin **except this copy's own**. A new entry is appended after
each batch received in a sync is durable, and at the end of each direction
(`docs/pim-sync-protocol.md`), before the batch is acknowledged; it is only
ever raised.

**This copy's own vector entry is not stored:** it is this copy's clock, the
highest version in the log at open (or any version issued since). That is at
least every version this copy has issued, even after compaction drops some,
because a compaction's own header and "complete" entry carry new versions.

## Restore

Since `hub-sync`, restoring a backup is no longer a byte copy, and **the copy
ID never changes**. Both modes read the backup entry by entry and write into
the live log as new versions from this copy (origin = this copy, new versions
from its clock), with sync and compaction held, then run a normal compaction
(design D15). Backups keep their format, so older backups restore in both
modes. Meta entries are not copied.

- **Stamps in both modes:** a restored record is written with every field
  stamped at its new version (base = the new version), and its body entry is
  written like a local edit of the current body (origin this copy; based-on
  kept from the current body when that is this copy's own), unless the
  current body came from another copy: then it is made as if the backup's
  text had been typed again on top of the backup's own body (based-on the
  backup body's stamp if that came from another copy, otherwise the backup
  body's based-on). Decided 2026-12-24 after review. So text typed on
  **another copy** since the backup and not edited here is kept by the hub as
  a conflict note, even if it had synced here; text this copy edited since
  the backup is replaced, even an edit of text that came from another copy
  (owner confirmed, 2026-12-24: once edited here it counts as this copy's). A
  hub restoring its own store runs the same check against its current record
  and makes the conflict note itself.
- **Restore from backup** (the backup wins): every record in the backup is
  written as a new version; every record in the store but not in the backup
  gets a deletion marker. The next sync spreads this to
  every paired copy: short fields edited elsewhere since the backup are
  overwritten by the backup's values; note text typed elsewhere since, and
  not edited on this copy, is kept as a conflict note (owner confirmed,
  2026-12-24). Note text edited on this copy since the backup is replaced, a
  true rollback here, even where the edit was of text from another copy
  (owner confirmed, 2026-12-24).
- **Restore latest** (bring back what was lost): only records that are in the
  backup but deleted (a deletion marker) or missing in the store are written
  back as new versions; everything else is left alone.
- **Settings records**, the device-only areas included, are restored like any
  other record in both modes.
- **Restore from backup deletes only after a whole read:** the deletion
  markers for what the backup lacks are written only if the backup was read
  to its end with no damage, no read error and its "compaction complete"
  entry; otherwise the restore stops (records already written stay).
- **Unfinished restore:** `/CrossPDA/restore.unfinished` (the chosen
  backup's file name, ASCII) is written before the first restored record and
  deleted once every record and marker is written. If it is present at open,
  the store mixes old and restored records; the device reports it, and
  restoring again finishes the job. It is not part of the log.

## Copied stores and "Reset sync identity"

The copy ID and the pairings live on the card (*Sync file*). Copying the store
folder to another card, or cloning the card, therefore gives two machines one
copy ID and the same pairings, and their records then mix under one origin
(design D16).

- **Detected:** the hub refuses a session when the device's vector claims less
  for its own copy ID than the hub has already received from it (sync file tag
  8), or when a received record has the same origin and version as one the hub
  holds but different bytes. The device shows "This device's data looks
  copied from another device or an old card".
- **Reset sync identity** (device Sync screen): a compaction into a new
  generation whose header carries a new random copy ID, and all pairings
  removed (a new sync-file generation with no pairing entries and an empty
  knowledge vector). Records keep their origins and versions. The user then
  pairs again; the first sync skips what the hub already holds.
- **Not detectable:** a clone whose new versions all stay above what the hub
  has seen and never collide with the original's. An edit can then be lost.
  So: **restore from a backup instead of copying the store folder or cloning
  the card.** Restoring (above) never changes the copy ID and is always safe.

## Weather cache

`/CrossPDA/cache/weather/w_<lat>_<lon>.bin` holds the last forecast for one
position (design D14). `<lat>` and `<lon>` are the rounded request
coordinates in hundredths of a degree, as signed decimals
(`w_5277_-122.bin`), so a renamed place or the Current place finds its
forecast by where it is. The file is a copy of an Open-Meteo answer, not part
of the store: it is not synced or backed up, and deleting it only means
fetching again. Written and read by `encodeForecast` / `decodeForecast`
(`lib/PimUi` `PimWeather.*`). All numbers are little-endian.

| Bytes | Field |
| --- | --- |
| 3 | `PWF` |
| 1 | version, 1 |
| 8 | i64: when it was fetched, milliseconds since 1970 UTC |
| 4 + 4 | i32: the rounded request latitude and longitude, hundredths of a degree |
| 4 | i32: the place's offset from UTC when fetched, seconds |
| 8 | i64: the time of the first hour, seconds since 1970 UTC |
| 2 + 2 | u16: number of hours (at most 384), number of days (at most 16) |
| | the hour records (24 bytes each), then the day records (35 bytes each) |

The hours follow each other one hour apart from the first. Any change to this
layout takes a new version number. A reader ignores the file, and fetches
again, if:

- the magic or the version is not one it knows;
- the size is not exactly the header plus the counted records;
- a count is above its limit;
- the first hour is outside 2000-2099, or the offset is beyond ±18 hours.

Missing readings (null in the answer) are stored as `0x8000` for signed
16-bit fields, `0xFFFF` for unsigned 16-bit fields and `0xFF` for bytes.
Rain, rain chance and gusts describe the hour before the reading's time, as
in Open-Meteo. Days are the place's local dates, so for a place in another
time zone they are offset from the device's days.

**Hour record (24 bytes):** i16 temperature, i16 feels-like temperature,
i16 dew point (all 0.1 °C); u16 rain (0.1 mm in the hour), u16 wind and u16
gusts (0.1 km/h), u16 wind direction (degrees), u16 pressure at sea level
(0.1 hPa), u16 visibility (10 m); u8 WMO weather code, u8 day (1) or night
(0), u8 rain chance (%), u8 humidity (%), u8 cloud cover (%), u8 UV index
(0.1).

**Day record (35 bytes):** u32 date (YYYYMMDD, the place's local date); i64
sunrise and i64 sunset (seconds since 1970 UTC, 0 = none); i16 high and i16
low (0.1 °C); u16 rain (0.1 mm in the day); u16 highest wind and u16 highest
gusts (0.1 km/h); u16 main wind direction (degrees); u8 WMO weather code;
u8 highest rain chance (%); u8 highest UV index (0.1).

## Spec coverage

Every field the specs require has a tag above:

- **`pim-items`:** title, body, created, changed, roles, note position, task
  fields, event fields (start, end, all day, time zone, location, alarms),
  contact fields, custom labels (settings area 1), private, source.
- **`pim-organisation`:** notebook name, parent and position; item notebook
  (only notes, contacts and plain events; tag 6 all-zero and ignored
  otherwise); default notebook (settings area 1); tag name; tagging (link
  type 4).
- **`pim-links`:** link from, to and type; subtask position.
- **`pim-recurrence`:** repeat rule (iCalendar RRULE text, items tag 9);
  excluded dates (items tag 10); changed occurrences (link type 3 with its
  original date); last handled occurrence of a repeating task (items tag 517).
- **`pim-store`:** ID, origin and version in every entry header; deletion
  markers (flag bit 0); format version (log header); trash time (items tag 8);
  CrossPDA settings (type `0x14`).
- **`pim-appearance`, `pim-home`:** settings areas 2 and 3.
- **`pim-item-screens`:** settings area 8 (Day view hours, Month titles,
  the last view used for "Reopening", the view row, the last Events / Tasks
  mode).
- **`reader-to-notes`:** settings area 9 (highlight notes and their
  notebook; tag 1, the old templates notebook, is retired).
- **`pim-text-entry`:** settings area 7 (word list, auto-capitalise,
  double-space full stop) and area 10 (the user's learned words).
- **`pim-sync`, `hub-app`** (`hub-sync`): field stamps (tag 65520), the synced
  PIN (settings area 13), the sync file (pairings, keys, vectors), the two
  restore modes, and Reset sync identity.
- **`tasks-without-notebooks`:** which roles combine (task alone or with
  event only; roles tag 5); which items are in a notebook (tag 6); the
  one-time tidy that splits old note-and-task and task-and-contact items
  (flipped IDs, the field and link tables) and clears tag 6 on tasks.
- **`pim-projects`:** the project role (roles bit 16), start date and target
  date (items tags 1282–1283; 1280, 1281, 1284 and 1285 reserved); no
  notebook (items tag 6 all-zero and ignored); membership (link type 5).
- **`pim-attachments`:** the file role (roles bit 32), file name, size, hash,
  media type and added on (items tags 1536–1540); no notebook (items tag 6
  all-zero and ignored); the note (link type 6); the delete cascade from a
  note to its files and the hub's orphan sweep of files (labelled markers).

## Open points

- **Settings and sync.** Settings records carry field stamps, so two copies
  changing different settings of one area no longer lose either change. Which
  areas sync: 1 (store) and 13 (shared security) in milestone 1 (`hub-sync`
  design D13); the others stay on each copy until added to the protocol's
  area list.
- **Joplin import** (step 4) decides whether Joplin's own 32-character IDs
  become record IDs, and how due times map, since tag 512 holds a date only.
