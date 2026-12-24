# CrossPDA record format

This is the byte-level format of the CrossPDA organiser store: the log files in
`/CrossPDA/` on the SD card. The firmware (`lib/PimStore/`) and the later desktop
and Android apps must all follow it. The design reasons are in
`openspec/changes/core-data-model/design.md` (D1–D3, D6–D9, D13, D14).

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
| `/CrossPDA/restore.pending` | Present only while a backup is being copied in as a new generation: 4 bytes, that generation number (u32, little-endian). At open, if the named generation has no header or no matching "compaction complete" entry (a partial copy), it is not loaded and is deleted; then this file is deleted. If that delete fails, or the generation can't be read, this file stays, the generation is not loaded, and the check runs again at the next open; while it can't be read, saves are refused. |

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
the copy that wrote it. Restoring copies the backup byte for byte as a new
generation, so the restored store takes the backup's copy ID. That is right for
a device restoring its own backup. Restoring another copy's backup would give
two copies one ID; the sync change must handle this before the apps write
backups (open point in `HANDOVER.md`).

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
  of the copy doing the deletion as origin, a new version, and no fields.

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
  if a reader finds it more than once, the last one counts.
- **Absent fields.** A field that is absent has no value (for example, no due
  date), and the tables give the default where there is one. For `text` fields,
  absent and empty mean the same; writers leave empty text fields out.
- Unknown fields are kept with their tag, length and bytes, and are written back
  in the same order relative to each other.
- **A known tag with a value of the wrong size** is ignored and reported as
  damage, and is dropped when the record is next saved; the rest of the record
  still loads.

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

One item can carry any combination of the four roles. When a role is removed,
every field in that role's tag range is removed, including fields this version
does not know. Fields outside the role ranges are kept.

**Common fields** (tags 1–31):

| Tag | Field | Type | Spec requirement |
| --- | --- | --- | --- |
| 1 | title | `text` | Items have a title and a Markdown body |
| 2 | body | `text` (Markdown) | Items have a title and a Markdown body |
| 3 | created | `timestamp` | Items have a title and a Markdown body |
| 4 | changed | `timestamp` | Items have a title and a Markdown body |
| 5 | roles | `u8` bit set: 1 note, 2 task, 4 event, 8 contact | Items carry any combination of four roles. Unknown bits are kept. Absent = no roles. |
| 6 | notebook | `id` | Every item is in exactly one notebook. Always written. If it names no existing notebook, the item is shown in the default notebook. |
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

A changed occurrence is an event-only item with no repeat rule. Its link's
original date (tag 5) is not produced by the series while the item exists,
even in the trash. Deleting it adds that date to the series' excluded dates
(tag 10), so the date stays free. Deleting the series deletes its changed
occurrences. If one item has several occurrence-of links, the lowest link ID
counts.
| 4 has tag | Tagging | the item | the tag |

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
| 12–15 | Reserved. |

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
| 9 | Launcher apps shown | `bytes` | App ids in the Launcher's order: 0 = Calendar, 1 = Contacts, 2 = Tasks, 3 = Notes, 4 = Weather, 5 = Clock, 6 = Calculator, 7 = Books, 8 = Trash, 9 = Settings, 10 = Sync, 11 = Files. Kept on this device. |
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
from the default (every app shown, in id order); absent = the default. When
read, ids above 11 and repeats are dropped, Settings (9) is always shown,
and an app in neither list (one added by newer firmware, read by this one,
or new in this firmware) is put after the shown apps, so it appears on the
Launcher's last page. The Launcher shows the apps 12 to a page. An id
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
| 4 | PIN | `bytes` | absent = no PIN. 52 bytes: `u32` PBKDF2-HMAC-SHA256 iterations (1–100,000; 10,000 when set by this firmware), a 16-byte random salt, then the 32-byte hash of the PIN's ASCII digits (4–8 of them). The digits are never stored. A field of another length or count is kept unchanged and read as a PIN no entry matches, so private records stay hidden; a new PIN or Remove replaces it. |
| 5 | lock on wake | `u8` | 0 = off, 1 = every wake, 2 = after more than tag 6's minutes asleep. Used only with a readable PIN (tag 4). |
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
- **`pim-organisation`:** notebook name, parent and position; item notebook;
  default notebook (settings area 1); tag name; tagging (link type 4).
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

## Open points

- **Settings and sync.** One record per area means that, once sync exists,
  changes to two settings of the same area on two copies conflict, and one is
  lost. Areas are kept small for this reason, and the button and security
  areas (4 and 7) are separate so sync can leave them on the device. Which
  areas sync is decided with sync (`hub-sync`, step 3).
- **Joplin import** (step 4) decides whether Joplin's own 32-character IDs
  become record IDs, and how due times map, since tag 512 holds a date only.
