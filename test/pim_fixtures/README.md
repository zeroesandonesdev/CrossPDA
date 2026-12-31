# Shared PimStore fixtures

Example data for every implementation of the CrossPDA store format
(`docs/pim-record-format.md`). The firmware's C++ tests check these now
(`test/pim_store/FixtureTest.cpp`); the Kotlin apps will check the same files,
so both read the format the same way (design D12 in
`openspec/changes/core-data-model/design.md`).

## `logs/`

Each `<name>.log` is a complete store log as the firmware writes it, and
`<name>.json` is what a reader must see after opening it on 2027-01-07 UTC:

- `open`: the open result: `status` (`ok`, `readOnlyNewer`, …), `tornTail`
  (the last save was cut short and dropped), `damagedRegions` and
  `writable`.
- `notebooks`: in tree order, parents before children.
- `items`: sorted by ID, trashed items included. Optional fields appear only
  when set. Dates are `YYYYMMDD`, times are minutes since local midnight, and
  `created`, `changed`, `completedAt` and `trashedAt` are ms since 1970 UTC.
  `unknownFields` lists fields this version doesn't know, kept as bytes.
- `links`: links between visible items, sorted by ID; `originalDate` is set
  for `occurrenceOf`.
- `tags`: tags in use, sorted by ID.
- `about`: what the fixture shows (not part of the comparison).

| Fixture | Shows |
| --- | --- |
| `basic` | Nested notebooks, one item of each role, a note that is also a task, an attachment, a subtask, a tag used with two spellings |
| `edits` | An edited item, a deleted one (marker only), a trashed one, a done task, an unknown field kept |
| `repeats` | A weekly event with a deleted and a changed occurrence; a repeating task with one occurrence completed |
| `torn-tail` | The last save cut short: dropped, the rest loads |
| `stamps` | hub-sync: field stamps (tag 65520) after a title and a body edit, labelled markers (tag 65521) from a deleted series, the area 13 PIN. A new fixture's files are written by the first test run |
| `newer-format` | A header with format version 2: readable, saves refused |

The logs are made by `FixtureTest.cpp`. After a deliberate format change, run
`PIM_FIXTURES_REGENERATE=1 build/test/pim_store/PimStoreTest
--gtest_filter=Fixtures.*` and review the diff. A change to an existing
fixture's JSON means old logs read differently, so it needs a format version
decision (see the format document).

## `rrule/cases.json`

RRULE subset cases. Each case gives a rule, the series start, the event
length in extra days (`spanDays`), excluded dates and a range; `occurrences`
lists the start dates of occurrences whose days overlap the range. `invalid`
lists rules a reader must refuse. All rules are in writer order, so writing a
parsed rule must give the same text.

The expected dates come from `make_rrule_cases.py`, a day-by-day calendar walk
in Python written separately from the C++ engine. Add cases there and run
`python3 test/pim_fixtures/make_rrule_cases.py`.

## `sync/`

Shared cases for hub-sync (`openspec/changes/hub-sync/`, design D5-D8 and D17;
`docs/pim-sync-protocol.md`). The firmware's sync tests (tasks 2.x) and the
desktop app's tests (tasks 4.x) both check them. Every record is a complete
log entry as hex (`hex`), exactly the bytes a store writes, with a readable
`summary` that is not part of the comparison. The summaries name copies `D`
(device, `1122334455667788`), `H` (hub, `99aabbccddeeff00`, the higher
origin) and `P` (a third copy), and give versions as seconds after
2026-12-24T12:00:00Z and a counter.

- `merge/<case>.json`: the hub's merge (D6-D8). `hub` is what the hub holds,
  oldest first; `batches` arrive in order (a replay case sends the same batch
  twice). `expect.written` lists every entry the hub writes, in order: an
  incoming entry kept as it is, or a new hub version. **Hub versions follow
  the clock rules:** the hub's wall clock stands at `hubWallClock` (also the
  conflict notes' created and changed times); its version clock starts above
  the highest version in `hub` and, before each batch is written, moves above
  every version in that batch (D17); each new version is the larger of
  `hubWallClock` (counter 0) and the last version plus one. `localDate` is
  for conflict-note titles. `conflicts` and `restored` are the Done counts.
  `expect.abort` instead means the session ends with that Abort code and
  nothing is written. Deletion markers written by `deleteItem` and by the
  hub's orphan sweep are labelled (tags 65521 "deleted with" and 65522 "swept
  for") and keep the deleted record's fields; summaries show them as
  `DELETED with <item>` or `DELETED swept for <item>`.
- `export/<case>.json`: what a copy sends (protocol "What to send"):
  `expectSend` from `store`, the receiver's vector, the shared settings areas
  and the areas shared at the last session, in sending order.
- `clock/cases.json`: the clock-ahead rule (D17): batches checked against
  `receiverTrustedTime`; a batch with an entry more than 24 h ahead gives
  Abort 9 and writes nothing.
- `idlist/cases.json`: the ID list on the first session of a pairing (D8):
  `expectDeleted` are the records the copy deletes without markers. Only
  synced records count: settings of areas outside `sharedAreas` are kept.
- `frames.json`: whole frames for waiting (Wait, Go, Keepalive, a Go with a
  byte from a later version, and an old hub's Abort 8). Written by hand, not
  by `make_sync_fixtures.py`. Both codecs decode each one; those with
  `encodes` true are also what the codec writes. After any edit both codec
  tests (`SyncWire.WaitingFramesMatchTheSharedFixtures` and
  `FramesTest.waitingFramesMatchTheSharedFixtures`) must pass.
- `pairing.json`: one pairing with every derived value (keys, commitment,
  transcript, code, pairing key and ID, the PSK, discovery and confirm
  sub-keys, confirm values, discovery request,
  tag and reply), plus the all-zero shared-secret case.

| Merge case | Shows |
| --- | --- |
| `one-side-change` | Only the device changed: its entry is written as it is |
| `different-fields` | Hub changed priority, device the due date: both kept in a hub version |
| `concurrent-lower-version-newer-field` | The device's entry has the lower version but the newer due date: not ignored |
| `same-field` | Both changed the title: the newer stamp wins |
| `equal-stamps-higher-origin` | Same stamp, different values: the higher origin's value wins |
| `body-conflict` | Text changed on both: the newer stays, the other becomes a conflict note |
| `consecutive-own-edits` | Two text edits on one copy: no conflict |
| `based-on-the-other` | An older text the hub's text was based on: no change |
| `private-conflict-note` | The conflict note of a private item is private |
| `conflicts-notebook-deleted` | A conflict while the hub holds "Conflicts" deleted: the notebook is written again first |
| `private-series-conflict-note` | A conflict on a changed occurrence of a private series: the note is private |
| `deletion-vs-unchanged` | A deletion wins; the hub's own link to the item is swept |
| `deletion-vs-later-edit` | The hub edited a series after the device deleted it: kept, with its occurrence and links |
| `replay-deletion-vs-later-edit` | The same batch twice: the second changes nothing |
| `unlink-then-delete-stays-unlinked` | A link removed just before the deletion (no label) stays removed |
| `new-link-then-delete-vs-later-edit` | A link the hub never held live comes back from its labelled marker |
| `unlink-after-hub-deletion-stays-unlinked` | After a hub deletion, a link the user removed on purpose stays removed |
| `hub-deletion-vs-later-device-edit` | The hub deleted, the device edited later: the item, its links and a swept link come back |
| `device-clock-ahead` | The device's entry is above the hub's wall clock: the merge result is still above it |
| `incoming-equal-result-loses-by-version` | The result equals the incoming entry, which loses by version: a new hub version |
| `hub-equal-result-loses-by-version` | The result equals the hub's entry, which loses by version: a new hub version |
| `restore-latest-after-hub-deletion` | Restore latest of a note the hub deleted: it and its link come back |
| `restore-from-backup-keeps-other-text` | Restore from backup: text typed on the desktop since becomes a conflict note |
| `restore-from-backup-replaces-own-text` | Restore from backup: the device's own later text is replaced, no note |
| `restore-from-backup-rolls-back-edited-other-text` | Restore from backup: desktop text the device then edited is rolled back, no note |
| `restore-from-backup-rolls-back-edited-other-text-unsynced` | The same when the device's edit never reached the hub |
| `replay-body-conflict` | A conflict replayed: no second note, no second count |
| `role-removal` | A removed role takes its fields, even a newer one from the hub |
| `unknown-fields` | A field this version doesn't know merges by tag |
| `link-to-deleted-item` | A new link to an item the hub deleted is deleted |
| `stale-stamps` | Stamps written back by older firmware count as absent |
| `no-stamps` | A record from before field stamps |
| `settings-fields` | Settings merge field by field; tag 2 is not a body there |
| `resent-same-entry` | An entry held byte for byte is ignored |
| `same-version-different-bytes` | Same origin and version, other bytes: Abort 4 (looks copied) |

The records and expected results come from `sync/make_sync_fixtures.py`, a
reference merge in Python written from the documents, separately from the C++
and Kotlin code. It also writes `projects/` and `tasks/` (below). `pairing.json` comes from `sync/make_pairing.py`, which
computes everything twice, with a pure-Python X25519, HMAC and HKDF and with
the `cryptography` package, and stops if they differ. After changing a case
or the protocol, run both with `python3 -I` and review the diff:

```
python3 -I test/pim_fixtures/sync/make_sync_fixtures.py
python3 -I test/pim_fixtures/sync/make_pairing.py
```

## `projects/`

Shared cases for Projects and attachments (`openspec/changes/pim-projects/`,
design D2-D6; `docs/pim-record-format.md`, the project and file roles and
link types 5 and 6). `sync/make_sync_fixtures.py` writes them with the sync
cases (`write_projects`), so records use the same hex entries, summaries,
copies (`D`, `H`, `P`) and versions as `sync/`.

The firmware's `test/pim_store/ProjectsTest.cpp` reads `store.json`,
`delete/note-with-file.json` and the device's side of `merge/two-projects`
(pim-projects tasks 3.1 and 3.2). The hub reads the folder from task 5.1.
The cases sit outside `logs/` and `sync/` because the hub's tests scan those
folders, and until task 5.1 the hub's store doesn't know roles 16 and 32 or
link types 5 and 6, and turns an all-zero notebook into the default one when
it creates an item.

- `store.json`: cases 1-5, and the two rules for repeated links, in one
  store. `store` is every entry, oldest
  first. A reader opens it and must see `expect`:
  - `items`: sorted by ID. `notebook` is the notebook the item is shown in,
    or `null` for a project or file, whatever its tag 6 holds. `project`
    gives status and priority with their defaults applied, and the dates
    and finished time only when set. `file` gives the file fields.
    `unknownFields` lists tags the reader doesn't know.
  - `links`: every live link, sorted by ID.
  - `inNotebook`: the items of any role in each notebook, that notebook
    only, sorted by ID. Projects and files are in none.
  - `projectsOf`, `membersOf`, `attachmentsOf`: the "in project" and
    "attachment of" links read from each end, sorted by ID. Two links for
    one pair count once; a file with two "attachment of" links counts only
    under the note of the lower link ID.
  - `removeMembership`: removing `member` from `project` deletes every link
    in `deletes`.

  Every entry is written back byte for byte (compaction, export).
- `delete/<case>.json`: `deleteItem` on a store. The copy `copyId` holds
  `store`, its wall clock stands at `wallClock` (ms), and it deletes the
  item `deleteItem`. It must write exactly `expectWritten`, in order. Its
  version clock starts above the highest version in `store`, and each new
  version is the larger of `wallClock` (counter 0) and the last version plus
  one.
- `merge/<case>.json`: the hub's merge, in the same form and with the same
  clock rules as `sync/merge/`. `endOfDirection` true means the direction
  ends after the last batch, and the hub then runs its sweep of files with no
  live "attachment of" link; its markers are in `expect.written` too. A
  deleted note takes a file only through the file's counting link (the
  lowest live link ID), or when the file has no live link; a file swept with
  no deleted note to name is labelled "swept for" itself, and a link that
  arrives later for it brings it back while its note lives. Every
  case also writes nothing when its batches arrive a second time and the
  direction ends again (the generator checks it).

| Case | Where | Shows |
| --- | --- | --- |
| 1 | `store.json`, "Bathroom renovation" | A project with every field (status done, priority high, start and target dates, finished at), a description, a tag, and an all-zero notebook |
| 2 | `store.json`, "Garden" | A project whose tag 6 names the default notebook, as older firmware may write it: still in no notebook; status and priority absent, read as not started and medium |
| 3 | `store.json`, "Quote - tiler" | A file item (name, size, SHA-256, media type, added on; all-zero notebook) with its "attachment of" link to the note "Tile sizes" |
| 4 | `store.json`, "Order tiles" and "Tile sizes" | "In project" links: a task (in no notebook, tasks-without-notebooks D1) and a note in "Bathroom renovation"; "Garden" has no members |
| 5 | `store.json`, "Written by newer firmware" | A note with the unknown role bit 64 (roles 65) and an unknown field (tag 1792): shown as a note, both kept |
| 4 | `store.json`, "Order tiles" again | A second "in project" link for the same task and project: one membership; removing it deletes both links |
| 3 | `store.json`, "Bathroom photo" | A file with "attachment of" links to two notes: only the lower link ID counts |
| 6 | `merge/two-projects` | The device adds a task to one project, the hub adds it to another before they sync: both links kept |
| 7 | `delete/note-with-file` | `deleteItem` on a note with a file and an "in project" link: the file's link "deleted with" the file, the file "deleted with" the note, the note's link "deleted with" the note, then the note's plain marker |
| 7 | `merge/note-with-file-deleted` | That deletion reaching the hub: written as it is, nothing left to sweep |
| 7 | `merge/note-with-file-deleted-vs-later-edit` | That deletion against a later hub edit of the note: the note is kept, and the file and both links come back |
| 8 | `merge/orphan-file-after-old-firmware-delete` | Older firmware deletes the note but not its file: the hub's sweep deletes the file, "swept for" the note |
| 8 | `merge/file-after-note-deleted` | A file and its link arrive after the hub deleted the note: the link and the file are both swept "for" the note |
| 9 | `merge/file-link-deleted-note-lives` | The file's link is deleted while the note lives: at the end of the direction the file is swept "for" itself, not the live note, so the note arriving again doesn't bring it back |
| 9 | `merge/file-never-linked` | A file arrives with no link: at the end of the direction it is swept "for" itself |
| 10 | `merge/file-late-link` | After `file-never-linked`, the file's link arrives late: the file was swept "for" itself and its note lives, so it comes back |
| 11 | `merge/file-other-note-deleted` | A file with two "attachment of" links; the note of the link that doesn't count (higher ID) is deleted: that link is swept and the file stays, as on the device |

## `tasks/`

Shared cases for tasks without notebooks (`openspec/changes/tasks-without-notebooks/`,
design D1, D2, D4 and D12; `docs/pim-record-format.md`, *Which items are in a
notebook*, *Which roles combine* and *The one-time tidy*).
`sync/make_sync_fixtures.py` writes them (`write_tasks`), with the same hex
entries, summaries, copies and versions as `sync/`. The firmware's
`test/pim_store/TidyTest.cpp` reads them; the hub's shared tests will from
tasks-without-notebooks 5.2. The folder sits outside `logs/` and `sync/` so
the existing scans don't pick it up.

- `rules.json`: for each roles value (item tag 5: the 64 mixes of the six
  known bits, the unknown bit 64 alone and with a note), `inNotebook` (D1)
  and `refused`, whether a save is refused as task with note or contact (D2).
- `tidy/<case>.json`: the tidy on a store. The copy `copyId` holds `store`
  (every entry, oldest first) with its wall clock at `wallClock` (ms), and
  runs the tidy once.
  - `before`: the store as read before the tidy: `mixed`, the items with the
    task role and the note or contact role; `inNotebook`, the items in each
    notebook by D1, that notebook only, sorted by ID (trashed items don't count).
  - `expect.writes`: the number of entries the run appends, with every
    split done before the tag 6 clears. A second run appends none.
  - `expect.items` and `expect.links`: every live item and link after the
    run, sorted by ID, with every field as `[tag, hex]` in tag order (the
    stamps field, tag 65520, left out; links list their fields other than
    `from` and `to`). Every ID is worked out in the format's fixed order,
    so every writer gives the same IDs. Created and changed times are part of
    the fields: a new task has both at `wallClock`; a split item's changed
    time becomes `wallClock`; a tag 6 clear keeps it.
  - `expect.inNotebook`: as `before`, after the run.
  - `expect.restamped`: for each item that was there before and was
    written, the tags whose field stamp changed (a removed field counts).
    A tag 6 clear changes tag 6 only: it works on the stored entry and
    keeps every other field as it is (the store's project "Bathroom
    renovation" has no tag 4, and keeps none).
  - `referenceWrites`: the entries this reference appends, in order. Not
    compared byte for byte: another writer may order its writes or encode
    its fields differently. When `cutAfterEachWrite` is true, the store
    followed by the first *k* of them, for every *k* short of all, must
    give the same `expect.items` and `expect.links` when tidied (a power
    cut after write *k*, then the next open); the generator checks that.
    Another writer checks the same with its own writes, in its own order.

| Tidy case | Shows |
| --- | --- |
| `store` | The splits: a note and task with a subtask, a category, a project, a file and Joplin source fields; a task and contact; a trashed one; a private one; a note, task and project, whose note ends in no notebook; a repeating note, task and event with a changed occurrence. The tag 6 clear on tasks, a task and event and a project. Items left alone: a task already in no notebook, a note, an event, a file, an item with only an unknown role and one with no roles |
| `remix` | A split item that older firmware gave the task role again with a new due date, and whose task it saved with the default notebook: the existing task gets the due date, no second task |
| `marker` | The first worked-out task ID holds a deletion marker and the next a note: both are taken, and the task is written at the third |
| `reuse` | The first worked-out task ID holds a task with its own repeat and due date, and the note and task has a repeat but no due date or event: the task is reused, takes X's task fields (no due date) and keeps its own repeat |

- **A large store, not committed.** `python3 -I
  test/pim_fixtures/sync/make_sync_fixtures.py --card DIR` writes only
  `DIR/CrossPDA/records-1.log` (about 290 KB, generation 1, copy
  `1122334455667788`): 2,000 tasks in ten notebooks (every third with a due
  date) and 20 note and task items; the reference tidy writes 2,060 entries
  (20 splits of 3 writes each, and 2,000 tag 6 clears). It is for the
  emulator and the owner's timing of the first open (task 3.5). To try it on
  a card: back up the card's own store, rename the card's `/CrossPDA` to
  `/CrossPDA.mine`, copy `DIR/CrossPDA` to the card, and after the test
  delete it and rename `/CrossPDA.mine` back. **Never sync this store with
  your real hub:** every copy of it has the same fixture copy ID.

## `sync/transcripts/`

Device sync sessions recorded by `test/pim_sync/SessionTest.cpp` (hub-sync
task 6.1): the C++ device session against a fake hub. Each file holds both
cards before the session (every file, as hex), the fake hub's kept state
(`hubKeep`: its knowledge vector, the device's copy ID, the highest version
seen from it, whether the first session is done), both clocks, and every
message in order. The fake hub writes received records with the device's
rule (newest wins, no merging), which equals the hub's merge only because no
transcript changes the same record on both sides. Task 8.3 replays them in
Kotlin (`hub/shared/src/jvmTest/.../sync/TranscriptReplayTest.kt`): the
Kotlin fake device must send the same bytes, and the real Kotlin hub must
accept the device's messages (its own replies differ from the fake's where the
real hub does more, for example Inbox adoption).

| Transcript | Case |
| --- | --- |
| `first-session` | Both copies hold new records; both directions, then Done |
| `id-list` | First session after the hub removed a deletion marker: three IdList chunks, a record dropped |
| `looks-copied` | The device's own vector entry went backwards: the hub's Abort 4 |
| `clock-ahead` | The hub's records are two days ahead: the device's Abort 9, nothing written |

The test fails when a transcript differs; after a deliberate change, rewrite
them with `PIM_SYNC_WRITE_TRANSCRIPTS=1 build/test/pim_sync/PimSyncTest` and
review the diff.

## `sync-file/`

Sync files (`docs/pim-record-format.md`, *Sync file*) for hub-sync task 4.6;
each side reads the other's:

- `hub-written.log`: written by the Kotlin store: two pairings, one removed
  again, and a knowledge vector. Read by the Kotlin
  `hub/shared/src/jvmTest/.../SyncFileTest.kt` and the C++
  `SyncPeers.SharedSyncFileFixtures` (`test/pim_store/SyncTest.cpp`). The
  Kotlin test fails if the writer's bytes change; rewrite it with `PIM_FIXTURES_REGENERATE=1 ./gradlew :shared:jvmTest` in `hub/`.
- `device-written.log`: written by the C++ `SyncPeers` (same test): a pairing
  with every field, a second one removed again, and a vector. Read by
  `SyncFileTest.cppWrittenSyncFileReads`. The C++ test fails if the writer's
  bytes change; rewrite it with `PIM_FIXTURES_REGENERATE=1
  build/test/pim_store/PimStoreTest --gtest_filter=SyncPeers.*`.

## `backup/device-basic.log`

The firmware's backup of `logs/basic.log` (`Backup.SharedDeviceBackupFixture`
in `test/pim_store/BackupTest.cpp`, which fails if the bytes change). The
desktop restores it in both modes (`RestoreTest.kt`). Rewrite it with
`PIM_FIXTURES_REGENERATE=1 build/test/pim_store/PimStoreTest
--gtest_filter=Backup.*`.

The desktop's backup of the same store at the same time is byte for byte the
same file (`BackupTest.aDesktopBackupMatchesTheDevicesBytes` in
`hub/shared/src/jvmTest/.../store/BackupTest.kt`).

## `backup/hub-written.log`

The desktop's backup of `logs/basic.log` after it took a copy ID of its own
(so the device's restore bases the bodies on another copy's) and made three edits:
the task "Order gravel" renamed "Order more gravel", the note "Fence posts"
deleted, and a note "Written on the desktop" (text "Hub text") added
(`BackupTest.theSharedHubBackupFixture`, which fails if the bytes change).
The firmware restores it in both modes (`Backup.SharedHubBackupFixture` in
`test/pim_store/BackupTest.cpp`). Rewrite it with
`PIM_FIXTURES_REGENERATE=1 ./gradlew --no-daemon --rerun-tasks :shared:jvmTest
--tests '*store.BackupTest*'` in `hub/`.

## `pin/`

The organiser PIN in its stored form (area 13 tag 1: iterations u32 LE, 16
salt bytes, 32 hash bytes; PBKDF2-HMAC-SHA256, 10,000 iterations, salt 1-16).

- `device-pin.bin`: "2580" as the firmware's `saveTyping` writes it
  (`PimPin.SharedPinFixtures` in `test/pim_ui/PimPinTest.cpp`, which fails if
  the bytes change). The hub's `PinTest.pinsCrossReadWithTheDevice` checks it.
- `hub-pin.bin`: "1357" as the hub makes it (same Kotlin test, which fails if
  the bytes change); the same C++ test checks it.

Neither test creates a missing file. Rewrite them with
`PIM_FIXTURES_REGENERATE=1 build/test/pim_ui/PimUiTest
--gtest_filter=PimPin.SharedPinFixtures` and
`PIM_FIXTURES_REGENERATE=1 ./gradlew :shared:jvmTest` in `hub/`.

## `markdown/`

`cases.json` holds note bodies and how the device's Markdown parser
(`lib/PimUi/include/PimMarkdown.h`) splits them: one block per line, with
its kind, its styled runs and, where given, its level, checkbox state and
number. `test/pim_ui/PimMarkdownTest.cpp` (`SharedFixtures`) and the hub's
`NoteMarkdownTest` (the Notes View, hub-desktop-redesign D9) both check it,
so the desktop renders a note as the device does. Add a case here when either
parser changes.

## `firmware/`

Firmware images for the hub's image checks (`openspec/changes/hub-firmware-update`,
design D3): small synthetic ESP32-S3 app images (valid, truncated, another
board's tag, no version tag, no tags) and a GitHub releases API answer
(`releases.json`). The hub's `FirmwareImageTest` and `FirmwareSourcesTest`
check them. `make_firmware_fixtures.py` writes them all: run
`python3 -I test/pim_fixtures/firmware/make_firmware_fixtures.py`.
