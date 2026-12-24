# Tasks: hub-sync

Milestone 1 (owner, 2026-12-24): groups 1-11. Later milestones: groups 12-14,
planned in detail when they start. Device-only checks are marked **(device)**;
the emulator has no networking, so device-side sync is otherwise tested by PC
host tests (design D14). Every device task records the `x4pro` flash size
against design's per-task budget (35 KB in all) and the default build size.

## 1. Spike and shared contract

- [ ] 1.1 **(device)** Spike (throwaway branch): `TLS-ECDHE-PSK-WITH-AES-128-CBC-SHA256` from `NetworkClientSecure::setPreSharedKey()` to a BouncyCastle server on a PC, measuring internal heap, handshake time and flash; record in HANDOVER and confirm design D9 or switch to its fallback before group 7
- [x] 1.2 Write `docs/pim-sync-protocol.md`: framing, message types and byte layouts (Hello with time and synced areas, batches, Ack, Keepalive, Done, ID list), session steps, stored monotonic knowledge vectors and the prefix rule (a received version at or below the held one is ignored, the vector still raised), timeouts, protocol version, pairing, pairing ID, discovery HMAC (design D3, D4, D8-D11, D17); verify by review against the `pim-sync` spec and design
- [x] 1.3 Add field stamps (tag 65520; the exact encoding is reviewed with the owner here before any code), settings area 13, the sync file layout (`sync-peers-<N>.log`: pairing ID, key, peer copy ID, vector, address; length and CRC per entry; rewrite as a new numbered generation), the new restore behaviour and the copied-store limitation to `docs/pim-record-format.md` (design D5, D11, D13, D15, D16); verify by review with the owner, and that `openspec validate hub-sync` passes
- [x] 1.4 Write the shared fixtures in `test/pim_fixtures/sync/`: `export/` (stores, a vector, the exact records to send), `merge/` (record pairs with and without stamps: one-side change, different fields, same field, concurrent edits where the lower version carries a newer field, equal stamps with different values (higher origin wins), body conflict, consecutive own edits, deletion vs unchanged, deletion vs later edit bringing back its links and changed occurrences, role removal, unknown fields, link to a deleted item, private item and its conflict note keeping the flag, stale stamps) and `pairing.json` (keys, nonces, commitment, code, pairing key, discovery HMAC) from a reference script checked against Python `cryptography`; document them in `test/pim_fixtures/README.md`; verify by hand review of every case against design D5-D8

## 2. Device store changes (C++, `lib/PimStore`)

- [ ] 2.1 Read and write field stamps on items and settings records: stamp changed fields on every save (one stored-record read), keep received stamps, treat stale or absent stamps as design D5 says; `deleteItem` writes labelled markers (tag 65521 with the deleted record's last fields) for the links and changed occurrences it deletes (design D8); verify host tests and new stamp fixtures in `test/pim_fixtures/logs`
- [ ] 2.2 Settings area 13 for the PIN with the area 7 fallback, moving an existing area 7 PIN into area 13 at open, and the hide-again rule on a changed PIN (design D13); verify host tests
- [ ] 2.3 Measure the save path and size: time per save with stamps on the PC and record the `x4pro` flash change; verify the default build is unchanged and `x4pro` within the stamps budget
- [ ] 2.4 Export records newer than a knowledge vector (IDs collected first, records streamed by ID); verify the shared `export` fixtures pass in C++
- [ ] 2.5 Apply received entries keeping origin, version and stamps; ignore versions at or below the held one; move the version clock above every received version (`VersionClock::observe`) before writing; raise the vector; refuse a batch holding an entry more than 24 h ahead of trusted time (Abort "clock ahead", nothing written); one card sync and one time-index rebuild per batch; verify host tests (relayed records, equal version no-op, clock-ahead refusal, 1,000-item batch)
- [ ] 2.6 Sync file (`/CrossPDA/sync-peers-<N>.log` with pairing IDs and keys, CRC per entry, rewrite past 16 KB as a new numbered generation, a cut rewrite leaves the old file in use) and the marker rule in compaction (at least one pairing, every vector covers it, 30 days), and dropping records on an ID list (design D8); verify host tests with no pairings, two pairings one behind, and an ID list
- [ ] 2.7 "Reset sync identity": a new copy ID through compaction and all pairings dropped (design D16); verify host tests that records keep their origins and the store reopens with the new ID
- [ ] 2.8 Restore from backup and Restore latest, streamed, replacing the byte-copy restore, sync and compaction held (design D15); update `BackupTest`; verify host tests for both modes, old backups, and that the copy ID stays

## 3. Hub project setup

- [ ] 3.1 Create `hub/` (Gradle wrapper, `shared` Kotlin Multiplatform module, `desktop` Compose module, JDK 17 toolchain) with a placeholder window; verify `./gradlew :shared:jvmTest :desktop:run` works on Windows and Linux
- [ ] 3.2 Add a `hub` job to `.github/workflows/ci.yml`; verify on a pushed branch that it runs and passes
- [ ] 3.3 Add `hub/README.md` (build, run, test, where data and keys are kept) and a HANDOVER section; verify by following it from a clean clone

## 4. Kotlin store

- [ ] 4.1 Record codec: entry header, fields, CRC32, unknown fields and flags kept, damage rules; verify unit tests for every rule in the format's "Entry layout" and "Field layout"
- [ ] 4.2 Typed records with role-range removal and field stamps (write on save, keep on receive, stale detection); verify every `test/pim_fixtures/logs/*.json`, the stamp fixtures, and byte-for-byte round trips
- [ ] 4.3 Log files, index, hybrid clock, the clock-ahead refusal, append, compaction, torn tail, newer format, settings areas 1 and 13; verify the `torn-tail` and `newer-format` fixtures and a compaction test
- [ ] 4.4 RRULE subset and occurrence expansion; verify every case in `test/pim_fixtures/rrule/cases.json`
- [ ] 4.5 Store API for the screens (lists by role and notebook, links both ways, trash, search, private filter); verify unit tests mirroring the firmware's `PimStoreTest` cases
- [ ] 4.6 Sync file in the desktop store folder (same layout as the device) and restore in both modes (design D11, D15); verify the C++ and Kotlin readers read each other's sync files, and that a device backup restores on the desktop in both modes

## 5. Sync engine (hub)

- [ ] 5.1 Stored monotonic knowledge vectors, export in ascending version order per origin, applying received entries (at or below the held version ignored), settings-area filtering and resending a newly synced area; verify the shared `export` fixtures in Kotlin and unit tests including relayed records
- [ ] 5.2 Merge on arrival with field stamps, conflict notes (fixed notebook ID, deterministic note ID, private flag copied), deletions bringing back the records whose markers are labelled with the kept item, orphan sweep with "swept for" labels (design D6-D8); verify every `merge` fixture and an idempotence test (the same record merged twice)
- [ ] 5.3 Hub session state machine (Hello checks, receive and merge per record, Ack, send, Keepalive, Done, ID list, timeouts, protocol version refusal) and a lock allowing one session, with UI edits queued; verify in-memory tests with a Kotlin fake device, a second device told busy, and interruptions at every message boundary including between receiving a record and writing its merge
- [ ] 5.4 Marker removal and the ID list for a copy offline past removal (design D8); verify unit tests with two pairings, one behind past the marker age
- [ ] 5.5 Pairing-ID handling and copied stores: a changed copy ID in an authenticated Hello resets that peer's vector (design D10); a peer that went backwards for its own copy ID, or sent a record with a held origin and version but different bytes, is refused (design D16); verify tests where the device resets its sync identity and the next sync ends equal without duplicates, and where a cloned store is refused

## 6. Device sync library (C++, `lib/PimSync`)

- [ ] 6.1 Framing and the device session state machine over a `SyncTransport` interface (Hello, send batches, receive batches, Done, ID list, timeouts, cancel at a batch boundary), no Arduino calls; verify host tests with in-memory pipes and write the session transcripts to `test/pim_fixtures/sync/transcripts/`
- [ ] 6.2 Pairing maths (X25519, commitment, code, HMAC confirm, HKDF key) and the discovery HMAC; verify host tests against `pairing.json`
- [ ] 6.3 Refusals and interruptions: an unpaired or wrongly keyed hub is refused before any record is sent; a session cut at every message boundary resumes without duplicates or losses; verify host tests

## 7. Device sync job and screen

- [ ] 7.1 `SyncJob` worker (20 KB stack, pinned like `NewsFetch`): guards (battery, internal heap, radio owners, stops a News refresh), Wi-Fi join, remembered address then broadcast discovery, TLS-PSK with the restricted suite, pairing ID and key from the sync file, clock from Hello; verify host tests of guards and discovery parsing, the default build unchanged, and the `x4pro` size against the job budget
- [ ] 7.2 `SyncScreen`: paired desktops, Sync, Pair with the code and confirm, typed address, progress, result (sent, received, conflicts, restored, clock warning, "looks copied" refusal), cancel, remove pairing, Reset sync identity; blocks other screens and holds compaction and backups while running; enables the Launcher Sync entry and the Sync button action; strings added through the translation workflow (gated as organiser labels); verify in the emulator up to the network step and record the flash size
- [ ] 7.3 Device restore screen offering Restore from backup and Restore latest with their explanations; verify in the emulator with a sample backup (both modes) and restore the card afterwards

## 8. Hub network side

- [ ] 8.1 TCP listener, UDP discovery responder (per-pairing HMAC answers) and BouncyCastle TLS-PSK with the same suite; verify a localhost test with a Kotlin TLS client
- [ ] 8.2 Pairing on the hub (commitment, code, confirm, HMAC, pairing ID and key stored) and refusing unpaired copies; verify unit tests against `pairing.json` and a refused-unpaired test
- [ ] 8.3 Kotlin fake hub and fake device replaying the C++ transcripts; verify both pass for every transcript
- [ ] 8.4 End-to-end PC test: the C++ device session (host build, plain TCP test mode) against the Kotlin hub over localhost for the merge fixtures' stores, including a cut session; verify both stores end equal and the counts match

## 9. Desktop app screens

- [ ] 9.1 App shell: sidebar, list and editor panes, store from the app data folder, first-run firewall explanation; verify the app opens the `basic` fixture store
- [ ] 9.2 Notes and Tasks: notebook tree, tags, Markdown text editing keeping attachment placeholders and unknown Markdown, task fields, subtasks; verify UI tests and the store's round-trip check on edited records
- [ ] 9.3 Calendar (Month and Day lists, repeats, changed and deleted occurrences) and Contacts; verify UI tests with the `repeats` fixture
- [ ] 9.4 Details panel and Link actions as on the device; verify the hub-app scenario "Note becomes a scheduled task" by syncing with the fake device
- [ ] 9.5 Private items behind the PIN, PIN set and changed on the desktop (area 13), hidden again when a sync brings a new PIN; verify unit tests with the device's PIN bytes and a UI test
- [ ] 9.6 Sync page: paired devices, pairing flow with the code, last result, remove pairing, "sync running" state holding edits; verify UI tests with the fake device

## 10. Backup and restore (desktop)

- [ ] 10.1 Backup to one file in the device's backup format; Restore from backup and Restore latest with confirmation and the "will sync to paired copies" note; verify a desktop backup passes the C++ backup reader, and each restore mode followed by a sync with the fake device gives the spec's results

## 11. Milestone 1 integration

- [ ] 11.1 Package the desktop app for Windows (MSI) and Linux from Gradle, unsigned; verify install and first run on a clean Windows machine
- [ ] 11.2 **(device)** Pair and sync on Wi-Fi: first full sync of the sample data, one edit each way, field changes on both sides, a body conflict, a deletion kept by a later edit, a PIN change on the desktop, Wi-Fi off mid-sync then synced again; record heap high water marks, times and flash in HANDOVER; verify the `pim-sync` scenarios on the device
- [ ] 11.3 **(device)** Owner check: install the desktop app, pair the X4 Pro, sync, edit on both, back up and use both restore modes; record results in HANDOVER and SESSIONS

## 12. Later: plugin host (`hub-plugins`)

- [ ] 12.1 Design and plan the plugin host, the one-owner rule and external-ID records when the milestone starts; verify `openspec validate hub-sync` after adding the tasks

## 13. Later: Share to CrossPDA

- [ ] 13.1 Design and plan drag and drop, paste and the capture mailbox when the milestone starts; verify `openspec validate hub-sync` after adding the tasks

## 14. Later: weather from the hub

- [ ] 14.1 Design and plan delivering the forecast on sync (the "Hub" and "Both" weather sources) when the milestone starts; verify `openspec validate hub-sync` after adding the tasks
