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
and Kotlin code. `pairing.json` comes from `sync/make_pairing.py`, which
computes everything twice, with a pure-Python X25519, HMAC and HKDF and with
the `cryptography` package, and stops if they differ. After changing a case
or the protocol, run both with `python3 -I` and review the diff:

```
python3 -I test/pim_fixtures/sync/make_sync_fixtures.py
python3 -I test/pim_fixtures/sync/make_pairing.py
```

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
