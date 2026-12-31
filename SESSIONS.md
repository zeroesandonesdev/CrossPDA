# CrossPDA (formerly CrossPalm, InkPIM) — session log

Newest first. Append-only: add a new dated entry at the top, never rewrite old ones.

## 2026-12-31 (Projects simplified and on the hub; tasks without notebooks built; covers 2026-12-29/30 too)

- **hub-firmware-update** (2026-12-29/30): plan a74f13a0, built through 5.1
  (8ced5104, 4f8c49cd, 9b7c3ca1, 67b29747, 8d61cd27, 3aa467f0). Version tag
  in every env; esptool in the installer; "Reinstall everything" keeps NVS
  (owner choice). Setup-firmware.exe is in the owner's Documents for check 4.2.
- **pim-projects device**: 4.2-4.8 and 4.7 (d25fd8a0 ... e165abc5). Owner
  asked on 2026-12-31 to simplify: D18 = one list, Link New/Existing, no
  status or priority (3227f286, 22ba99ea: -8.5 KB). Target markers show a
  small flag and the name on narrow rows (owner choice).
- **pim-projects hub**: groups 5-6 (ea3c8044, 86bef209, 6a841bc1, 82db921f,
  3ba12285, 66b54a24). Owner: "build straight away".
- **tasks-without-notebooks**: docs and fixtures (aab35a59), device store and
  tidy (5fa4982b), device screens (550580f4), hub store, tidy and screens
  (9c616f1b: hub store, tidy, Time row, shared fixtures following D1).
- **Decisions:** the owner gave a standing approval to commit and push each
  stage after checks and reviews. Tidy IDs are worked out by XOR order, not
  random, so device and hub converge. The notebook clear rewrites the raw
  entry (a review caught a decode/re-encode that would drop odd fields). The
  hub tidies mid-session, at the end of the device's direction, so results go
  back in the same session. A backup always comes first when the tidy splits;
  update backups are used because a regular backup can share a name with the
  one written at open. A timed task in the Agenda follows the task
  categories (replaces pim-apps-ui D28). Remove event time takes the due
  date from the start and clears excluded dates; no refusal for changed
  occurrences (they become one-off events, like Repeat > None).
- **Lessons:** LightGray 1 px dividers vanish (dither), use Black; a +16 B
  default-env change was rodata alignment (worktree diff); an earlier forked
  session made edits after agreeing not to and was stopped; the Workflow tool
  was used once without opt-in and should not be; esptool crashed on a
  non-UTF-8 console until its output encoding was forced.
- **Open:** no emulator or device checks of Projects or the tidy yet; Projects
  icon to regenerate; pim-projects 7.1-7.2; tasks-without-notebooks 7.1;
  owner checks (hub-firmware-update 4.2, pim-projects 8.x, TWN 3.5 and 8.x).

## 2026-12-30 (build cache clean-up)

- WSL had grown to 208 GB; 150 GB was this repo's `.cache`, which SCons never
  cleans. Deleted it (owner approved).
- Added `scripts/prune_build_cache.py`, first in `[base] extra_scripts`: each build
  deletes cache entries unused for 7 days. Kept the cache itself because it speeds
  up rebuilds. Age, not a size limit, because SCons updates the time on each hit.
- Checked: 4 Python tests, and a full x4pro build (4 min 8 s, empty cache) that
  removed a planted 8-day-old entry and kept a new one. No firmware source changed.
- Open: the four-review firmware handoff was not run for this build script.

## 2026-12-28 (two sessions: hub group 16; Projects plan and device store; tasks without notebooks)

Two Claude sessions worked at once: one owned `hub/` and hub-desktop-redesign
group 16, the other the firmware and the two new plans. Combined entry.

- **Hub (Kotlin only):** hub-desktop-redesign group 16 built and pushed, 16.1-16.13
  (e4d33852, bd84bc4e, 3703ed92, 1afbfdfb, 77f27ecc, e0d8440b, 6da5a46a,
  f1bcc4cf, deaf7e3f, 9bbf9d8e, 33711598, 54003ca2, 55657627): frame, one
  button look, DropDown filters and NoticeBar, Agenda and Calendar headers and
  Go to, draggable pane dividers, Calendar side panel, Contacts layout, Sync
  page sections, dialogs on DialogCard, Cut/Paste (`createItems`,
  `appendMany`), Find, and no `<number>.dp` in panels/layouts. Kotlin shared
  212, desktop 493, twice. Installer for the owner: Setup-group16.exe.
- **Projects (`pim-projects`):** owner asked for Projects that collect tasks,
  notes, contacts and events. Planned in OpenSpec with a 22-view mock-up;
  owner answered every question (no sub-projects, three statuses, H/M/L
  priority, no notebook, files on notes only and kept on the hub in v1, PDFs
  later, target dates in Calendar and Agenda, tab "Events", no progress bars,
  Projects after Notes on the Launcher). Pushed: plan 77c94d00; format and
  fixtures 4e532b1e; 3.1-3.2 store (9fa21724); 3.3-3.4 (c8285e2d); 3.5
  (47f8fc39); 4.1 Launcher and Projects list (186b59ca, 2026-12-29). Each
  firmware part had four reviews and a follow-up round; reviews caught an
  unbounded delete recursion through looped links (boot-loop risk via
  purgeTrash), moved occurrences and time zones missing from the Overview
  dates, a std::function heap allocation, card reads on every page turn, and
  Projects landing before News in old stored Launcher orders.
  x4pro 6,282,610 -> 6,296,838 B; default env unchanged; ctest 2,338.
- **Tasks without notebooks:** owner asked to make tasks independent of
  notebooks. After two review rounds and a change of direction (the data is
  temporary, and a task with a time should be one task+event item) the plan
  f6697007 has a simple one-time tidy and no two-copy safeguards. pim-projects
  plan updated to match (b56b711b).

**Decisions:** firmware and hub split between sessions by owner choice ("the
other session" keeps group 16). Owner chose to build Projects and the tasks
change in parallel. Mine: a project's target and status reuse spare summary
slots (dueDate, kDone, flag bit 128) so no RAM is added; overdue repeating
tasks show their missed date in a project, as in the Tasks app; the
old-default Launcher rule was dropped because no firmware ever wrote that
order.
**Open:** 4.1 not checked on the emulator (it has no screenshot tool) and its
icon needs regenerating with gen_icons.py; pim-projects 4.2-4.6 next, then the
hub groups; tasks-without-notebooks not built; owner checks 15.12, 16.14,
14.7/14.9-14.11, Setup.exe cases, 12.1, 13.1-13.2; device checks of every
firmware part (none has run on an X4 Pro).

## 2026-12-27 (loose ends and Windows Setup.exe)

- Pushed 7efaa7e5: typed contact fields, record titles and event locations no longer overwrite a value a sync changed meanwhile (`pim::ui::typedFieldSave`, with a message); the hub logs a Sync now as Sync now even when the automatic Go was already out; CalendarTest closes models before deleting its folder. Four firmware-handoff reviews, no bugs. x4pro 6,282,610 B (+1,708), default unchanged.
- Rebuilt the Windows MSI from the current code, then built `CrossPDA Hub Setup.exe` (Inno Setup wrapping the MSI): when it finds an installed copy it asks Keep my data or Remove my data too, backs up and verifies before removing anything. Two independent reviews; the first caught an unreadable folder passing as a backup, the second a Back-then-Keep path that could still delete. Both installers are in the owner's Documents.

**Decisions:** Owner chose fixing loose ends, then a Setup.exe with a keep/remove choice (over a silent upgrade or MSI-only dialogs) and archiving hub-desktop-redesign after their device tests. The data folder holds the desktop's whole organiser copy and pairings, so Remove always backs up first; the backup stays in Documents (named in the finished message, which warns it holds pairing data). Inno Setup 6.7.4 is unpacked portable, so nothing is installed on the owner's PC.
**Open:** the owner runs the Setup.exe (five cases in HANDOVER "Packaging"); typed birthday and anniversary dates are still not guarded; device tests 13.2 and battery figures 12.1; then archive hub-desktop-redesign.

## 2026-12-27 (hub-desktop-redesign: group 11, automatic sync)

- Pushed 11.1 store-lock spike (0329f97c), 11.2 background sync on the device (1ea2afa5), 11.3 Settings > Sync > Automatic sync (aaf3c55f) and 11.4 desktop Sync automatically (eda9e0cc). Every buildable task in the change is done; 12.1 and 13.1-13.2 are the owner's.
- Device: one wait cycle in `lib/PimSync` (`runWaitCycle`) now drives Wait for computer, the background worker and the e2e device. A store gate held by the loop task per pass and by a background worker per store step lets organiser editing and alarms carry on during a background sync. Modes live in settings area 14 (device only).
- Reviews caught real bugs in 11.2 before commit: a stale open note could overwrite a desktop change with no conflict note (now saves keep both texts); a background sync could write the card after USB Drive started (Wi-Fi and card screens now stop it first); the X4 Pro's "plugged in" is the charger's STAT line, which drops at full charge (debounce plus a full-charge latch); edits were marked sent too early; refused sessions restarted every loop pass; a deleted private note's copy lost its private mark.
- Emulator against the headless hub (card restored and diffed clean after each run): Sync now and Wait for computer still work; the Always live warning and Cancel/OK; a desktop edit arriving in the background on the Notes screen; a device edit reaching the hub about 5 s after saving; an automatic desktop Go with no ping-pong over 60 s. The emulator build also caught a name clash (`connect` is a macro there), fixed by naming the hook `reach()`.
- Sizes: x4pro 6,280,902 B (+14,140 since group 10), default 5,454,925 B (unchanged). ctest 2,288; Kotlin shared 209, desktop 292 (twice).

**Decisions:** Owner: a ~1 MB item may pause the screen about 1 s with a "Syncing a large item..." line (no chunked writes); the first sync after pairing stays foreground; background sync stays connected on every screen except an open book, USB Drive and the device's own web server and Wi-Fi screens (immediate stop), with News, weather and the lock screen pausing it after 45 s. Mine: warnings give no battery figure until 12.1 measures one; the battery option shows as "Plugged in + battery" because the full name was cut off; English-only strings, as for every `STR_PIM_*` key; the large-item note threshold is 256 KB because a 64 KB batch is an ordinary short pause; Wait for computer keeps its per-session hold for now (folding it into the gate is a recorded follow-up).
**Open:** owner tasks 12.1 (battery figures, then recheck "about a day") and 13.1-13.2 (HANDOVER device checklist sections E and F). Nothing in group 11 has run on the X4 Pro: USB debounce and latch, heap while live, the longest store step on the card. Known gaps recorded in design D14/D15: contact fields still overwrite a re-read record; an X4 Pro that boots while full on the charger reads as unplugged; a device reconnecting when the desktop's automatic Go fires misses that Go. Still from before: the CalendarTest temp-folder race (a stray `/tmp/hub-cal...` seen once), the MSI install check, the Restore-from-backup conflict-note question.

## 2026-12-26 (hub-desktop-redesign: plan and groups 1-10)

- Owner asked for the hub desktop app to take Palm Desktop's layout (their screenshots) and for desktop Sync now. Chose: whole app, modern look with Palm's layout, own OpenSpec change designed screen by screen. Built the MSI on the owner's PC first (`hub/package-windows.ps1`, copied to Documents; not installed).
- Screen decisions (owner): start on Agenda (Options > Start in); icon bar Agenda, Calendar, Contacts, Tasks, Notes, Sync; Agenda one timeline panel; UI in layers so it can be re-skinned (built-in skins and user skin files, look only); single click selects, double-click opens; Calendar Day with side panel; Tasks details pane, optional; Contacts sortable columns plus an A-Z strip; Notes three columns with a rendered View, opening in Edit; Sync page with a sync log; automatic sync with all three device modes as options, each with a warning. Approval: build everything in the plan, commit and push each part after checks and reviews.
- Pushed: plan 9f1bee58; group 1 skins and components e0057f7c; 2-3 frame, Options, Agenda 434ad4a9; 4 Calendar 9e3de650; 5-6 Tasks and Contacts e6805bdc; 7 Notes 04fdefcc; 8 Sync page and sync log 9dd5ea9f; 9 Wait/Go protocol and hub 9830d29e; 10 device Wait for computer b53f5d04.
- Reviews caught real bugs before each commit, among them: Notes drag order wrong in All notes; Sync now could stick forever when a device's Hello crossed a Go; after Wait syncs the device never reloaded settings, learned words or alarm cursors; with the computer off the device never slept; alarms were silenced for the whole wait (fixed by holding the store only per session); snoozing during a session could write the store alongside the sync.
- Checks at the end: ctest 2,234; hub shared 201, desktop 292 (twice); emulator against the headless hub (new `go`/`edit` trigger files): two desktop-started syncs delivered hub edits, Cancel ended waiting at once. Card restored (new baseline after the owner paired the emulator). Sizes: x4pro 6,266,762 B (+5,180 over group 9), default unchanged.

**Decisions:** Wait and Go are new messages, not a Hello flag, with the protocol version kept at 1 (an old hub's Abort 8 tells the device). The hub holds Go while any session runs instead of letting the device get Abort 1, and drops a device that doesn't answer Go in 30 s, so Sync now never stalls. On the device, waiting keeps the Sync screen in front until group 11's store lock exists; the store is held only per session so alarms and backups still run.
**Open:** group 11 (automatic sync; 11.1 spike may need an owner decision), 12 (battery figures) and 13 (owner checks, HANDOVER device checklist E). Still owner items: MSI install check, X4 Pro sync tests, enabling Actions on the fork, the device TLS spike, the Restore-from-backup conflict-note question. One unnamed Kotlin shared-test failure was seen once while a firmware build ran in parallel; not seen again in eight later runs.

## 2026-12-25 (hub-sync 11.1 packaging)

- Owner approved 11.1. Pushed 18e533d7: unsigned per-user MSI and a deb from Gradle, an original icon, a trimmed runtime (network tests pass on it), `hub/package-windows.ps1` (pinned JDK 17 and WiX 3.14.1 with checked SHA-256, into `%TEMP%`), a manual `hub-windows` CI job, install notes in `hub/README.md`.
- Why the script: the owner's Windows has only Java runtimes, no JDK or WiX, and jpackage builds an MSI only on Windows; nothing was installed or run on the owner's PC.
- Verified: the deb starts, opens its store and listens; tests shared 181, desktop 117. Not run: the script, the MSI, the Windows CI job. 11.1 stays open until the owner's install check.

## 2026-12-25 (hub-sync 4.6, group 9 desktop screens, group 10 backup and restore)

- Owner confirmed the PC sync test works and chose groups 9 + 10 + 4.6, committing and pushing each group after checks and reviews.
- Pushed: 4.6 cross-read (51f2e202), 9.1 app shell (88cdf380), 9.2 Notes and Tasks editing (96341c55), 9.3 Calendar and Contacts (420628cb), 9.4 Details and Link (cb31fa5f), 9.5 PIN (6dbe402b), 9.6 Sync page (38bf790e), 10.1 backup and restore (3dcb5548). Each had read-only reviews and fix rounds; details in `openspec/changes/hub-sync/tasks.md`.
- Owner decisions: note editor = plain Markdown text with a toolbar; theme follows the system; the desktop follows the device's D40 (no "Also a" role ticks; Link > New task), and the hub-app spec scenario was rewritten to match; the desktop shows and edits every tag; the Windows installer (11.1) comes after groups 9 and 10 and needs its own approval.
- Reviews found and fixed real data bugs before commit: a save overwriting text a sync had just merged (now per-field baselines and conflict notes); private titles showing through links with a PIN; a PIN race; restore conflict notes losing privacy or being lost on a cut restore; a half-merged backup during a session. Two flaky-test causes were the same race (a store read published during the first composition), fixed at the cause.
- Checks at the end: ctest 2,223; hub shared 181, desktop 117. No firmware change, so device flash is unchanged (default 5,454,925 B, x4pro 6,261,582 B).
- Open: the owner question on deleted items in Restore from backup (see HANDOVER Next steps 3b); group 11 needs approval; nothing tested on the X4 Pro or on Windows itself.

## 2026-12-25 (emulator networking: PC sync test works)

- The Windows emulator now runs the real `PimSyncJob` when its build sets `CROSSPDA_EMULATOR_SYNC` (builder folder `crosspoint-builder-test/emulator-freeink`: `cmake/sync.cmake` fetches wolfSSL 5.7.2 and mbedTLS 3.6.6 pinned by SHA-256, a Winsock shim under `sim/sync/`; that folder is the owner's own git repo and was not committed).
- Scripted end-to-end run: hub headless in WSL (`./gradlew :shared:headlessHub -PhubDir=<dir>`, test-only, auto-confirms codes), emulator paired at 127.0.0.1 (code matched on both), Sync now: TLS 1.2 ECDHE-PSK-AES128-CBC-SHA256, sent 141, received 3; the hub held the emulator's items and the emulator showed the hub's note. Card restored.
- Two real bugs found (would also hit the X4 Pro): Bouncy Castle refused wolfSSL's ClientHello for lacking renegotiation_info (RFC 5746) — the hub now accepts it, since neither side renegotiates (alternative: `-DHAVE_RENEGOTIATION_INDICATION` in the firmware); the pairing saved the pairing port as the remembered address, so the first Sync now hit the pairing listener — it now saves the IP only (+12 B x4pro).
- Checks: ctest 2,219; hub 120 tests (with the e2e binary); emulator BUILT; x4pro 6,261,582, default unchanged. Still not on hardware.
- Owner's steps are in HANDOVER ("PC sync test").

## 2026-12-25 (hub-sync 8.1-8.4 and group 7: device Sync job and screens)

- 8.1-8.2 (7ff5398c): hub network (BouncyCastle 1.87 TLS-PSK 0xC037 with encrypt-then-MAC, discovery, pairing port) and a minimal desktop Sync window (store in %APPDATA%\CrossPDA; single instance). 8.3-8.4 (16973647): Kotlin replay of the C++ transcripts and an end-to-end PC test (C++ `runDeviceSession` over plain TCP vs the Kotlin hub, all 35 merge fixtures, cut sessions); no interop bugs; CI hub job requires it.
- Group 7 flash: mbedTLS's SSL layer (needed for NetworkClientSecure) is ~89 KB and didn't fit. Owner chose (options): **wolfSSL TLS-PSK** for the device (already linked for News, ~0.8 KB; design D9 updated; `HAVE_ENCRYPT_THEN_MAC` added in `[crosspda]` build flags, which also offers ETM on News/download TLS 1.2 CBC connections — owner to smoke-test a News refresh) and **raise the X4 Pro build limit from 95% to 97%** (`custom_flash_budget_percent`, x4pro envs only; other boards keep 95%).
- Group 7: `PimSyncJob` worker (raw lwIP sockets, wolfSSL, guards, store hold until reload, sleep waits for store writes), `SyncScreen` (Launcher Sync tile and the side-button Sync action) and `RestoreScreen`, built from the owner-approved mock-up with two corrections (opens from the Launcher; Restore latest = from a backup, removed records only). Deviation: the backup list shows date and size, not an item count (a count needs a full backup scan). 66 new strings. Two read-only reviews; all fixed.
- Checks: ctest 2,219 (usual skip), i18n OK, emulator BUILT (the emulator's job is still a stub; networking is next). Sizes: default 5,454,925 (unchanged), **x4pro 6,261,570 (95.5%, ~95 KB under 97%)**, x4pro-gh_release 6,210,686. Not run on hardware: pairing/sync with the hub, the wolfSSL handshake, stack high-water, restore timing, News with ETM.
- PC test setup: hub runs from WSL (`hub/run-desktop.sh`, WSLg window); Windows reaches it at 127.0.0.1 only with IPv4 listening (`-Djava.net.preferIPv4Stack=true`); UDP discovery doesn't cross WSL NAT, so type 127.0.0.1 on the emulator.

## 2026-12-25 (hub-sync groups 5-6, emulator build fix)

- Owner: "set this up so it can run from my pc, I'd like to test the sync there first using the emulator". Chose (options): build groups 5-8 plus emulator networking, commit and push each group after checks and reviews.
- CI: crosspda pushes never ran CI; owner chose a manual run (ce5aa337, workflow_dispatch). The fork has Actions disabled and no workflows registered (default branch develop) — the owner must enable Actions in the fork's Actions tab before CI or the release workflow can run.
- Emulator build broke: the second `version =` line from the release commit confused the emulator CMake (it reads every `version =` line). Renamed to `release_version` (9372bdb2). While forks work, the owner's "CrossPDA Emulator" desktop icon (builder `Run-Dev.ps1`) builds this working copy, so it can catch half-written files; a fork's half-done crypto broke the link once (fixed with a portable backend).
- Group 5 (56cad45a): Kotlin sync engine, HubSession over frames, merge on arrival finishing interrupted merges, Inbox adoption (new task 5.6, design D13 had no task), clone refusal; protocol doc "Details settled while building the hub". Review fixes; 98 Kotlin tests.
- Group 6: device library `lib/PimSync` (framing, `runDeviceSession` over `SyncTransport`/`SyncHost`, pairing maths, discovery), transcripts in `test/pim_fixtures/sync/transcripts/`. Owner chose pinned mbedTLS 3.6.6 (same as ESP-IDF; SHA-256 pinned) fetched for host tests, so the host runs the device's crypto file; the emulator still has a portable stub whose X25519 fails (pairing cancels) until the emulator networking step. Review fixes (ID-list bound, chunk numbering from 0, aborting allocation, zero-length read on Keepalive, secret wiping, mbedTLS return codes). Device Keepalive while writing is an accepted limitation (doc). ctest 2,215/2,215; sizes unchanged (nothing calls the library yet; group 7 will link it, est. 6-9 KB plus group 2's export/apply).

## 2026-12-25 (hub-sync groups 3-4: hub project and Kotlin store)

- Group 3: `hub/` Gradle build (Gradle 9.9.4 wrapper, checksum matches Gradle's published one; Kotlin 2.5.0; Compose Multiplatform 1.13.0; JDK 17 toolchain without auto-download), `shared` Kotlin Multiplatform module (JVM target now, Android later) and a `desktop` Compose placeholder; `hub` CI job (setup-java 17, wrapper validation, `:shared:jvmTest :desktop:check`) added to the required `test-status`; `hub/README.md`; HANDOVER "Hub desktop app" section.
- Group 4: the Kotlin store in `hub/shared/.../store/` (codec, records, field stamps, log and generations, index and clock, RRULE subset, store API, labelled markers and bring-back, export, apply, ID list, settings incl. area 13, sync file, both restore modes). Reads every shared log fixture as the C++ store does, stamps saves byte for byte as the firmware does, passes the rrule, export, clock and ID-list fixtures. 4.6's C++/Kotlin sync-file cross-read is only one way so far (C++ read the hub-written file by hand), so 4.6 stays open.
- A read-only review found Kotlin applying the item body rule to settings tag 2 (would have misread device stamps), plus apply, bring-back, vacuous tests, CI and restore details; all fixed, then group 2's later review changes mirrored.
- Checks: `./gradlew :shared:jvmTest :desktop:check` 67 tests, 0 failed, 0 skipped. The desktop window ran briefly under WSLg (software rendering); not run on Windows. The CI job is checked on its first push (task 3.2).

## 2026-12-25 (hub-sync group 2: device store for sync)

- 1.2-1.4 committed and pushed as 402d08b7 (owner said "ok"). Owner: "progress to do group 1 to 4"; standing approval (asked with options) to commit and push each of groups 2-4 after checks and reviews, ask again after group 4. 1.1 (TLS-PSK spike) needs the X4 Pro. JDK 17 installed in `~/.local/jdk` (owner's choice; the Adoptium API was offline, so from Adoptium's GitHub releases, checksum checked).
- Group 2 (C++, `lib/PimStore`): field stamps on every item and settings save (`PimStamps.cpp`, `appendStamped`); labelled deletion markers; PIN in settings area 13 with migration from area 7 (newer one wins); export since a vector, `applyBatch` (one check per entry, one append, clock observe, vector raise, refuses unshared settings and over-256 vectors, reports settings/PIN changes), ID-list drop, marker expiry; sync file `sync-peers-<N>.log` (`PimSyncPeers.cpp`); Reset sync identity; both restore modes streamed (replacing the byte-copy restore) with `restore.unfinished`. Also fixed: version ties now compare origins as bytes (`originAbove`), as the format says.
- Two read-only reviews (contract; memory/power loss) found no high-severity bugs; fixed: restore deleting records it failed to read, Reset sync identity not crash-safe (sync file now discarded when its header names another copy ID), a size-read failure deleting the sync file, cached settings undoing synced changes (session must reload after each batch), PIN downgrade, 7x CRC per batch, silent half-finished restore, and several low items.
- No restore screen exists yet (task 7.3), so no visible change. Session follow-ups recorded in tasks.md/HANDOVER.
- Checks: ctest 2,189/2,189 (usual skip), i18n OK, clang-format clean. Builds: default 5,454,925 (unchanged), **x4pro 6,206,234 (+15,816 over 6,190,418; 94.7%, about 19.7 KB left under the 95% limit)**, x4pro-gh_release 6,155,846. Export/apply/restore code has no callers yet, so it will add more when groups 6-7 link it: the 35 KB device budget is now tight. Not run on the device.

## 2026-12-24 (hub-sync 1.2-1.4: protocol, record format, fixtures)

- Owner chose (asked with options) to start hub-sync 1.2-1.4.
- 1.2 `docs/pim-sync-protocol.md`: discovery, pairing, TLS-PSK session, framing and message layouts with a worked example, session steps, knowledge vectors, clocks, interruption.
- 1.3 `docs/pim-record-format.md`: field stamps (tag 65520; owner approved the encoding as proposed), labelled deletion markers (65521 "deleted with", 65522 "swept for", keeping the record's last fields), synced PIN in settings area 13 (12 is the calculator) with migration from area 7, the sync file `sync-peers-<N>.log` (keys on the card, owner), the two restore modes, Reset sync identity and the copied-store limit.
- 1.4 `test/pim_fixtures/sync/`: 38 JSON files (merge, export, clock, ID list, pairing) from two Python reference generators (pairing values checked against `cryptography`); stable across runs.
- Three read-only reviews found real flaws, all fixed: the hub ignored concurrent edits by version (now always merges; device keeps newest-wins), field ties (higher origin wins), clocks not moved above received versions, the ID list deleting device-only settings, unsafe "nothing to write" shortcuts, restore vs stamps, the PIN never reaching the desktop, sync-file generations, Inbox re-adoption, replay idempotence, and fragile "consecutive version" deletion groups (now explicit labels).
- Owner decisions: Restore from backup replaces text typed on the restoring copy, including its edits of text from other copies; other copies' unedited text is kept as conflict notes. Main-agent defaults (owner may change): code confirmed on both sides, device's area 1 wins on the first session, receivers refuse entries more than 24 h ahead ("clock ahead"; a copy that edited with its clock over a day ahead stays refused until real time catches up, an accepted limit).
- No C++ or Kotlin yet. Checks: `openspec validate hub-sync` OK, generators stable, ctest 2,155/2,155 unchanged.

## 2026-12-24 (hub-sync planned: desktop app and sync)

- Release process committed and pushed as 2093ae95 (owner approved).
- Owner asked to plan the desktop app and sync. The 2026-12-06 proposal and four specs existed; design.md and tasks.md are new. Owner choices (asked with options): Kotlin Multiplatform; code in `hub/` in this repo; Wi-Fi with the desktop listening and the device connecting on Sync; milestone 1 = sync core, the four apps and backup (plugins, share, hub weather later).
- A read-only design review found real flaws in the first draft (hub data loss between receive and merge, restore with no meaning, a copy-ID change breaking pairing, derived vs stored vectors, store copies sharing a copy ID, edits during a sync, and more); all were adopted.
- Owner decisions after the review: restore offers "Restore from backup" (backup wins, short fields too; note text typed since kept as conflict notes) and "Restore latest" (bring back only removed records); merging uses a new per-field stamp in records (format change, encoding to confirm at task 1.3) rather than reference copies on the desktop; the PIN syncs both ways (new settings area 12); the Sync screen blocks editing; the desktop adopts the device's Inbox on first sync; copy ID, pairing IDs and keys stay on the SD card (owner declined NVS), so a cloned card carries the pairing; the hub refuses detectable copies and HANDOVER will say to restore from a backup instead of copying the store.
- Plan: 49 tasks (46 in milestone 1), starting with a TLS-PSK spike on the device (needs the X4 Pro) and the shared protocol doc and fixtures. Device side budgeted at about 35 KB (x4pro is at 94.5% of the 95% limit). `openspec validate hub-sync` OK. No code yet.

## 2026-12-24 (CrossPDA release process)

- 0.4/1.3 docs committed and pushed as 19385562 (owner approved). Owner chose (asked with options) the release process next: tags `crosspda-vX.Y.Z` (own number line from 0.1.0, so they can't clash with upstream tags), X4 Pro only, and replace the inherited release workflows.
- `[crosspda] version = 0.1.0` in `platformio.ini`; only `x4pro-gh_release` and `_rc` take it as `CROSSPOINT_VERSION` and set `CROSSPDA_RELEASES_URL` to the fork's `releases/latest` API URL (dev builds stay without updates: their version is CrossPoint's `2.1.0-dev-...`).
- Updater: the old code ran `sscanf("%d.%d.%d")` on the raw tag, so a `crosspda-v` tag left its numbers uninitialised. New header-only `lib/JsonParser/ReleaseVersion.h` strips `crosspda-v`/`v`, refuses anything without three numbers, keeps the rc rule, and names the asset `crosspda-<X.Y.Z>-x4pro.bin`; 6 host tests.
- `.github/workflows/release.yml` rewritten: on a published release, checks the tag (`crosspda-v<version>`, or `crosspda-v<version>-rc<n>` for a pre-release, built from `_rc`), builds only the X4 Pro, attaches the app image, the factory image and LICENSE. `release_candidate.yml` and `release-fonts.yml` removed. HANDOVER gains "Releases (owner's steps)".
- Review (read-only): no bugs; docs fixed for the pre-release env, recovering from a failed run, not promoting a pre-release, and the dev-build version. Left as is: the update screen shows the raw tag; an over-long tag ends as "no update".
- Checks: ctest 2,155/2,155 (usual skip); workflow parses as YAML (actionlint not installed); `build_release_license.py --env x4pro-gh_release` works (883 KB). Builds: **default 5,454,925 (+128 B, shared OtaUpdater code)**, x4pro 6,190,418 (+160), x4pro-gh_release 6,139,434 (+2,420, 93.7%; the update download code is now linked since the URL is set). The release binary holds the URL and "0.1.0". Not run: the Actions workflow itself and a real update, which need the owner to publish releases.

## 2026-12-24 (News 0.4 and 1.3 closed in the emulator)

- News follow-ups committed and pushed as 842b75c2 (owner approved). Owner chose (asked with options) to close News 0.4 and 1.3 next.
- 1.3: the EPUB written by the C++ writer (`build/test/news/news-cpp-sample.epub`, from CTest `NewsSampleEpubWrite`) copied to `/News/Test/` opens in the emulator's reader with title, byline, date, link and bold text.
- 0.4: the emulator's web server and Wi-Fi are offline stubs, so the browser page can't run; that stays HANDOVER item 22 for the device. Checked instead: plugin folder on the card, Plugins on, Books > Plugins lists News and shows its README, and after adding a feed in the app the page shows the app-written status page. The shipped `plugins/news/README.md` was hard-wrapped, which showed as broken lines on the device page; its paragraphs are now one line each.
- Both tasks ticked; news-reader now waits only for device checks and 4.2-4.3 (5.x optional). No firmware code changed. Card restored to the owner's baseline (CARD_SAME).

## 2026-12-24 (News follow-ups)

- Share fix committed and pushed as 77ef5589 (owner approved). Owner choices (asked with options): do the News follow-ups next; the plugin's README page is enough for "Feeds on the device" (the spec already said so; task 0.3 note updated); tick the News tasks finished on the PC/emulator now (0.1-0.3, 1.2, 2.1, 2.2, 3.1, 3.2, 4.1), leave 0.4 and 1.3 open.
- Done: News icon regenerated with `gen_icons.py` (only its bitmap changed; the host has no rsvg-convert, so a scratchpad stand-in was used, checked to rebuild the other 12 icons byte for byte). Sleep-refresh note shortened to "Runs at sleep after this long. Needs Wi-Fi and 20% battery." (the first shortening still cut off in the emulator). The app now writes the plugin's `status.json` and `README.md` (same bytes as the plugin, golden-tested) after feed edits and at the end of a refresh; FORMAT.md gains a "Status page" section. The web server and Wi-Fi screens show "Stopping News refresh..." and stop a running refresh first (up to 12 s, as sleep already does). Keeping spares the book open when a refresh starts (`APP_STATE.openEpubPath`), so a sleep refresh can't delete the article reopened on wake.
- Review fixes: zone offset for the status page works with the clock unset (was UTC before NTP); a stopped/abandoned refresh removes its own `refresh.lock` (token made on the loop task) so the plugin page isn't blocked for 10 minutes; a cancelled (or sleep time-limited) run that read no feed keeps the old "Last refresh" (second review: first version tested "added nothing", which kept an old time above fresh titles). Left as is (second review, very low): a lock renewal already past its write check can still land after the stop removes the lock, and an abandoned worker can leave `refresh.lock.part`, which nothing reads. Recorded as a limit, not fixed: a book opened from the Library during a refresh isn't spared (the path is read once at the start; sharing it live across tasks would need locking).
- Checks: ctest 2,149/2,149 (usual skip), i18n gates OK, clipping OK, Node 34, `openspec validate news-reader` OK, clang-format clean on touched files (the generated icon header was never formatted). Builds: default 5,454,797 (unchanged), x4pro 6,190,258 (+7,724, 94.5%), x4pro-gh_release 6,137,014 (+7,488). Two read-only reviews. Emulator: News icon on page 2, adding a feed rewrites README.md, the note fits, the Wi-Fi screen opens. Not run: the stopping message (needs a running refresh, which needs network) and all device checks.
- Emulator slip: a chained tap sequence lagged behind the build load and some taps landed in Notes in my own emulator session; the card was restored to the owner's baseline afterwards (CARD_SAME).

## 2026-12-24 (Share from a book: the shared text shows in the note)

- Owner: after Share → Note → Add to from a book there was "no way of adding the highlighted text". Asked with options: the text was saved (the card's note had every quote) but not visible. With the keyboard up the note editor shows about three lines and scrolled to the caret, two empty lines below the entry (`> quote`, blank, `*Chapter*`), so only the chapter line showed.
- Fix: `pim::ui::lastHighlightStart()` finds the last entry's first quote line; `ShareScreen::editNote` passes it to `PimEditorActivity::showFrom()`, and `StyledTextArea::showFrom()` keeps that line at the top until the first edit, caret move or selection. The caret stays after the entry, off screen; typing jumps to it. Other editors unchanged.
- Checks: ctest 2,141/2,141 (usual skip); builds default 5,454,797 (unchanged), x4pro 6,182,534 (+296), x4pro-gh_release 6,129,526. Emulator: quote shown at the top, typing scrolls to the caret. One read-only review: no bugs; two edge-case tests added.
- Mistake: I launched my emulator in the same command as the check for the owner's, so one tap went into their open session. With their OK I backed up their card (new baseline), closed their emulator, tested and restored the card.
- Known: pressing Up first scrolls the quote away again (the anchor ends on any caret move).

## 2026-12-24 (built-in News app: news-reader 1.2-4.1)

- Owner: "progress until you've completed the news app" (groups 1.2-3.2 and 4.1; commits still need approval). 4.2-4.3 wait for the battery measurement.
- Built `lib/News/` (port of the plugin's logic to C++: feeds, extraction, EPUB writer, dates, URLs/punycode, shared files, refresh pipeline, library edits) and `src/activities/news/` (worker task, shelf, Feeds/Articles screens, status line), under `CROSSPDA_NEWS` (added to `[crosspda]`). Golden tests check the app writes the same files as the plugin, under three time zones. Launcher gains News (id 12); Sync is hidden so it fits on page one. OPML import uses a new file-browser pick mode (PIM-only code).
- 4.1: Refresh at sleep (Off / 1-24 h) in the feed long-press menu, stored in an app-only `/plugins/news/app.json`; runs after weather in `enterDeepSleep()`, news step capped at 60 s. Why app.json, not feeds.json: the plugin can't use the setting and would only carry it.
- Reviews (lib, refresh, screens, shared code, sleep path) found and fixed, among others: OOM aborts, zip limits, JS dates read as local time, EPUBs written to their final name, feeds.json lost on a power cut, ArduinoJson slot limit, sleep not stopping a refresh, weather and news sharing the radio; screens out of step with the card after a failed change, reader caches left behind for deleted articles, an open article deletable by a refresh (now opening is refused while busy), read marks lost (now queued, retried, saved before sleep), double index parsing, feed anchor by position, clear-text password (now the masked keyboard); sleep refresh trying Wi-Fi every sleep after a failure (now needs a feed, waits an hour after any try) and counting a run that fetched nothing; an abandoned worker writing during sleep shutdown (now refuses writes).
- The emulator link (MSVC) found a duplicate `news::isHttpUrl` the GCC build had accepted; fixed.
- **Default build changed:** `gen_i18n.py` built `CHARACTER_SETS` from every string, so gated organiser/News text changed X4 bytes. Offered with options: drop the unused array (−4,544 B) or build it per gate (+48 B). Owner chose per gate: default 5,454,749 → 5,454,797 B, RAM unchanged.
- Owner choices (asked with options): News alone on Launcher page two with Sync greyed on page one (not Sync hidden); Keep stays one value for all feeds. Settings > Launcher can't show 13 rows (organiser lists don't scroll), so Sync, which has nothing to set yet, is left off it and moves skip it.
- Checks: ctest 2,140/2,140 (usual skip), i18n gates OK, clipping OK, Node 34/34, `openspec validate news-reader` OK. Builds: default 5,454,797; x4pro 6,182,238 (94.3%, RAM 116,220); x4pro-gh_release 6,129,210. Emulator: Launcher tile, unread counts, open article and return marks it read, Keep, Refresh with no Wi-Fi shows an inline line, OPML "3 feeds found, 2 added", Refresh at sleep popup saves app.json, Remove-and-delete removes only that feed's folder; Launcher page one ends Settings, Sync (greyed), Files and page two holds News; Settings > Launcher lists 12 rows ending Files, News. Not run: any real fetch (no Wi-Fi in the emulator) and all device checks (HANDOVER items 23-24).
- Committed and pushed with the owner's approval. Follow-ups: gen_icons regeneration for the News icon, plugin README not rewritten after app edits, web server/Wi-Fi screens don't stop a refresh, sleep-setting note truncated on its popup.

## 2026-12-24 (News reader started: the News plugin, group 0)

- 10.4 and the sample-data commands committed and pushed as 2a799557 (owner approved).
- Owner: start the news reader, and it must also work on stock CrossPoint. Stock firmware has no on-device app system, only SD-card plugins (`docs/sd-plugins.md`). Owner chose "Both" (asked with options): a News plugin for any CrossPoint firmware, built first, plus the built-in CrossPDA app, sharing one set of files. Plan revised with the owner's confirmation: proposal, design D3 (feeds in the plugin folder; passwords plain text, as other plugins do, since the browser can't use the device key), D8 (hub can trigger the plugin via the job queue), new D12 (the plugin) and D13 (shared contract), new spec `news-plugin`, `news-feeds` password line changed, new task group 0.
- Found: stock `device.json` lists and item Details are JSON-only (`PluginCatalogActivity.cpp:760`, Details ~1717), so RSS (XML) can't have one live list per feed. Owner chose one News page (the plugin's README, rewritten after each refresh with every feed's latest titles) over one plugin entry per feed.
- Built `plugins/news/`: `FORMAT.md` (contract for the plugin and the future C++ app), `news-core.js` (feed parsing RSS 2.0/RDF/Atom, readability-style extraction, XHTML cleaning, names, index, keeping, OPML, EPUB file list, charset), `plugin.js` (feed editor, OPML import, Refresh, job-queue action), `manifest.json`, `README.md`. 27 Node tests in `test/news_plugin/`.
  - Reviews found, all fixed: Basic auth sent to article hosts and over https→http redirects; first refresh on a fresh card failing (`/api/files` answers `[]` for a missing folder, so `/mkdir` never ran); index over plugin-fs's 256 KB cap with Keep = All; index lost when a feed failed mid-way; job-queue runs longer than the 10-minute lease; backlog fetched then deleted; tampered index able to delete outside the feed folder; quadratic work and deep recursion on hostile input; caps checked only after download; feeds sharing a folder; unknown fields dropped; relative links; charsets. A verification review then found lock overlap past the lease, a lock dated in the future never going stale, the non-atomic `/upload` overwrite, bad index entries throwing, a queued refresh running with an unreadable feed file, and nested-paragraph slowdowns: all fixed (runs now end within 8 minutes, lock with a token).
- Checks: Node tests 27/27 with timing bounds; `node --check` clean; sample EPUBs open in the emulator's reader (title, source line, body). Not run live: the emulator has no web server or Wi-Fi, so the browser flow is the owner's device check (HANDOVER checklist item 22). No firmware change, so builds are unaffected.

## 2026-12-23 (Firmware side of device tasks 10.4, 15.3, 8.1; 9.4 steps)

- Group 12 and the device checklist committed and pushed as e74c2f19 (owner approved).
- Owner asked to start 9.4, 10.4 and 15.3 (all device tasks). Decisions (asked with options): build 10.4 with the ESP32-S3 sleep timer in hops, with no `spike/wake-timer` firmware first (the SDK documents no GPIO on the BM8563 INT pin); the owner's 10.4 device test also answers core-data-model 1.1. Test data for 15.3/8.1 via a debug serial command.
- 10.4 (`src/activities/pim/PimWakeBoot.*`, `lib/PimUi` `PimWake` `WakeRtc`/`timerWakeStep`/`formatLate`, hooks in `src/main.cpp`): before sleep a record in RTC memory (magic + FNV check) holds the sleep start, the seed, the wake target and the offset between the trusted clock and the BM8563; the timer is armed beside the power-button wake. A hop wake re-plans and sleeps before the SD card, display or light start; a recheck opens the store unseen; a due wake boots to Home and shows the notice. Notices shown a minute or more late say "N min late". New setting Settings > Organiser > Flash light for alarms (area 6 tag 4, default Off): three flashes after the notice is drawn.
  - Review found, all fixed: an alarm passed while reading was skipped after the wake (now seeded from the earliest of the sleep start and the shown-alarm cursors); the BM8563 and the trusted clock compared directly (now an offset, 5 s slack, record kept if the check fails); no RTC would turn hops into visible boots (no timer then); the recheck path skipped recovery and lock checks; flash before the notice was drawn; UTF-8 cuts in the late text.
  - Guards: no timer under 1 s, at most 32 silent hops, the power-button wake always armed (SDK path unchanged), record zeroed on power-on or crash.
  - Kept out of `HalGPIO`/`HalPowerManager` so CrossPoint's shared code and the X4 build stay unchanged (D15). Not built: sleeping after one minute with an undismissed notice and keeping it for the Agenda's Now block.
- 15.3/8.1: `CMD:PIMSAMPLE <items> [notebooks] [textKB]`, `PIMSAMPLE JOPLIN|CLEAR|COMPACT`, `CMD:PIMSTATS` (`lib/PimUi` `PimSampleData`, `src/activities/pim/PimDebugSample`), only in the `x4pro` env (`CROSSPOINT_SERIAL_TEST_HOOKS`); sample items carry source reference `crosspda-debug-sample` under a "Sample data" notebook, which CLEAR uses. Create and clear go Home first, then run under the render lock. Boot logs "First screen drawn N ms after boot". `PimStore::compactNow()` and `swapSaveHooks()` added. Review fixes: watchdog in the notebook loop, argument bounds, stale screen after the reopen, release builds no longer compile the generator.
- 9.4 needs no code; HANDOVER checklist item 9 now gives the steps and log lines.
- Checks: 2,073 PC tests pass; i18n and clipping gates pass; clang-format clean (6 warnings already in `PimWake.h`/`PimWakeTest.cpp` at e74c2f19). Emulator: the new setting row and popup; a 1-minute timer notice, then three flashes after it was drawn. Sizes: default 5,454,749 B (unchanged); x4pro 6,056,122 B (+12,876 over e74c2f19, including the debug command); x4pro-gh_release 6,000,326 -> 6,002,910 B (+2,584, wake code only). Nothing tested on hardware; 10.4, 15.3, 8.1 and 1.1 stay unticked.

## 2026-12-21 (Import and export, group 12; device checklist)

- 15.5 and 15.1 committed together and pushed as 743be7c8 (owner chose "One commit, push").
- Owner decisions (asked with options): re-imports keep device edits (update only when the item changed in the file); after group 12, write all device checks as one checklist in HANDOVER.
- 12.1 importers (`lib/PimUi` `PimImport.h`, one parser per format): vCard 2.1/3/4, iCalendar VEVENT/VTODO, Joplin "Markdown + Front Matter". Source kind Import; reference = UID, else full SD path plus name (`#2` for a repeated name), Joplin = export-relative path. A 64-bit FNV-1a hash of the file-side item goes in new source field tag 36 (kept through device edits by the store's unknown-field round trip), so unchanged items are not written.
  - Review found: UTC UNTIL/EXDATE cut to the UTC day (now converted to the event's zone), a UTF-8 BOM dropping the first record, unbounded line/body growth (now capped: 64 KB line, 256 KB Joplin body; over a cap the item is skipped, pictures excepted), position-based keys for UID-less cards shifting when a card is inserted, re-imports reverting device edits, `failed` mixed into `skipped`, X- fields dropped. All fixed, with tests.
  - Not imported: RECURRENCE-ID overrides, to-do alarms, original created/changed times. The store's index has no source fields and no batch API, so the reference map reads each candidate item once and saves are one by one (D17 as-built).
- 12.2 import screen: Settings → Organiser → Import → the Files browser in an import mode (under `CROSSPDA_PIM`); a file imports at once, "Import this folder" imports a Joplin export. Runs on the loop task under the render lock with a progress popup (`PimTransfer`), 4 KB PSRAM read buffer.
- 12.3 export: a note's Details → Export; Settings → Organiser → Export → All notes / A notebook; `.md` or `.txt`; `/CrossPDA/export/<date time>/` with notebook folders. The spec said "from the notebook picker"; as built it is Settings → Export → A notebook → picker (the picker's long press is already pin/unpin), and the spec text now says so.
- Found in the emulator: two exports in the same minute shared one folder, giving "02 LIFE (2)" inside it. Now the export folder itself gets " (2)" (test added).
- Review of 12.2/12.3: no bugs. Fixed: the task watchdog is reset on every progress step; notebooks/folders deeper than 16 levels now count as failed or unread instead of vanishing; Windows device names (CON, NUL, COM1...) and a leading "." are prefixed with "_"; report sentences are added whole so a cut never splits a character. Left: a folder named like "x.ics" is taken for a file; `freeName` checks the card once per number tried (slow only with hundreds of same-titled notes; device check).
- Emulator, on a copy of the owner's card (restored exactly each time): contacts.vcf "4 added, 0 updated, 0 unchanged, 1 skipped"; again "0 added, 0 updated, 4 unchanged, 1 skipped"; calendar.ics "7 added, 0 updated, 0 unchanged, 2 skipped"; the Joplin sample folder "4 added"; Export → A notebook → "All in 02 LIFE" → .md "3 notes written to /CrossPDA/export/2026-12-21 2307/02 LIFE" with the notebook folders; All notes → .txt, 24 notes, checkboxes as "[ ] Milk".
- Device checklist: new HANDOVER section "Device checklist (X4 Pro, for the owner)", 21 checks in order: hardware basics (core-data-model 1.1-1.3, 2.3, 8.1-8.3), organiser device tasks (7.5, 9.4, 10.4, 15.3), and look-and-feel confirmations from recent work, including the real Joplin import.
- Checks: 2,062 PC tests pass; i18n gate and clipping test pass; clang-format clean on all new and changed lines. X4 build unchanged (5,454,749 B); x4pro 6,043,246 B (+38,596 B over 743be7c8's 6,004,650, almost all the importers now linked).

## 2026-12-21 (Offline states, 15.1)

- Owner: "ok do 15 and 12 next" — 15.1 offline states first, then group 12 import/export. This did not approve committing 15.5 (still uncommitted, waiting for the owner).
- A read-only survey found: weather and place search showed popups or inline "Wi-Fi not connected"; the Agenda weather row had no age (spec pim-home asks for it); `StatusMark::Offline` existed with its icon but nothing set it; hub sync doesn't exist; OTA and clock sync go through CrossPoint's Wi-Fi picker, which already says "No networks found".
- Built (PIM code only):
  - Weather: no failure popup; the age line reads "5 h old · Offline" (or Loading, or the failure text); "Weather needs Wi-Fi" with no forecast.
  - Agenda row and saved places: "12°C · 5 h old".
  - Place search offline: "Place search needs Wi-Fi". A failed places Update shows inline.
  - Offline mark: on when a weather job finds no network; off when a job gets past the join, weather is turned Off, or Wi-Fi is connected by any path (checked each second with the strip).
  - New strings: `STR_PIM_OFFLINE`, `STR_PIM_AGE_OLD_FORMAT`, `STR_PIM_WEATHER_NEEDS_WIFI`, `STR_PIM_PLACE_SEARCH_NEEDS_WIFI`.
- Left out, and why: the Sync scenario (no hub sync yet); OTA and clock sync (shared CrossPoint code, already say so; changing them would grow the X4 build).
- Review: no crash or race bugs. Fixed after it: the mark stayed on after Wi-Fi came back; a forecast fetched with the clock unset showed about 20,000 days; byte cuts could split a UTF-8 character (`joinWithDot` uses `utf8Cut`); `problemText(Running)`.
- Emulator (always offline), with a seeded place and a 5 h old cache, on a copy of the owner's card (restored exactly afterwards): Agenda "5°C · 5 h old"; Weather Update "5 h old · Offline" with the offline mark; places "Default · 6°C · 5 h old"; search "Place search needs Wi-Fi"; places Update inline "Weather needs Wi-Fi". Mark clearing on Wi-Fi can't be seen in the emulator (no Wi-Fi).
- Checks: 2,033 PC tests pass (before 12.1's tests). X4 build unchanged (5,454,749 B); x4pro 6,004,650 B (+1,676 B over 15.5's 6,002,974).
- Note: the emulator build compiles every source file, so a half-written library file breaks it; emulator checks wait until parallel work has finished.

## 2026-12-19 (Share from a book opens the item, 15.5)

- Owner request: sharing from a book to a new note, or anything else, should open it for editing, and Back should return to the book.
- Before: New note and New task saved the item, showed "Done" and went back to the book. Add to did the same. Only New event and New contact opened their views.
- Now, from a book only (shares from notes and item views keep "Done"):
  - every New and Add to opens the item;
  - a note opens in the note screen (`ShareScreen::editNote`), with the caret on a new line after the shared text. Back keeps the note as saved; OK saves the edit. Both return to the book;
  - a task opens in its view, and Back returns to the book. Events and contacts open their views as before.
- `pim::ui::sendHighlight` reports the note it wrote (the book's own note when highlights join one per book).
- The first try put the caret at the end of the italic chapter line, so typing joined that line. The caret now starts after a blank line (`startAt(size, 2)`), so typed text is its own Markdown paragraph. If OK is pressed without typing, the unused empty lines are dropped and nothing is saved (checked: the record log didn't grow).
- A review found no bugs, only formatting. Formatting had silently not run since the WSL restart (clang-format is only on the path inside `.venv`), so one line of the strip commit (`PimBarDraw.cpp:102`) was also reformatted here.
- Seen in the emulator: Note New with Back, Note New with typing and OK, Note New with OK and no typing, and Task New with Back.
- Mistake: the SD card had changed since my last restore, because the owner had been using the emulator (they were on the Share screen). The rebuild closed their emulator without asking first. Their card state was kept as the new baseline (`$S/sdbackup/full-1219c`) and restored exactly after testing.
- Checks: 2,032 PC tests pass. X4 build unchanged (5,454,749 B); x4pro 6,002,974 B (+2,404 B over 6,000,570).

## 2026-12-19 (15.2 layout sweep and fixes)

- Owner picked 15.2 next, then "Fix all" for the findings.
- A forked agent swept every organiser screen at Small, Medium and Large row sizes in the emulator.
  - Portrait only: outside the reader the UI is always portrait, and the Calendar's landscape layouts can't be reached on the device.
  - Weather screens with data weren't reachable, because the card has no dummy forecast.
- Findings, 2 medium and about 14 low:
  - the bar's top rule was greyed above disabled actions;
  - the 9-entry task Details popup ran over the bar;
  - Calendar task rows and the Day event box touched the edges;
  - the Agenda line was missing on later pages;
  - link rows were misaligned;
  - the contact name picker was titled "Contacts";
  - Notebooks spacing was tight;
  - Covers titles broke mid-word;
  - the selection handle touched the edge;
  - the Files Back row sat lower than in other apps;
  - the date picker touched the edges;
  - settings labels could run into their values.
- Fixed by a forked agent.
  - Organiser popups are now kept inside the content band and scroll (`OptionPopup::limitTo`, PIM only; `PimScreen::ensurePopup`).
  - The Week-grid "Te..." event is only partly fixed: one full line now fits.
- Seen in the emulator:
  - the fixed bar rule;
  - the 9-entry Details popup above the bar, scrolled to Copy by buttons and chosen by tap;
  - Calendar, Agenda, Notebooks, date picker and Files.
- Touch scrolling of popups can't be driven in the emulator.
- A read-only review found no defects. Left as they were: the Files and Font screens' own popups still centre on the full screen (cosmetic, as before).
- Owner decision: the Contacts letter index keeps 13 cells (about 45 px each, under the 48 px minimum); 12 cells would have reached 48, but the owner judged 13 fine.
- Checks: 2,029 PC tests pass. X4 build unchanged (5,454,749 B); x4pro 6,000,162 B. SD card restored exactly.
- Owner follow-up (15.4): the only layout change the owner wanted was the bottom app strip. Its words should be equally spaced and aligned on every screen.
  - Before: each word was centred in an equal 96 px slot, so "Calendar" and "Contacts" nearly touched while "Tasks" and "Notes" had wide gaps. The Files/Font strip also sat 2 px lower.
  - Now: each slot is its word plus the same padding (`pim::ui::appStripSlots`), so the gaps are equal and each word is centred in its tap area and highlight. If the words don't fit, or a slot would be under 48 px, the slots are equal.
  - One layout serves `PimScreen`, the reading bar and the Files/Font strip, including the tap test. The Files/Font strip now draws through the UI target, at the same height as the others.
  - Seen in the emulator on the Agenda, Files, Books, Library and the reading bar. Taps at the new positions open the right app from Files, from organiser screens and from the reader.
  - Checks: 2,031 PC tests pass. X4 build unchanged (5,454,749 B); x4pro 6,000,570 B (+408 B). SD card restored exactly.
- The scratchpad was cleared by a WSL restart. The emulator scripts were rebuilt from the session log, and the capture script now restores the minimised window before a screenshot.

## 2026-12-19 (Group 30: Library Covers, 30.5; group 30 complete)

- Owner request: a List / Covers view chip at the top right of Library. Owner answer: covers for unopened books are made for the page shown and cached.
- Built by a forked agent:
  - The chip is saved in area 9 tag 5.
  - A 3x2 grid uses CrossPoint's `thumb_200.bmp`, made one per loop pass.
  - A box with the title shows until a cover is ready.
- The read-only review found no blockers. Fixed:
  - no cover making while leaving or with a popup open;
  - a tight frame on scaled covers;
  - at least 3 cells, so "N more" stays reachable.
- Emulator, seen working:
  - the chip toggles;
  - title boxes;
  - a test EPUB's cover is made and shown;
  - a tap opens the book and Back returns to Covers.
- SD card restored exactly (test book and its cache removed).
- Checks: 2,029 PC tests, the i18n gate and openspec validate pass. X4 build unchanged; x4pro 5,999,414 B.
- Open: landscape and square-cover look on the device.

## 2026-12-19 (Group 30: one note screen, 30.6)

- Owner request: a new note opens one screen where the title and body are both editable, with background guide labels. Owner answer: the same screen for existing notes.
- Built by a forked agent as `PimEditorActivity::Mode::Note`:
  - Title line, divider and Body, with grey "Title" / "Body" guides.
  - The result is "title\nbody", split by `pim::ui::noteFromScreen`.
  - The first-line-is-the-title rule is dropped for new and edited notes.
- A read-only review found no defects. Accepted as limits:
  - a note too big to open as a body can't be renamed;
  - clearing both fields of an existing note keeps it as an empty untitled note;
  - a stored title holding a newline would split wrongly (nothing writes one).
- Emulator, seen working:
  - guides;
  - typing in both fields;
  - save and the view;
  - a title tap opens "Edit note" with the caret in the title;
  - an empty new note isn't made.
- SD card restored exactly.
- Checks: 2,027 PC tests pass. X4 build unchanged; x4pro 5,995,122 B.

## 2026-12-19 (Group 30: Files bottom and Copy, 30.7-30.8)

- Owner request: Files gets the same bottom as the other apps (a Back row replacing the header "<"), and the long-press menu gets Copy.
- Built by a forked agent.
  - Files always opens in the organiser look with the strip.
  - Copy opens the Move chooser with "Copy to" / "Copy here"; a taken name becomes " (2)".
  - It copies the file only, not the cache, bookmarks or highlights.
- A read-only review found no bugs. Small fixes:
  - the buffer comment (internal RAM, not PSRAM);
  - "could not be copied" when numbering fails;
  - the task watchdog fed during the copy;
  - a log line when removing a partial copy fails.
- Emulator: the bottom, Back up a folder and home at the root, the strip tap to Notes, and Copy here making `Welcome (2).epub` of equal size. SD card restored exactly.
- Checks: 2,023 PC tests pass. X4 build unchanged; x4pro 5,993,342 B.
- Open: a 50 MB+ copy on the device.

## 2026-12-19 (Group 30 part 1: Back on the left, Books, book selection bar, handles)

- Owner request 2026-12-18 (design D42, tasks group 30):
  - Books: drop the "welcome" box and show the last book under Continue reading.
  - The book's long-press menu goes to the bottom bar, as in notes: Back, Copy, Share, Highlight.
  - The book's handles are used in every app.
  - Back always sits on the left.
  - Library List/Covers views.
  - One Title + Body note screen.
  - Later the same day: the Files app gets the organiser bottom bar and the file long-press menu gets Copy (30.7, 30.8).
- Owner answers:
  - Back in the left quarter, the rest spread over the other three quarters.
  - Look Up replaces Share when one word is selected.
  - Covers are made for the books on the page shown and cached.
  - The Title + Body screen is used for new and existing notes.
- Finding: the "Welcome to CrossPoint" text was the title of `Welcome.epub`, shown in the Books top box, not a firmware string.
- Built 30.1-30.4 with a forked agent. A read-only review found:
  - a bar tap over a hidden handle started a drag (fixed: the bar wins and handles are kept above it);
  - the reading bar's Back was sized by label (fixed);
  - editor handles could take taps outside the text (fixed);
  - dead `actionSlot` (removed).
- Emulator, fixed during the run:
  - the book bar first drew boxed buttons; it is now plain like notes;
  - "Highlight" was cut off; the three right-hand slots are now sized to their labels.
- Emulator, seen working:
  - Books rows and the title line;
  - Back on the left;
  - Copy, Highlight and Back on the book bar;
  - the drop handles and grey band in the note view and editor.
- Checks: 2,022 PC tests, the clipping test, the i18n gate and openspec validate pass. X4 build unchanged at 5,454,749 B; x4pro 5,991,618 B. SD card restored exactly.
- Open:
  - a selected word on the last lines is hidden under the bar;
  - the hardware Back clears the range while the bar's Back leaves;
  - next are 30.7/30.8 (Files), then 30.6 and 30.5.

## 2026-12-18 (Agenda timeline, 24.5)

- Owner request: no "more" rows; a timeline around now with past before and
  future after; weather floating at the top of current and future pages;
  arrows instead of Earlier/Later. Answers: one continuous timeline across
  days; arrows with Now; weather for about 3 h ahead, the offset a setting.
- Built by a forked agent. Defaults taken: the Now line shows no time; an
  empty day shows only its date line; today's all-day entries sit on the
  now page; separate rain-warning rows under today are gone (each warned
  event keeps its umbrella and chance).
- Review fixes: an entry at exactly the now minute never moved above Now
  (boundary); page 0 could lose the Now line to all-day entries; midnight
  jumped away from another page (now only on page 0); page 0 went stale
  after paging away and back; dead helpers removed.
- Emulator: now page, arrow bar, past page across 15-18 Dec seen; ◀ at the
  start of the reach looked enabled (now drawn grey). The weather line was
  not seen: after loading the sample forecast the owner's remote session
  disconnected and screenshots froze, so the grey arrows, weather line and
  all-day case are left for the owner. Card restored exactly.
- 2,021 PC tests pass; default 5,454,749 B unchanged (no non-PIM code);
  x4pro 5,992,058 B (+3,252 B).

## 2026-12-18 (pim-apps-ui group 29: moving files)

- Owner: "move to group 29". Built by a forked agent.
- Move in the file manager's long-press popup, a folder chooser with Move
  here, no overwrite on a name clash, files only. Book state follows the
  file as with Rename. Details in HANDOVER.
- Review fixes: library index marked dirty for the old or new path (a move
  into /fonts left a stale entry); Bookmarks and Highlights rebuild a dirty
  index (moved books vanished from them); sleep image cache cleared for the
  old path too. Emulator found "Move here" not drawn grey when disabled
  (list text takes solid inks only); now light grey.
- Emulator (before the last fixes): moved Welcome.epub into a test folder
  Archive; cache, progress and clippings followed; Move here did nothing in
  the own folder; moved back. Card restored exactly. The grey row was not
  re-checked: the owner had the emulator open again, so it was left alone.
- 2,012 PC tests pass; default 5,454,749 B, symbols identical to 3f3cc0d4;
  x4pro 5,988,806 B (+2,608 B).

## 2026-12-18 (Tasks Show filter, 21.8)

- Owner request: Completed tasks, and Last 30 / Next 30 days as a date
  filter. Answers: status and range are separate choices; undated tasks
  always kept; matched by due date.
- Built by a forked agent. Show is two-level ("Showing: Open tasks",
  "Due: Any date", sort swap) because the option popup marks only one
  current row, so one flat list could not show both choices.
- Review: no bugs; with a range, a repeating task's next row could be shown
  without the missed row it waits on (nothing tickable); the missed row is
  now kept with it. Extra tests for Completed with a range and repeating.
- Emulator: Completed list, Completed + Next 30 (undated only), All + Next
  30 (18 Dec-17 Jan plus undated, subtask promoted). Card restored exactly
  (the emulator reopening the last book rewrites reading.log).
- 2,012 PC tests pass; default 5,454,749 B unchanged (no shared file
  touched); x4pro 5,986,198 B (+1,600 B).
- Owner: "move to group 29" — next, before the queued Agenda timeline.

## 2026-12-18 (pim-apps-ui group 28: reading bar and menu)

- Owner: "yes do group 28 next". Built by a forked agent; verified by the
  main agent.
- Reading bar on a middle tap: slider, then Back / Bookmark / Font / Menu
  and the app strip. Menu: Index, Bookmarks, Highlights, Night mode, Front
  light, Display, Pages (Go to %, Auto turn). Details in HANDOVER.
- Defaults taken (owner may change): Bookmark only adds; Bookmarks,
  Highlights, Index and Go to % keep CrossPoint's look (only Font gets the
  organiser look); entries hidden when they don't apply; Font opened from
  organiser Settings now also has the organiser Back row.
- Review: the top 12 px of the strip on the Font screen acted as Back
  (HeaderBackTapTarget pads every side); fixed. Emulator found the bar's
  strip dead (a 7th action handler silently refused by UiAppHost's limit
  of 6) and "Bookmark", "Calendar", "Contacts" cut off (bar inset from the
  edges); both fixed and re-checked.
- The owner's emulator was open with new data; closed with their OK,
  card backed up in full first and restored to an exact match after.
- 2,006 PC tests pass; clipping test, i18n gate, openspec valid. default
  5,454,749 B, symbols identical to ff96def3; x4pro 5,984,598 B
  (+2,364 B), RAM unchanged.
- Owner requests queued for after group 28:
  - Tasks Show: status Open / Completed / All and a date range Any /
    Last 30 days / Next 30 days, set independently; undated tasks always
    kept; matched by due date.
  - Agenda: one continuous paged timeline across days (no Earlier/More
    rows), opening on the page holding now; buttons Back, left arrow, Now,
    right arrow; a floating weather line on the now and future pages for
    about 3 hours ahead, the offset a setting in Agenda view.

## 2026-12-18 (Modify link: Edit linked item and Edit link)

- Owner request: editing a link should offer to edit the linked item or to
  change the link itself, through the same search as choosing a link.
- Modify link now has Edit linked item (opens the item, the old "Edit
  link"), Edit link (link search on the old item's tab; the chosen item is
  linked in place of the old one) and Remove link, the removing choice
  last. New link is made before the old one is removed, so a failure keeps
  a link. Added as task 21.7 with a "Changing a link" scenario.
- Built by the main agent (small change); read-only review found no bugs.
- Emulator on "Fix fence": note link replaced, task link search opened on
  Tasks, Back kept the link, Edit linked item opened the item. SD card
  backed up in full (the owner's store had grown since the last backup)
  and restored to an exact match.
- 1,998 PC tests pass; i18n gate OK; default 5,454,749 B (unchanged);
  x4pro 5,982,234 B (+456 B).
- clang-format -g also rewraps older unformatted lines in
  PimRecordScreen.{h,cpp}; those hunks were left out to keep the diff to
  the change.

## 2026-12-18 (pim-apps-ui group 27 part 2: Highlights, book popup)

- Built by a forked agent. Highlights read the existing clipping files in
  place rather than converting them: the clippings already are highlights,
  so there is no migration and no risk to the owner's data.
- Owner decisions: Highlights to Notebook defaults to Off; rename
  Clipping(s) to Highlight(s) now in organiser builds (labels via
  src/ClippingLabels.h; default build keeps CrossPoint's).
- Review fixes: Share > Note from a book lost the book as the note's
  source (spec requires it; now ShareScreen::fromBook + appendHighlight
  with tests); highlights without an offset opened at the book's start;
  clearer save/export messages; previews read through one open file;
  removed books skipped; static_assert keeps popup labels and actions in
  step.
- Emulator: list, open-at-highlight (shaded) and return, popup Copy /
  Share / Highlight, new highlight listed, Delete with confirmation. Found:
  Home dead and strip blank on the single-highlight view (it was opened
  over the list); now an ordinary screen with its own history entry.
- SD card backed up in full before each run and restored by exact diff.
- 1,998 PC tests pass; clipping selection test passes in both builds.
  default 5,454,749 B (symbols identical to 73460e63); x4pro 5,981,778 B
  (+17,700 B), RAM unchanged.

## 2026-12-17 (pim-apps-ui group 27 part 1: Books, Library, Bookmarks)

- Owner: "do 27 now". Split into part 1 (27.1-27.3) and part 2 (27.4
  Highlights, 27.5 book selection popup). Built by a forked agent.
- Owner decisions: tapping a bookmark opens the book at it (pending
  ProgressChangeResult through goToReaderAt); OPDS browsing and Plugins
  become rows on Books (CrossPoint's home is no longer reached); leaving a
  book returns to where it was opened from.
- Review fixes: TXT covers as Home does, a failed cover recorded once,
  Loading popup, delete by index with confirmation, clamp of the new "t"
  time, pins dropped when recent rows fail, UTF-8-safe search title,
  Library search without the store, pure libraryOrder with a test.
- Emulator fixes: Library view labels were cut by page arrows (arrows
  removed; Earlier / N more rows); Home in the reader went to the Launcher
  (a forgetReturn call removed; pure returnsToMarked with a test); the
  Library listed /CrossPDA word lists (skip list entry must be lower
  case; new test target test/library_builder_pim).
- Mistake: an mtime-based cleanup after an emulator run deleted two
  existing .crosspoint/epub_* cache folders on the emulator SD card, losing
  the reading positions of two test books. Caches regenerate. Since then
  the whole .crosspoint is copied before runs and restored by exact diff.
- Not checked in the emulator: bookmark Delete and open-at-bookmark (no
  bookmarks on the test card) - device check for the owner.
- 1,991 PC tests pass. default 5,454,749 B (symbols identical to
  7eeace1e); x4pro 5,964,078 B (+22,344 B), RAM unchanged.

## 2026-12-17 (pim-apps-ui group 26: Launcher)

- Owner: "ok lets do 26". Built by a forked agent: Launcher pages of 12,
  the user's app order and hidden apps (Settings > Organiser > Launcher),
  action bar Previous / Resume / Search / Next.
- Emulator and review both found Next missing: every PIM screen reserved a
  slot for Back, leaving 3 for actions. Added `PimScreen::showsBack()`
  (false only for the Launcher) and a pure `actionBarLayout()` with a test.
- Review also: Back from Calendar/Contacts/Tasks/Notes went to page 1
  (now keeps the page); Home on the Launcher did nothing (now page 1);
  Library action removed (nothing sends it); doc and test gaps.
- Choices: Resume = Open reader; Settings can't be hidden; storage in
  area 4 (per device: X4 and X4 Pro have different apps).
- Emulator: hide (Books) and reorder (Notes up) followed by the Launcher;
  bar correct; Back from Calendar returns to the Launcher.
- 1,977 PC tests pass. default 5,454,749 B (unchanged; only PIM files and
  a STR_PIM_ label changed); x4pro 5,941,734 B (+3,552 B), RAM +16 B.

## 2026-12-17 (pim-apps-ui group 25: Settings and button gestures)

- Built by a forked agent under the owner's "groups 24 and 25" approval.
  Settings tree per D40, Agenda view fixed list (finishes the group 24
  carry-overs), CrossPoint list screens in the organiser look with a Back
  row, organiser button lists per D40, Home double tap.
- Emulator found the Back row missing: on touch boards
  `UITheme::getMetrics()` sets `buttonHintsHeight` to 0, so the footer
  was 0 px tall. Fixed with a fixed 48 px band reserved by
  `UiListActivity`; its tap area starts 12 px down so the last list row
  is not read as Back.
- Review (one round), blocking: Home double tap alone was never saved
  (setNavigation's unchanged check); Launcher Library/Search did nothing
  (cases removed from runButtonAction). Also fixed: Power Next page needed
  double click on; Confirm made Home taps wait 350 ms; format (clang-format
  lives only in .venv, so an earlier run did nothing).
- Owner decisions: remove Quick note, keep New note; hide Toggle
  frontlight on boards without one; keep the reader's and organiser's Home
  pages separate.
- Default build checked byte for byte against e993cb2f in a worktree: only
  the version string (branch name) and build time differ.
- Fixed the 24.4 dates (work was 2026-12-16, first written as 12-17).
- 1,965 PC tests pass. default 5,454,749 B (unchanged); x4pro 5,938,182 B
  (+2,752 B), RAM unchanged.

## 2026-12-16 (pim-apps-ui 24.4: Agenda by category)

- Owner request 2026-12-16: filter the Agenda by category per kind, set in
  Settings. Owner answers: birthdays/anniversaries follow Contacts;
  Settings only, no quick filter on the Agenda.
- Planned as 24.4 / D41 and built by a forked agent (the first fork run
  stopped early thinking another agent had the work; re-sent).
- Review: one medium finding (a ticked tag that is not the canonical one
  of its case-insensitive name matched nothing) - fixed by reading IDs as
  canonical tags; also stale IDs dropped before a tick, a message at the
  16-category cap, format-doc note, subtask/anniversary tests.
- Emulator: 11-row Timeline page, Categories page, ticking (row reads the
  name), None shows every uncategorised task. An apparent bug ("h" showed
  nothing) was my misreading: no task in the test store has a category.
- 1,956 PC tests pass. default 5,454,749 B (unchanged); x4pro 5,935,430 B
  (+4,772 B), RAM +64 B (four filter lists in the static settings).

## 2026-12-16 (pim-apps-ui group 24: Agenda)

- Owner approved groups 24 and 25. Built by a forked agent, checked here:
  reading log (`PimReadingLog`, hook in `ReaderActivity` under
  CROSSPDA_PIM; default binary differs only in build time and hashes),
  `PimAgenda` day builder replacing PimToday/PimTimeline (38 old tests
  removed), `AgendaScreen` replacing TodayScreen, strip label Agenda.
- Review (one round): blocking - tasks used `tasksDueOn` per page, so
  floating tasks leaked onto every day and repeats onto every missed date;
  now the Calendar's `tasksDueBetween` rule. Also fixed: stale Now minute,
  a torn log line merging after a failed trim, part/anchor bits, Back after
  midnight, empty-day text, stale comments; Today > Widgets hidden.
- Owner decisions: undated undone tasks on today at Now; the reading log
  stays plain text and shows regardless of the private setting.
- Emulator: date, dummy weather, entries with icons on the line, reading
  entry, Later/Earlier, carried and undated tasks on today. My first
  "missing task" was the store's data (no due date), not a bug.
- Next (owner request 2026-12-16): Agenda category filters per kind, to be
  planned as 24.4 before group 25.
- 1,947 PC tests pass. default 5,454,749 B (unchanged); x4pro 5,930,658 B
  (-6,856 B), RAM +8 B.

## 2026-12-15 (pim-apps-ui group 23: Calendar)

- Owner approved group 23. Built by a forked agent, checked here: Calendar
  action bar Back/Previous/New/Next; title tap -> date picker (typed Go to
  and `PimScreen::typeDate` removed); Show... options moved to a new
  Settings > Organiser > Calendar page (area 8, no format change; the
  Calendar's own private toggle removed in favour of the global one);
  Tasks-mode Week grid as a list by date (`weekTaskPage`); dotted hour
  lines (`pim_text::drawRule`, dots aligned across columns).
- Review, nothing blocking. Fixed: blank empty Tasks lists ("No tasks
  here"), no feedback when the last view can't be hidden (new label),
  stale comments, view names moved to `pim_rows::calendarViewName`.
- Owner check: in the Tasks week list the selected day shows only when it
  has tasks, so New may add to a day that isn't visible.
- Emulator: action bar, title -> picker -> 14 Mar 2027, dotted lines,
  Tasks week list, Calendar settings page, empty week message.
- 1,957 PC tests pass. default 5,454,749 B (unchanged); x4pro 5,937,514 B
  (-1,196 B).

## 2026-12-15 (pim-apps-ui 22.4-22.5: Share and selection in views)

- Built by a forked agent, checked here. Share screen over the editor or a
  view; `PimShare` text rules; long-press selection in views.
- Review 1, blocking: anything above Share could replace the activity stack
  and lose the editor's unsaved text (Home, strip, links, pickers), and
  auto-sleep with Share or Look Up on top did the same. Fixed: "opened
  over" is inherited by every PimScreen pushed from one; leaving actions
  ignored; links disabled there; stack-wide `preventAutoSleep` and
  `blocksHome` (both inside CROSSPDA_PIM; default build unchanged).
- Owner decisions: Add to from a private item may go into any item; a tap
  while a word is selected only clears; Share only in item-text editors;
  drag handles and multi-line selection in views now (within one block).
- Review 2 fixed: a stuck drag after a long press on a handle, multi-piece
  lines in hit testing, a new subtask under a private parent treated as
  public while typing, UTF-8 span cuts, "..." of cut titles selectable;
  emulator: highlight gaps between words.
- Known limit: power-button or low-battery sleep with the editor open still
  loses unsaved text (as before group 22). Handle dragging needs a device
  check (the emulator driver can't drag).
- Emulator: view selection and extend, Share -> Task/Event -> New, Back to
  the editor with text intact, Home and strip blocked over Share, tap
  clears only, solid highlight band, Home ignored in the editor.
- 1,952 PC tests pass. default 5,454,749 B (unchanged); x4pro 5,938,710 B
  (+18,164 over 8be095ed), RAM unchanged.

## 2026-12-15 (pim-apps-ui 22.1-22.3: caret, actions bar, Look Up)

- Owner approved group 22. Built by a forked agent, checked here: tap
  places the caret (note view -> editor at the tapped byte, `noteSourceAtX`,
  `StyledDoc::posAtSource`), empty lines added below; five-slot actions bar;
  drawn Paste icon; Look Up via CrossPoint's dictionary screens.
- Review (one round), nothing blocking. Fixed: taps inside a written link
  went to its start (found by a new test), tap slack below the text, empty
  notes, Look Up copy capped at 256 B, one-line Look Up only on a word,
  suggestions recheck after an index build, stale comments.
- Owner decision: Look Up in private items doesn't write vocabulary history
  (`DictionaryWordSelectActivity::skipVocabulary()`, inside CROSSPDA_PIM;
  default build byte-identical).
- Emulator: caret placement, empty lines, word selection with handles,
  Copy then Paste icon. Look Up not checked (no dictionary on the card).
  A stray "9" once appeared on opening the editor; not reproduced and no
  code path found (likely the emulator driver). The organiser store had
  been changed by the owner's own testing at 10:53; saved first as
  `records-1.log.12-15` in the scratchpad backup and restored after.
- 1,933 PC tests pass. default 5,454,749 B (unchanged); x4pro 5,920,546 B
  (+3,344).

## 2026-12-15 (pim-apps-ui 21.4-21.6: labelled views, Details, index)

- Built by a forked agent, checked here. Shared view paging
  (`PimViewPages`: pages by height and the 26-tap budget, note wrapping);
  labelled task/event/contact views, tap a line to edit; weekday repeat
  ("Every X day", BYDAY); Event time popup; contact field list and letter
  index; No year key (`PimDateEntry::startingDateDigits`, `datePatternRest`).
- Review (one round): blocking - moving a weekday series kept BYDAY while
  dates shifted (now rotated, tested). Also fixed: a start on an unticked
  day vanished (moved to the first ticked day), contacts group lost on
  Back, silent 400-line cut, rows under 48 px, stale D26/D27/D30 text.
  Emulator found: No year hint and held look on open (the SDK keyboard
  ignores `KeyboardKey::state`; `selectedIndex` is used), the picker
  opening at the series start, and an MSVC lambda return-type error.
- Owner decisions: 13 index cells at 48 px (last "YZ#"); accented Latin
  initials fold to their letter; Skip missed date in task Details; the
  label stays "Every X day".
- 1,926 PC tests pass. default 5,454,749 B (unchanged); x4pro 5,917,202 B
  (+9,488 over 1fb64882), static RAM unchanged.

## 2026-12-15 (pim-apps-ui 21.1-21.3: categories, Move, Link New/Existing)

- Built by a forked agent, checked here. Categories in every app use the
  store's tags (no format change): `lib/PimUi` `PimCategories` (matching,
  paging, search, subtask cascade), per-app filters in `PimService` (RAM
  only, Contacts/Tasks/Notes; +96 B static RAM on x4pro), `CategoryScreen`
  with search. Notes title row: Notebooks button + filter. Details: Move
  (Move to notebook, New notebook) and Category in every app; "Also a" and
  the Notebook line gone. Link = New / Existing; Add note and the D32 link
  actions removed (26 labels). Long press on a linked row: Modify link.
- Review (one round), nothing blocking. Fixed: long press only worked on
  views with links (now a long press with no action acts as a tap); New
  notebook made duplicates; stale design banners and spec lines.
- Owner decisions: Category also on notes and contacts; Move for every
  app; subtasks follow the parent's category; year-less contact dates in
  year-month-day order get a "No year" key (planned for 21.6). Not done:
  Modify link from the "N more" popup (popups have no long press).
- Emulator: Tasks filter, Notes title row, note Details, Link New/Existing,
  Modify link and Edit link, hold-as-tap. 1,905 PC tests pass. default
  5,454,749 B (same as f855a671; group 20's +8 B was not organiser code);
  x4pro 5,907,714 B (+5,160).

## 2026-12-14 (pim-apps-ui group 20: fields and the date picker)

- Owner choices this session: build groups 20 and 21; the fixed X4/X3 4 KB
  budget is dropped (still measure and report every `default` change).
- Built by a forked agent, checked here. `PimEditorActivity` one-line mode
  gains a field kind (Text, Email, Phone, Date): a 4x4 number pad for
  phones and dates, Paste filtered to what the pad allows. `PimDateEntry`
  fills the date-order pattern and refuses impossible digits as typed;
  `PimEmailSuggest` offers @, then .co.uk/.com/.mail and more after the
  first dot; `PimDatePicker` + `DatePickerScreen` (years, months, day grid,
  Other... years popup), not wired yet.
- Review (one round), nothing blocking. Fixed: a year-less date in
  year-month-day order filled the year slot; two titles kept as raw
  pointers to stack text (one older, in typeDate's handler); 29 Feb in a
  common year refused at the last digit; grey pattern hint; endings in the
  owner's order and case-insensitive; Space key label. Also fixed the
  emulator link (dev weather flag now set in `PimWeather.h`).
- Open: year-less contact dates in year-month-day order (owner question).
  default +8 B unexplained (no organiser code reaches it).
- Emulator: phone pad, birthday pad with grey hint, email suggestions.
  1,900 PC tests pass. default 5,454,757 B (+8); x4pro 5,902,554 B (+3,048).

## 2026-12-14 (pim-apps-ui group 19: the owner review's quick fixes)

- Built by a forked agent, checked here. 19.1 dummy weather: emulator
  builds (`CROSSPDA_DEV_WEATHER`, on through `CROSSPOINT_EMULATOR`) load
  `/CrossPDA/dev/forecast.json`, shifted to start today, into each saved
  place's cache; sample file `test/pim_ui/weather/dev-forecast.json`. 19.2
  templates removed (area 9 tag 1 retired; New acts at once; Calendar Tasks
  mode keeps To-do / Floating). 19.3 Calculator Copy puts the result on the
  clipboard, keys outlined. 19.4 Clock titles World clock, Stopwatch,
  Timer, Alarm. 19.5 audit: missing paging only in the event and task views
  (notes cut at 3 lines, subtasks by side buttons): deferred to 21.4-21.5.
- Review (one), nothing blocking. Fixed: the dev weather no longer writes
  the cache while a weather job runs; `shiftForecastToDate` only in dev
  builds (nm confirms); README; stale comments; "superseded by D40" notes.
- Emulator (store and card restored): dummy week for a test place;
  Clock titles; Calculator outlines and Copy; Tasks New opens the keyboard.
- 1,879 PC tests pass. default 5,454,749 B (unchanged); x4pro 5,899,506 B
  (-11,540 B, mostly templates).

## 2026-12-14 (news-reader 1.1: label build gate)

- Owner approved "Label gate, then group 19". Built by a forked agent,
  checked here: `scripts/gen_i18n.py` wraps `STR_PIM_*` keys in
  `#if CROSSPDA_PIM` and `STR_NEWS_*` in `#if CROSSPDA_NEWS` (nested), placed
  last in the enum, text blobs and offset tables, so one generated output
  serves every env. A prefix rule, not a YAML mark (D10 updated): no YAML
  change, and an unguarded use in shared code fails the X4/X3 build.
- 309 organiser labels gated. default 5,480,861 -> 5,454,749 B (-26,112 B,
  RAM unchanged); x4pro unchanged at 5,911,046 B.
- Review (one), nothing blocking. Fixed here: the new
  `test/test_i18n_build_gates.py` (6 tests) added to CI; the gate described
  in the translation workflow rule, docs/i18n.md and the architecture doc.
- The scratchpad was cleared by the system; build and emulator helper
  scripts were rebuilt from the session log; the emulator store had been
  changed after the last restore (13 Dec 20:36, likely the owner's testing)
  and was backed up as found.
- Open for the owner: how to count the X4/X3 4 KB budget now that labels
  cost nothing there.

## 2026-12-14 (planned: the owner's UI review, pim-apps-ui groups 19-29, D40)

- The owner reviewed the whole interface of the latest build and wrote
  `docs/owner-ui-review-2026-12-14.txt` (about 18 KB): Notes, Contacts, Tasks and Calendar Details
  menus and views with field labels; categories; links (Modify link);
  number pads, an email suggester and a date picker; selection actions;
  Agenda replacing Today; Calendar Previous/New/Next; a new Settings tree
  and button gesture lists; a paged, user-arranged Launcher; Books,
  Library, Bookmarks, Highlights and the reading menu redone in the
  organiser's style; templates removed; Calculator, Clock and file manager
  fixes; dummy weather for testing.
- Owner answers (three rounds): strip actions plus a Paste icon (long press
  on a space shows Paste); books get a popup with Copy, Share, Highlight,
  Look Up; categories in all four apps; "Highlights to Notebook" kept;
  Details lose "Also a" but keep Copy everywhere; strip order Agenda,
  Calendar, Contacts, Tasks, Notes; the books redesign and moving files are
  X4 Pro only; long screens page with Previous/Next; New Notebook moves the
  note; Calendar Go to by tapping the title date; Agenda stays the Home hold
  default; reading bar Back, Bookmark, Font, Menu with Index in Menu; book
  Share > New event/contact opens the editor and Back returns to the page;
  Quick note kept, Jump to today dropped.
- Written by a forked agent; a read-only coverage check against the review
  found 4 gaps, 6 unmarked extensions and 5 contradictions, all fixed or
  marked as assumptions/defaults in D40. Not approved to build.

## 2026-12-13 (planned: news reader, openspec change news-reader)

- Owner asked whether chrisdiana/crosspoint-reader-rss (MIT; RSS reader and
  Elk JavaScript apps, 15 commits on a CrossPoint 640 commits behind) could
  be folded in, with updates over Wi-Fi in the background or from the
  desktop or phone app. Owner direction: CrossPDA is to be a full
  alternative to CrossPoint; CrossPoint's "no PDA, no RSS" scope doesn't
  apply (recorded in memory).
- Planned as a new change `news-reader` (proposal, design D1-D11, specs
  news-feeds, news-reading, news-background, tasks 1.1-5.2): port the
  parser and article extractor; articles written as EPUBs in
  `/News/<feed>/` so the normal reader shows them; feeds on the device, the
  web UI or OPML; refresh on demand, on the way into sleep (after book sync
  and weather), then an optional timed wake after a battery measurement;
  desktop/Android hub News plugin later (plus an optional desktop script);
  Elk scripting not ported. X4/X3: code under `CROSSPDA_NEWS`; first task is
  a label build gate, since about 15 labels would cost about 1.3 KB on X4/X3
  with 250 B left.
- Not approved to build.

## 2026-12-13 (planned: selection popup, Look Up and Share, group 18)

- Owner asked whether a long press could look a word up anywhere, then for
  a popup on a selection (Cut, Copy, Look Up, Share) and Paste as a
  clipboard icon in the suggestion strip instead of a word slot. Planned
  only (owner: "Just plan it"); not approved to build.
- Owner choices: Share is Note, Task, Event, Contact, then New or Add to;
  it works in the note editor, item views and books; in books Share, Note
  is New / Add to like everywhere else (13.1's Notes button and its
  one-note-per-book setting go); after New, notes and tasks stay with
  "Done", events and contacts open in their editor.
- Plan: pim-text-entry "Selection actions" and a Paste-icon line in "Copy
  and paste"; reader-to-notes amended (New or Add to replaces the
  one-note-per-book setting); design D39; tasks 18.1-18.5. X4/X3: about
  two new labels (Share, Add to), about 168 B of the 250 B left.

## 2026-12-13 (17.2 copy and paste: books and single-line fields)

- Built by a forked agent, checked here. Reader selection bar: a 5th button,
  Copy, after Notes (organiser builds only; X4/X3 unchanged); copies the
  same text as Notes and shows "Done". Single-line fields: a long press
  shows Copy (whole field) and Paste (`pim::ui::pasteSingleLine`).
- Decided: rather than hook CrossPoint's shared keyboard, the organiser
  fields that used it (search, owner info, alarm label, place rename) moved
  to the organiser editor's title mode. The last three now get typing aids
  (capital at the start, suggestions); search keeps them off. Date fields,
  the PIN pad and CrossPoint's own fields (Wi-Fi, OPDS) get no Paste. The
  suggestion band is kept in title mode too (64 px less text in fields
  without typing aids).
- Review (one), nothing blocking. Fixed here: stale comments, a trailing
  line break no longer leaves a space (new test).
- Emulator (store restored): Copy on a word in "My Clippings" showed
  "Done"; Paste into a new task's title and into Search; the search ran.
  Not checked: a long language's labels in the 5-button bar, landscape.
- 1,883 PC tests pass; clipping test passes. default 5,480,861 B (0 B);
  x4pro 5,911,046 B (+360 B).

## 2026-12-12 (17.1 copy and paste: clipboard, note editor, Details)

- Owner asked for Android-style copy and paste. Choices: RAM only (cleared
  on sleep or restart); all four places (books, note editor, whole-text Copy
  in Details, single-line fields); plan first, then build. Planned as group
  17 (spec "Copy and paste" in pim-text-entry, D38), committed d5be3ef3.
- 17.1 built by a forked agent, checked here: clipboard in `PimService`
  (PSRAM, 64 KB, cut between characters); Copy/Cut/Paste in the editor's
  suggestion bar; Copy in Details for notes, tasks, events and contacts
  (title, blank line, body; contacts as name and `Label: value` lines).
- Two read-only reviews. Fixed: paste was quadratic (now one splice and one
  reindex; 1.7 ms on the PC for 65 KB at the top of a 200 KB note), a paste
  could stop partway silently (lines that can't go in are skipped), private
  text stayed on the clipboard (now cleared when private items are hidden
  and on the PIN lock), editor and Details Copy differed (one shared path),
  Cut over 64 KB could lose text (now refused), the PSRAM check missed the
  line table and caret line, a stray list mark at the end of a selection.
- Decided: the Details line reuses "Copy" instead of adding "Copy text"; the
  confirmation stays the existing modal message (no toast exists); the
  editor always keeps the suggestion bar's space.
- Emulator (store restored): Details Copy then Paste into a new note gave
  title, blank line, body; select a word, Cut, Paste elsewhere.
- 1,877 PC tests pass; clipping test passes. default 5,480,861 B (+160 B,
  3 strings; 250 B of the 4 KB left); x4pro 5,910,686 B (+5,612 B).

## 2026-12-12 (navigation: Home is the Launcher, Today in the strip)

- Owner: the X4's physical Home button is how they go home, so Home means
  the Launcher; the app strip's first slot becomes Today instead of Home.
  Choices: remove the Home screen setting; Home hold defaults to Today
  (tap = Launcher; both remappable); same routine. Specs pim-home and
  pim-navigation amended ("The Launcher is the home screen", strip slots
  Today, Calendar, Contacts, Tasks, Notes, new defaults); proposal, D3 and
  pim-timeline wording updated.
- Built by a forked agent, checked here: `AppSlot::Home` renamed Today,
  `highlightsAppSlot()` (only Today highlights the first slot), the Launcher
  always the home activity, `openLauncher()`, button defaults without a
  home argument, `HomeScreen` and its row removed, area 3 tag 1 retired
  (ignored on read, not written), two strings removed.
- Review (one), nothing blocking; stale comments and docs fixed here.
  Accepted: Today, the Launcher and the screens opened from it share the
  Today slot, so moving between them is not an app switch for the refresh
  policy (as before).
- Emulator (store restored; it had drifted from the backup before this
  test, cause unknown): start on the Launcher with Back greyed; Today slot
  opens Today highlighted; Back to the Launcher; Home tap from Notes to the
  Launcher; Home hold to Today; no Home screen row in System.
- 1,855 PC tests pass. default 5,480,701 B (−160 B; 410 B of the 4 KB
  left); x4pro 5,905,074 B.

## 2026-12-12 (13.2 reworked: one reading status bar, top or bottom)

- Owner, after 13.2 was pushed: for consistency, one status bar while
  reading, at the top or bottom by the user's choice, carrying the reader
  bar's information and the time. Choices: one bar (remove the separate
  strip), no date and no marks in it, the clock updating every minute, same
  routine. Spec "One status bar while reading, at the top or bottom"
  replaces "Status strip while reading"; D8, tasks 13.2 and the proposal
  updated.
- Built by a forked agent, checked here: the strip, its settings page, RTC
  copy and label removed; Settings > Reader > "Status Bar Position" (Bottom
  or Top, existing labels; area 2 tag 7 redefined as 0/1, never shipped);
  at Top the bar's lane moves to the top margin with the page height
  unchanged, so no relayout and the section cache stays valid;
  `statusBarTopShift()` at every top-margin use; `refreshPimBar` updates
  CrossPoint's bar clock each minute.
- Review (one), nothing blocking; fixed: the auto page turn title at Top
  was drawn above the page; a wrong sentence in the record format doc.
- Emulator (store backed up and restored): the row, Clock: Right, Top puts
  the bar at the top with nothing at the bottom and the same page count,
  the clock moved 22:34 to 22:35 without a page turn, a long press at Top
  selects the pressed word.
- 1,854 PC tests and the clipping selection test pass. default 5,480,861 B
  (−8 B; 250 B of the 4 KB left); x4pro 5,905,466 B.

## 2026-12-12 (pim-apps-ui 13.2: the reading status strip)

- Owner: the strip is optional, takes its space from the page, and the user
  chooses what it shows (spec amended); the clock must update every minute
  even without a page turn (after first choosing page-turn-only).
- Built by a forked agent, checked here: `PimStripDraw.*` (shared with the
  organiser screens), `PimReaderStrip.*`, `stripHeight()` at every top
  margin in the EPUB reader, Settings > Reader page, area 2 tag 7, the date
  in CrossPoint's header clock.
- Reviews (two), nothing blocking after fixes: per-minute window pushes on
  grey or night pages would refresh the whole panel in black and white (now
  a normal page redraw on those pages); no pushes over end-of-book or stale
  buffers; relayout moved into `renderBook`; "Hide battery %: In reader";
  header date and time from one clock; store `opened` set under the lock;
  long press in the strip ignored; more tests.
- A "rows don't respond" problem seen in the emulator was taps dropped by
  the emulator driver; with a debug line the taps reached the rows and the
  popups worked (debug line removed).
- Emulator (store backed up and restored): the strip over the text, tap
  opens the control centre, Off gives the space back, time only, the time
  moved 22:08 to 22:09 without a page turn.
- 1,862 PC tests and the clipping selection test pass. default 5,480,869 B
  (+168, 1 string; 242 B of the 4 KB left); x4pro 5,906,126 B.
- Group 13 is done.

## 2026-12-12 (pim-apps-ui 13.1: Send to Notes)

- Owner: group 13 next, same routine. Highlights in one note per book are
  the quote plus a chapter line each time. The reading status strip (13.2)
  must be optional, take its space from the page, and let the user choose
  what it shows.
- Built by a forked agent, checked here: a 4th "Notes" selection button in
  the reader (organiser builds only), `PimHighlights.*` in `lib/PimUi`,
  settings for one note per book or per highlight and the notebook.
- Reviews (two), nothing blocking; fixed: the source line named the author
  as the book; book text taught the keyboard; Joplin put the chapter inside
  the quote; Markdown markers in book text; untidy metadata; a book with no
  title; the notebook picker's "None" now reads "Default".
- Kept and recorded in D18: the label "Notes", send order rather than book
  order (spec amended), finding the note by title and path, no clipping.
- Emulator (store backed up and restored): long press, Notes, the page
  stays; a note "en-US" with the quote and chapter; a second word appended
  to the same note; the note view says "From the book en-US".
- 1,850 PC tests and the clipping selection test pass. default 5,480,701 B
  (+360, 4 strings; 410 B of the 4 KB left); x4pro 5,903,878 B.

## 2026-12-12 (pim-apps-ui 14.1: Calculator; 7.5 skipped)

- Owner: skip 7.5 (Bluetooth keyboard) until hardware check 1.2 is done on
  the X4 Pro; do group 14 next, same routine.
- Owner choices: sums as typed (2 + 3 × 4 = 20); pocket-calculator %.
- Built by a forked agent, checked here: `PimCalculator.*` engine,
  `CalculatorScreen`, settings area 12 (memory, shown number), Copy to note.
- Reviews (two), nothing blocking; fixed: % with + or − left float residue;
  ± before a number did nothing; Copy could write "12." or "-0"; a new note
  showed the number as title and body; the pressed key stayed shaded; more
  tests of the saved bytes and edge cases.
- Emulator (store backed up and restored): 12 × 8.50 = 102, M mark; copied
  into Shopping list as "\n102"; memory and the shown number survive sleep;
  a new note titled "2.5" with no repeat; key shading clears.
- 1,829 PC tests pass. default 5,480,341 B (+168, 3 strings; 770 B of the
  4 KB left); x4pro 5,897,738 B.
- Group 14 is done.

## 2026-12-12 (pim-apps-ui 11.2: lock on wake and owner information)

- Built by a forked agent in two passes, checked here: lock on wake (the
  PIN pad first, whole device), owner information on every sleep screen
  and the lock screen, the SD-card note on the Security page, the
  wrong-PIN wait kept across sleep in RTC memory.
- Owner: owner box at the bottom centre.
- Fixed here: X4/X3 grew 254 B of code from two refactors in shared code
  (`routeWake`, `renderSleepScreen`); forced inline, now 20 B smaller than
  before, so 11.2 costs X4/X3 only its 3 labels (+324 B, 938 B left).
- Reviews (two), nothing blocking; fixed: the lock was armed only at the
  next sleep; an event snooze saved its title; the owner box refresh could
  band the sleep image; the store opened before the splash; a silent
  reboot or late store open could skip the lock; owner info missing on the
  lock screen; status marks on it; sleeping from it lost the book.
- Emulator (store backed up and restored): Security rows; owner text on the
  sleep screen; the PIN pad first on wake and on a cold boot (465 ms after
  boot), not escaped by Back, a status-bar tap or holding Home; the PIN
  opens Today. The emulator restarts on wake, so the timed rules need the
  device.
- 1,809 PC tests pass. Sizes: default 5,480,173 B, x4pro 5,887,918 B.
- Group 11 is done.

## 2026-12-12 (pim-apps-ui 11.1: PIN and private items)

- Owner chose group 11 next, same way as before.
- Built by a forked agent in two passes, checked here: the PIN (salted
  PBKDF2-SHA256) set, changed and removed from Settings > Organiser >
  Security; a PIN pad; private items hidden by one filter in the store;
  Private in Details; a private row in Calendar > Show...; the lock mark.
- Owner: clear pad titles (3 labels); keep the wrong-PIN wait across sleep
  (with 11.2); with no PIN private items show; subtasks of a private task
  are private.
- Reviews (two), fixed: changed dates of a series stayed visible when the
  series went private; a snooze stored the private title; the Quick Resume
  sleep frame could show a private record; notebook delete and note order
  ignored hidden items (now a `Hidden` enum: UI skips, writes include); an
  unreadable PIN field was dropped (now kept, fails closed); the wait
  redrew every second; Back could land on a hidden record.
- Fixed here: the emulator build (its mbedTLS stand-in has no PBKDF2; the
  portable code is used there).
- Emulator (store backed up and restored): set PIN with a mismatch then a
  match; a private note hidden; wrong and right PIN; lock mark; hidden after
  restart; Remove PIN shows it again.
- 1,801 PC tests pass. Sizes: default 5,479,849 B (+488; 2,834 B of the
  4 KB used), x4pro 5,881,898 B.
- Open: measure the PIN hash time on the S3 (logged).

## 2026-12-12 (pim-apps-ui 10.5: zoned events in device time)

- New task from the owner's choice during 10.3. Built by a forked agent in
  two passes, checked here: events with a known time zone show in device
  time on the calendar, Today, timeline, rain warnings and event view; the
  event view adds the own-zone time when it differs; editing stays in the
  event's zone, with the zone named in the Date and Time menus.
- Reviews (two), fixed: the event view's weather used an uninitialised
  time (a shadowed variable; the firmware build has no -Wshadow); opening by
  device date could pick the wrong occurrence in the US/EU gap weeks (now
  opened by the stored date); a zone line on events in the device's own
  zone; "Today" in the Date menu used the device's day.
- Emulator (store backed up and restored): 09:00 New York at 14:00 on a UTC
  reader; 21:00 New York on Sunday 02:00 with "21:00-21:30 Sat 12 Dec New
  York / Toronto"; Lisbon with no zone line; Date menu named the zone and
  Tomorrow moved the event to Sunday in New York.
- 1,791 PC tests pass. Sizes: default 5,479,361 B (unchanged), x4pro
  5,870,150 B.
- Group 10 is done except 10.4 (device; needs hardware check 1.1).

## 2026-12-12 (pim-apps-ui 10.3: the wake scheduler)

- Built by a forked agent in two passes, checked here: `PimWake.*` (next
  wake from event alarms, alarm clock, timer and snooze; the hop plan),
  `PimIanaZones.*` (238 IANA names to table indexes, with its generator),
  event alarm notices on any organiser screen while awake.
- Owner: zoned events shown in device time everywhere (new task 10.5);
  alarms more than 28 days before an event ring 28 days before.
- Reviews (two), fixed: the alarm a timed wake is for would be skipped as
  past (`seedCursors` for 10.4, with catch-up limits); the cache ignored a
  device zone change; an import could ring a burst of past alarms; the
  zoneinfo test would break CI on tzdata updates (now opt-in); the map
  moved to its own file. Specs amended: popup notices with Done and Snooze,
  one snooze slot, all-day alarms from 00:00, the 28-day limit, no screen
  for setting event alarms; D15's hop count is 4 for 8 hours.
- Found: tzdata 2026f has Vancouver at UTC-7 all year from November 2026;
  CrossPoint's table still pairs it with Los Angeles (also Edmonton,
  Winnipeg). Left floating in the map; an upstream matter.
- Emulator (store backed up and restored): a 5-minute event alarm rang on
  Notes, before and after the rework; not again after a restart.
- 1,772 PC tests pass (one opt-in skipped). Sizes: default 5,479,361 B
  (unchanged), x4pro 5,863,638 B.

## 2026-12-12 (pim-apps-ui 10.2: the Clock app)

- Built by a forked agent in three passes, checked here: World, Stopwatch,
  Timer and Alarms; the device zone as a `ZoneTime` (no global TZ in the
  organiser); clock settings in areas 6 (places, alarms, recent lengths)
  and 11 (running state, device only); a 64 px digit font.
- Owner: Custom timer length; snooze stays 5 min; notices on any organiser
  screen; generate the digit font.
- Reviews (two), fixed: two alarms at one time rang once; a notice could
  replace an open popup; place indexes not range-checked; running state in
  the alarm record (would conflict once synced); a failed save reopened the
  notice each second; per-second pushes made later taps flash; the alarm
  mark was never set; timer clamps; a GCC false warning silenced with a
  narrow pragma instead of a template.
- Emulator (store backed up and restored): world clock New York -5 h,
  Honolulu -10 h; stopwatch kept running away from Clock; Custom 0 h 1 min
  timer; timer and alarm notices on Notes; one-time alarm turned off; alarm
  mark. Found and fixed: Next enabled on the first World frame.
- 1,753 PC tests pass. Sizes: default 5,479,361 B (+308; 2,346 B of the
  4 KB used), x4pro 5,853,986 B.
- Open: 10.3 wake scheduler; IANA-name map for event zones (D19); notices
  at boot and kept for the Now block (10.4).

## 2026-12-12 (pim-apps-ui 10.1: time zone evaluator)

- Owner chose group 10 next, same way as before.
- 10.1, built by a forked agent and checked here: `lib/PimUi`
  `PimTimeZone.*` reads POSIX TZ rules and converts times without the
  global TZ. Tests compare every `Timezones.cpp` zone with the C library
  every half hour of 2026-2027 (0.14 s, no differences).
- Reviews (two): nothing blocking. Fixed here: a test that could leave TZ
  changed or pass with no zones; added Jerusalem and negative-time cases.
  Recorded in D19 for 10.2/10.3: events store IANA names, so a name-to-table
  map is needed; the device zone should use `ZoneTime` instead of the
  global TZ.
- 1,740 PC tests pass. Sizes unchanged (nothing calls it yet).

## 2026-12-12 (pim-apps-ui 9.3: the weather screens)

- Built by a forked agent, checked here: the Weather app (Today, Day,
  Week, Details, place chip), weather on Calendar headers and Week boxes,
  the event view and Today (widget with age and rain warnings, timeline
  headers), and Settings > Organiser > Weather.
- Owner: budget raised to 4 KB (9.3's labels cost X4/X3 512 B; 2,038 B
  used); rain text "Dry" / "Rain from 10:00" / "Rain from 15:00 until
  19:00", on the hour.
- Reviews (two) fixed: no age on the widget; event view and warnings using
  different hours; Back from Details losing the page; busy Week boxes
  losing weather; "Update" as a settings label (now "Refresh
  Frequency"); icons copied per file.
- Emulator, with a saved place and a made-up forecast from
  `make_cache.py` (store backed up first and restored after): Now, Day,
  Week, Details, Calendar boxes and week grid, Today widget and headers.
  Found and fixed here: Week rows cut the high/low, then the day ("Mon
  …"), as the columns were sized from English samples; the week grid
  header lost the day's number on days with weather.
- 1,732 PC tests pass. Sizes: default 5,479,053 B, x4pro 5,819,330 B.
- Open: 9.4 device check (real fetch, heap, stack, timing); Current
  location from a hub (no hub yet); a real Open-Meteo reply as a fixture.

## 2026-12-12 (pim-apps-ui 9.2: weather fetching at sleep, place search)

- Built by a forked agent, checked here. Weather settings in area 5 (source,
  stale hours, places, default, two thresholds, units; all synced, owner).
  Settings > Organiser > Weather: place search (Open-Meteo geocoding),
  saved places (Default, Up, Down, Rename, Delete), Update.
- First design fetched in the background after wake. Reviews found it could
  run alongside sleep's sync and other Wi-Fi screens (two TLS sessions can
  exhaust memory; it could turn Wi-Fi off under them) and that the 20 s
  limit was not enforced. Owner chose to fetch on the way into sleep
  instead (spec and D14 changed); Update and search run only while the
  weather screen is open and are cancelled on leaving it and at sleep.
- CrossPoint changes (watch list): the sleep join loop shared as
  `savedwifi::join`, and `FetchOptions` abort and timeout in
  `HttpDownloader`. +68 B on X4/X3 (budget: 1,526 B used, 522 B left).
- Owner choices: skip below 20% battery, fetch with the clock unset (the
  join sets it), units default to C and mph, the weather settings page
  comes with 9.3 reusing labels.
- Emulator (no Wi-Fi): the Weather page, search shows "Wi-Fi not
  connected" with no request, Back clears the search, sleep with no places
  fetches nothing. Not run anywhere: a real fetch (device check 9.4).
- 1,724 PC tests pass. Sizes: default 5,478,541 B, x4pro 5,792,890 B.

## 2026-12-11 (pim-apps-ui 9.1: weather parsing and cache)

- Owner chose group 9 next, same way as before (commit and push each task,
  stop after group 9).
- 9.1, built by a forked agent and checked here: `lib/PimUi` `PimWeather.*`,
  Open-Meteo parsing from memory into fixed-point hours and days, quick
  answers, rain warnings, and a versioned binary cache. Fixtures are
  hand-made (no network here); a real reply should be saved when one can be
  fetched.
- Owner choices: outdoor means an event with a location (spec changed from
  notebooks/tag); separate thresholds for warnings and wet hours; 7 days;
  hours in the device's zone for every place.
- My choices (D14): keep the body in PSRAM and parse it, because
  `HttpDownloader` delivers chunks; `timeformat=unixtime`; rain readings
  cover the hour before; Today's high from the daily maximum; cache named
  by rounded position.
- Reviews (two) fixed: a shrinking reallocate that could return null;
  repeated dates after clocks go forward; per-index array walks (quadratic);
  multi-day outdoor events warned only on their first day; hostile input
  limits; cache layout rules made exact.
- Found: an unguarded ArduinoJson user in `lib/PimUi` costs X4/X3 about
  750 B, so `PimWeather.cpp` is built only with `CROSSPDA_PIM`.
- 1,719 PC tests pass. Sizes: default 5,478,473 B (unchanged), x4pro
  5,763,642 B (+772 B, no caller yet).

## 2026-12-11 (pim-apps-ui 8.2: the Today screen; group 8 done)

- Built by a forked agent, checked here: `TodayScreen`, `lib/PimUi`
  `PimToday.*`, `PimRowText.*`. Now block is its own page; Earlier / Today
  / Later; entries open their record and Back returns to the same page.
- Owner choices: build every widget with data now; defaults Date, Continue
  reading, Calendar, Due tasks; settings in Organiser > Today (Widgets and
  Timeline sub-pages); Date widget without a clock (no per-minute redraw);
  icons mark row kinds instead of "Done"/"Note"/"Due" words; waking
  mid-book stays in the book (spec amended).
- Budget: 8.2's 12 labels cost X4/X3 1,008 B; the owner raised the
  small-device budget from 1 KB to 2 KB (1,458 B used).
- Reviews: two, then a follow-up. Fixed: per-minute rebuild reloading the
  book; Home slot doing nothing on timeline pages; capped "+N more"
  counts; stale date/minute after midnight; unbounded All-open list;
  setHome not saving timeline settings (8.1 bug); Continue reading now
  picks the same book as Books.
- Emulator: Now page, future and past pages with icons, open and Back,
  Home key and slot, filter off/on, widget reorder and back, both
  sub-pages. Now page 3 ms, timeline page under 1 ms (sample store).
- 1,702 PC tests pass. Sizes: default 5,478,473 B, x4pro 5,762,870 B.
- Open: a tapped pinned notebook changes Notes' current notebook; icons
  sit 20 px in from headings; device timing with 10,000 items (15.3).

## 2026-12-11 (pim-apps-ui 8.1: timeline page builder; small-device budget)

- Owner settled the flash rule: strict for X4/X3 (ESP32-C3) builds, a
  1 KB flash / 0 static RAM / 256 B temporary heap budget for organiser
  changes in total, recorded in HANDOVER.md; 16.5's 450 B and ~20 B heap
  accepted within it.
- 8.1: `pim::ui::buildTimelinePage()` (`lib/PimUi` `PimTimeline.*`),
  written by a forked agent and checked here. Windows of 7 days doubling
  to 56 after empty ones; only the nearest `maxRows` rows kept; anchors
  packed into `ScrollAnchor` (0 is Now). Timeline settings stored in area
  3, tags 3-11 (docs/pim-record-format.md). `yearlyDate()` now shared by
  the Calendar and the timeline.
- Owner choices: overdue tasks and missed repeating dates on today with
  their date; multi-day events on every day; a note that is a done task
  once (as a note if completed tasks are hidden); settings on the
  Organiser page (8.2).
- Reviews: two, then a follow-up. Fixed: a zero anchor opened 30 days back;
  the restore recipe could drop an entry; sparse pages scanned the store
  many times; dense windows could hold ~70 KB; duplicate birthday rules.
  Not done as asked: ties by title (kept by record ID so anchors survive
  renames). GCC 15 `-Wstringop-overflow` in `PimSettings.cpp` is older
  than this change (host build only).
- 1,690 PC tests pass. Sizes: x4pro 5,729,814 B (+1,100 B, settings code;
  the builder is linked from 8.2), default 5,477,465 B (unchanged).

## 2026-12-11 (pim-apps-ui 16.6: settings by what they affect)

- System (General) now lists Typing after Keyboard Layouts and Home
  screen, Date order, First day of week after Clock; Controls lists
  Organiser buttons after Home Button Gestures. The Organiser page keeps
  Row size, Full refresh and Templates; "Reader and device settings" is
  gone. The organiser rows' labels, popups and saving are shared static
  helpers on `PimSettingsScreen`.
- Emulator: System with the new rows; First day of week to Sun shown, then
  back to Mon; Typing opens and Back returns; Controls lists Organiser
  buttons, which opens its page; Organiser page with three rows. A stray
  tap set the language to Arabic: the rows re-translated, and English was
  restored.
- Review (2 reviewers covering the four areas, no blockers). Fixed: Typing
  had no fallback if Keyboard Layouts goes upstream; the choice popup's
  callback no longer wraps another `std::function` (a heap copy); an
  unused helper; stale design and HANDOVER text; the watch-list wording.
  Open: Home screen still offers only Today and Launcher (D37 names Books
  too); the emulator board has a Home key, so the no-Home-key placement of
  Organiser buttons (end of Controls) was not seen.
- After the fixes: Typing still after Keyboard Layouts; Date order changed
  to US (the status strip followed at once) and back.
- Sizes: x4pro 5,728,714 B, default 5,477,465 B.

## 2026-12-11 (pim-apps-ui 16.5: one Settings screen)

- CrossPoint's section logic (rows, toggles, popups, sub-screens) moved from
  `SettingsActivity` into `SettingsRows` in the same files, behind a
  `Host` interface, so the organiser can show the same rows (D37 says
  shared, not copied). Builds without the organiser behave as before.
- New `SettingsScreen` (top level: System, Display, Reader, Controls,
  Library, Connectivity, Organiser) and `SettingsSectionScreen` (a section
  or Controls group in the organiser's look). The Launcher tile and the
  reader's Settings both open it; the old organiser page is "Organiser".
- Emulator: top level from the Launcher and from the books home; System
  toggle saved to `settings.json` and back; Display popup (Refresh
  Frequency) saved and restored; Time to Sleep sub-screen returns with the
  new value (restored); Controls > Side buttons; Reader > Text Settings
  and back; Connectivity; Library; Organiser. After review: UI theme to
  Lyra and back from a section screen (frame redraws, taps still work),
  Refresh Library (index rebuilt, screen returns), Controls > Home Button
  Gestures and back. Every changed value was set back.
- Sizes: x4pro 5,727,306 B (CrossPoint's section list is no longer linked),
  default 5,477,481 B (+450 B, from the virtual `Host`; needs the owner's OK).
- Review (2 reviewers covering the four areas, no blockers). Fixed: values
  changed by a CrossPoint sub-screen stayed stale on return (ActivityManager
  redraws without `requestUpdate()`; the child's handler now marks the copy
  stale); a value refresh no longer drops taps; rows per page capped at 16
  (stack, tap budget); the checkbox helpers inline (default env 494 B to
  450 B); stale HANDOVER/design text.
- Open: Back from Settings opened in the reader goes to the organiser's
  home. Not checked in the emulator: the build without the organiser (the
  emulator runs the X4 Pro build), Wi-Fi restart into Network, UI font
  load failure, language change.

## 2026-12-11 (pim-apps-ui 16.4: link search screen)

- New `LinkSearchScreen`: a search row (tap to type; Back clears it), the
  Notes / Tasks / Events / Contacts tabs (only the needed tab for
  one-role actions), and the linkable items, recent first or matching the
  search, ten a page. It replaces the 40-item popups for Attach to a
  task/event, Link a contact, Add a contact, Link existing, Existing note
  and the Link picker's Search...; the picker's five recent items are gone.
- Emulator: Link picker without recent items; Attach to a task (tasks
  only), search "ts", tap links and returns; Search... with tabs; Contacts
  tab page 2 (Next greyed on the last page), a tap there links the right
  contact; Back clears a search, a second Back closes without linking.
  Not run separately: Add note > Existing note (same `chooseItem()` path).
- Review (2 reviewers covering the four areas, no blockers). Fixed: the
  search was capped at 200 hits before the tab's role filter
  (`linkableMatches()` now takes `roles`, PC-tested); row taps carry the
  whole list's index, so a tap during a page turn can't pick a row of the
  new page; stale HANDOVER/design text. Sizes: x4pro 5,727,402 B, default
  5,477,031 B.

## 2026-12-11 (pim-apps-ui 16.3: Week boxes layout)

- Week boxes lose the week-number box (the number is in the title). The
  first four days and the last three form two columns (portrait) or rows
  (landscape); today, when in the week, else the shown day, is twice the
  size of the others in its group.
- Review (2 reviewers covering the four areas, no blockers). Fixed: the
  big day followed the view's date, not today as the spec says; spec and
  D36 described landscape as "two rows of four"; stale D22 and HANDOVER
  text; added tests for today vs the shown day, a Sunday start and the
  107 px box (date, one line and "N more").

## 2026-12-11 (pim-apps-ui 16.1-16.2: Calendar Events / Tasks modes)

- The Calendar's notebook chip is now an Events / Tasks switch (saved,
  area 8 tag 6). Events mode has no tasks; Tasks mode has no events,
  birthdays or anniversaries, the Day view and Week grid lose their hours,
  and today lists every undone overdue task first, oldest first, marked
  with its due date (day number only in narrow Week grid columns and
  Month titles). New follows the mode and uses the default notebook;
  templates stay in Events mode (a task copy has no due date).
- `PimStore::tasksDueBetween()` now carries every undone non-repeating
  task, not only floating ones; only the Calendar calls it.
- Committed 16.1 and 16.2 together: the data source change is unusable
  without the switch.
- Review (4 reviewers, 1 round, no blockers). Fixed: the switch now
  changes in RAM even if its save fails; carried tasks marked in Week grid
  and Month; oldest first; stale comments and design/HANDOVER passages;
  spec states the repeating-task exception, the week number in the title
  and templates in Events mode only; a test for a done non-floating task.
- Open for the owner: "Floating to-do" now behaves like "To-do" in the
  Calendar (every overdue task is carried); search from the Calendar and a
  contact's New in the Calendar still assume events; Week grid task
  titles are cut short in 68 px columns. Device: redraw time with about
  1,000 overdue tasks.

## 2026-12-11 (owner review: suggestion bar fit, plan for group 16)

- Owner accepted 7.4. Fixed long suggestions being cut ("Challeng…" hid
  challenging and challenged): each word takes 14 pt, 12 pt or the 10 pt UI
  font, and only then loses its start, since the end tells similar words
  apart (`pim_text::fitWord`). Two reviews (correctness/embedded,
  architecture/docs), no blockers; the font list moved next to `fontFor`.
  Emulator checked; no OMIT_FONTS build exists to check.
- Planned group 16 from the owner's review (design D36, D37, specs updated):
  - Calendar: no notebook picker ("Why does a calendar have a notebook?");
    an Events / Tasks switch in its place. Events mode shows no tasks;
    Tasks mode shows tasks only, Day and Week grid without hours, and today
    gathers every undone overdue task in every view. New follows the mode.
  - Week boxes: no week-number box; two columns in date order with the
    shown day twice as tall (landscape: twice as wide in its row).
  - Linking: no recent items in the Link picker or Add note; a search
    screen with Notes/Tasks/Events/Contacts tabs (only the needed tab for
    one-role actions) replaces the 40-item popups.
  - Settings: one screen in the organiser's look for every section,
    reader and organiser, settings placed by what they affect (reverses
    the "don't change CrossPoint's settings screens" non-goal).
- Owner approved doing 16.1-16.6 in order, each committed and pushed.

## 2026-12-11 (pim-apps-ui 7.4: word suggestions and typing aids)

- Built the suggester, the suggestion bar, auto-capitalise and double-space
  full stop (design D12), with the Typing page in Organiser Settings and a
  Learned words list. All organiser text fields moved to the organiser's
  editor (Title mode), except search and typed dates; phone, email and
  postcode turn the aids off.
- Decided: the common-words list is binary-searched in the file instead of a
  two-letter prefix table (no memory held, no rebuild when a file changes).
- Review (4 reviewers, 2 rounds). Fixes: StarDict scan stopped before most
  prefixes; per-key card reads moved to a 250 ms typing pause; copies
  (changed occurrence, template) no longer count their source's words;
  word sources looked for again when an editor opens; shift kept after the
  symbols/language keys; failed accept restores the caret; full list no
  longer rewritten when nothing was learned; learned words saved before
  silent restarts and USB drive mode; doc corrections.
- Owner choices (asked this session): learned words written at most every
  5 minutes and before sleep (each write is the whole list, up to 150 KB of
  log); a private template's copies stay private; no suggestions with the
  caret inside a word.
- Checked: 1,659 host tests; both builds; emulator for the bar, capitals,
  learning, settings, US list, Title mode, Forget, mid-word, symbols.
- Open: device timing (lookup after a pause, tap loss during it, stack,
  sleep-time write); StarDict suggestions with a real dictionary; the
  emulator's Home key closing the editor also sends the note view Home
  (pre-existing, same in the reader's keyboard). Next: ask before 7.5.

## 2026-12-11 (pim-apps-ui 7.3: the word-list generator)

- The owner approved 7.3 and 7.4 ("yes continue").
- Added `tools/words/make_word_lists.py` with a README and
  `test/test_word_lists.py` (also in CI's unit-tests job). It runs SCOWLv2's
  `scowl word-list` (size 60, spelling B or A, variant level 1, no
  possessives, no special categories, no vulgar or offensive words) and adds
  wordfreq's English Zipf value x 100. `LICENSES.txt` copies SCOWL's notice
  and wordfreq's licence section with its citations.
- Owner choices: SCOWL size 60 (its checked default, about 90,000 words);
  commit only the script, not the generated lists.
- Review fixes: capitalised twins ("WHO", "May") get 0 so the lowercase word
  wins; wordfreq's citations kept; notice says how the data was changed;
  Python 3.10+; SCOWL arguments tested.
- Checked: real generation with SCOWL 2026.02.25 and wordfreq 3.1.1 (90,156
  British, 90,341 American words; sorted, one tab per line, no duplicates);
  "colour" is absent from en-US.
- Owner choices for 7.4, asked now: learned words are removed from a list in
  Settings; suggestions and auto-capitalise in all organiser fields (task,
  event and contact fields move to the organiser's editor); typing settings
  in Organiser Settings (area 7).

## 2026-12-10 (pim-apps-ui 7.2: the styled note editor)

- Built 7.2 on the 7.1 caret map. `PimEditorActivity` now has Title and Body
  modes; Body shows the Markdown formatted with markers hidden
  (`StyledTextArea`), with a formatting row, an empty suggestion space, long
  press to select a word and drag handles. New and Quick note use it (the
  first line becomes the title); the note title uses Title mode; Add a line,
  `kBodyEditMax` and the 300-byte new-note keyboard are gone.
- Owner choices (asked this session): new note = editor, first line is the
  title; note titles = editor, one line; lists behave as in a word processor
  (Enter continues, Enter on an empty item ends, Backspace removes the marker
  first); keep the 64 px suggestion space empty until 7.4.
- New library code: `PimStyledDoc` (document, line table, caret, selection),
  `PimStyledLayout` (the editor's own wrap, because the view's wrap collapses
  spaces and the caret must stand on each one), list/heading marker helpers,
  `advanceLineState`, `noteFromEditor`. `drawMarker` moved to `PimTextRender`.
- Reviews (correctness, architecture, embedded, docs) led to fixes: a caret
  move within a row is now pushed; dragging one handle past the other keeps
  the fixed end; Bold can be removed across code lines; `topRow` is clamped
  after an edit; a first line in code keeps the whole body; long-press word
  selection shares `wordAround` (keeps "don't" whole); a handle can't catch a
  format-row tap; `open()` refuses bodies over 900 KiB or that won't fit with
  their line table (a body of only line breaks could have aborted); the memory
  probe now counts string growth (doubling); `CROSSPDA_NO_DISPLAY_WINDOW`
  defined once. Not changed, with reasons: `wasScreenLongPress` (it cancels
  the keys' long presses too); a separate title activity (owner's choice).
- Left open (in HANDOVER): no host tests for `StyledTextArea`'s scroll/band
  maths; per-key line-table rescan and whole-body copies; handle drag, the
  Left/Right buttons and device timing need the X4 Pro.
- Checks: 1,641 PC tests pass; x4pro 5,697,938 B, default 5,476,183 B; the
  emulator checks listed in HANDOVER.

## 2026-12-10 (pim-apps-ui 7.1: the caret map for the styled editor)

- The owner approved 7.1 and 7.2 (7.3-7.4 later, after asking).
- `lib/PimUi` `PimStyledEdit.*` (design D10): the map between a line's
  visible text and its Markdown, and the edits the styled editor (7.2)
  will call. Each edit builds the new line, parses it back with the
  viewer's parser and keeps it only if it shows exactly the asked text,
  styles and line kind. This check is what keeps the run-edge cases (the
  design's "hardest screen" risk) from corrupting a body.
- Owner choices:
  - typed Markdown characters show as typed (a backslash is stored where
    they would format), so formatting comes from the buttons only;
  - an edit that must move markers may rewrite that one line's markers in
    one form (Joplin sees `__x__` become `**x**` on that line);
  - deleting or joining may open or close a code fence; the lines below
    then change, and the edit reports it.
- Other rules (from the spec): at a run's edge typed text joins the run
  whose style it takes; a space can't end a bold run, so it goes after the
  marker until more bold text follows; Bold acts on the word the caret is
  inside, and at a word's edge sets the style for the next typing.
- Parser fixes found by the tests: an escaped `\*` or `\</u>` could close
  a run (`*a\*` showed italic "a\"); now it can't. `\~` is an escape,
  so a typed `~~~` can be stored as text.
- Review fixes: fence edits (delete within or across lines changed lines
  below unchecked; Enter at a fence was refused); deleting a heading's
  first word was refused; underline on spaces couldn't be removed; one
  scratch parse per edit instead of one per try; a PSRAM check before
  each edit so a large line returns false instead of aborting; a
  quadratic escape check made linear; split rewrite shares the line
  writer; link names kept for 7.2's placeholders; fewer added
  backslashes. The follow-up review found that Enter inside code could
  open or close a fence, and spaces typed at a heading's start were
  dropped but reported as typed; both are now refused.
- Checks: 1,626 PC tests pass (27 new for 7.1, and new parser cases). A style
  change on a 100 KB line takes 6 ms on the PC. Firmware builds: x4pro
  5,675,746 B (+140 B, parser only; the library is linked from 7.2),
  default 5,475,903 B. Nothing to see on screen yet.
- Open: the time per key on the device for long single paragraphs is not
  measured; 7.2 should check it in the emulator and the owner on hardware.

## 2026-12-10 (pim-apps-ui 6.4: New from a template)

- New from a template (design D35). Owner choices:
  - a Templates row in Organiser Settings (the notebook picker with None;
    stored in a new settings area 9, `ItemSettings`, in the format doc);
  - New asks first, only when there are templates: the usual new item,
    then the templates. The spec's "From template" wording was changed to
    match;
  - an event template asks date then start, and keeps its length;
  - templates stay in the lists;
  - in a category-filtered Tasks list, a copy keeps the template's
    category, or else gets the shown one.
- `pim::ui::templatesFor()` / `newFromTemplate()` in lib/PimUi
  (`PimTemplates.*`), PC-tested: the spec scenario, an event's date and
  length, a subtask copy, nested subtasks.
- The copy follows the spec's list: no location, alarms, contact fields
  or repeat. A contact template gives only a name; widening that is a spec
  change for the owner.
- Review fixes:
  - the copy recursed with two Items per level and no depth limit, which
    could overflow the loop stack with a deep subtask chain. It is now
    breadth first from a queue;
  - the follow-up review found that the queue version linked the copy
    under its parent first, so New in the template's own view copied the
    copy, up to 100 items. It is now linked after the walk (host test
    `CopyUnderItsTemplate`);
  - the shown category was ignored (the owner chose the rule above);
  - an event view's New started the date question at today;
  - a store pointer was kept as the keyboard title;
  - "New subtask" label in Tasks; shared template labels for the Calendar;
    doc fixes (D13, D35, the format doc, the spec wording).
- Checks: 1,599 PC tests pass. x4pro 5,675,606 B (+10.8 KB), default
  5,475,903 B. Emulator checks:
  - the Templates row shows None, and Extra 02 is saved;
  - Tasks New with no templates opens the keyboard at once;
  - with template "tsp" (two subtasks) in Extra 02: the task view's New
    asks "New task / tsp", and the Tasks list New with tsp makes a copy in
    Inbox with its own two subtasks, leaving the template unchanged;
  - Calendar New lists the Football template; the date, then 14:00, gives
    Thu 10 Dec 14:00-15:30 with no repeat;
  - filtered by category "h", tsp's copy gets "h" and shows in the list;
  - New in the template's own view ("New subtask / tsp"), with tsp: one
    copy under the template, with exactly two subtasks.
  Not checked on hardware.
- Group 6 is done. Group 7 needs the owner's go-ahead.

## 2026-12-10 (pim-apps-ui 6.3: global search)

- Global search (design D34). Owner choices:
  - Search is the Launcher's fourth action (Back / Resume / Library /
    Search); the 12 tiles stay.
  - The Notes, Tasks and Contacts Search buttons, and the Search button
    action, search everything, with that app's group first.
  - Results are on their own screen (`SearchResultsScreen`). Back from an
    opened item returns to them.
  - The Link picker has "Search..." just above "New linked item...".
- Results: `pim::ui::searchRows()` puts the hits under Notes / Tasks /
  Events / Contacts headings. Title matches come first, and at most 200
  are listed. Search again replaces the results, so Back goes to where the
  search started. Picker matches come from `pim::ui::linkableMatches()`
  in PimLinks, which shares its rules with `linkableItems()`.
- Review fixes:
  - a page turn wiped the role listed first, which was kept in the history
    anchor. The query and role now live in `PimService`;
  - Back lost the page when it started with a heading, or came back one
    row off. A heading now saves the item under it, and the results
    restore page-aligned (`pageAnchor()`, `alignedPages()` in
    `PimListScreen`);
  - the heading could cut a UTF-8 character (now `shortTitle`);
  - the popup code was duplicated. It is now `showItemChoice()` and
    `linkHere()`, with one search keyboard (`askSearchText()`);
  - stale docs; the store's "off the UI task" note now points to D34.
- Checks: 1,594 PC tests pass (4 new). x4pro 5,664,798 B (+8.7 KB),
  default 5,475,743 B (5 strings). Emulator checks:
  - Launcher "fo" shows Notes and Events groups;
  - open a result and Back returns to it;
  - "plan fe" finds "Fencing plan" (words in any order);
  - from Tasks, "e" lists Tasks first, including after a page turn,
    opening an item and Back, and the same page comes back (pages 2 and 3);
  - Search again, then Back, goes to the Tasks list;
  - Link > Search... "suo" says "Nothing found.", and "fen" links the
    tapped match.
  Not checked: Search mapped to a hardware button; on hardware.
- Left open:
  - the search runs on the loop task, again on each Back. Time it in 8.1
    with bodies on the card;
  - one last search is kept, so Back to an older results screen shows the
    newer search.

## 2026-12-10 (pim-apps-ui 6.2: the complete Details menu)

- Every record view's Details: its own lines, then Link, "Notebook: <name>",
  "Also a..." and "Task / Event / Contact settings..." for each other role
  the item has. Design D33.
- Owner choices: "Also a..." as one line, then the four roles ticked
  ([x]/[  ]); a settings line per other role; the notebook picker screen
  (now with a record mode: no All, the record's notebook marked); Private
  moved to 11.1 with the PIN.
- The task, event and contact edits moved from their views into
  `PimRecordScreen` (`PimRecordSettings.cpp`, `PimRecordContact.cpp`), so
  every view offers them. Each edit reads the item when it starts; the
  contact view keeps no `card` copy.
- Review fixes:
  - the Custom labels menu pointed at freed strings;
  - task and contact fields edited from a repeating event's view asked
    "Only/All dates", and "Only" lost them. There are now two saves:
    `saveItem()` (the whole item) and the virtual `saveShown()` (asks
    which dates);
  - unticking Event on a repeating task with no due date failed silently.
    It now takes the event's start, and any failed save says "Not saved";
  - role settings are listed and run in one place (`addRoleSettings()`,
    `runPart()`);
  - the removal messages name every field that goes;
  - the notebook label falls back to the default notebook;
  - stale design notes fixed.
- Found while testing: a one-off event view kept the date it was opened
  on, so after Repeat the next date change moved the series without
  asking. A one-off event now shows its start.
- Checks: 1,590 PC tests pass. x4pro 5,656,094 B (+13.3 KB), default
  5,475,407 B (14 strings). Emulator checks:
  - Details on a note, task, event and contact view;
  - unticking Event, then Note (switches to the task view);
  - Priority from the note view, and Notebook moved to Extra 01;
  - Contact settings > Add phone from a task view;
  - Football: one-off Date > Tomorrow, then weekly, where Date asks "Only
    Wed 16 Dec / All dates" and All moves the series;
  - Custom labels shows Club / shoe / Custom 3 / Custom 4;
  - Job title on the repeating event saves without asking.
  Not checked on hardware.
- Left open: the shared Details reads the store more than once per edit
  (latency only, PSRAM); the picker passes its choice through a small
  `shared_ptr` (D33).

## 2026-12-10 (pim-apps-ui 6.1: the Link picker)

- Link is the last line of Details on the note, task, event and contact
  views. One popup: the view's actions, the 5 most recently changed items
  that can be linked (one tap links), then "New linked item...". The
  actions come from `pim::ui::linkActions()` in lib/PimUi (PC-tested);
  `linkableItems()` replaced `attachableNotes()`. `newTask()` and
  `newAppointment()` take an `attachTo`. Design D32.
- Owner choices: one menu; item choosers are a popup, recent first (up to
  40); events mirror tasks; "New linked item..." then Note/Task/Event/
  Contact; a repeating record is offered no new role (Schedule it / Make it a
  task would move its repeats, because a task repeats from its due date and
  an event from its start).
- Back from a followed link returns to the same contact page and task
  subtask page (both kept in the history anchor, as the note view does).
  The linked rows' role column is 92 px, so "Contact" is no longer cut.
- Review fixes: Add note > Existing note uses the same chooser (it was 20
  notes, title only); New meeting with asks for the day when there is no
  clock (it did nothing before); a done task that is also a note stays
  linkable; item lines are capped at 96 bytes and use the translatable
  "%s: %s"; the note's Details maps through `EditPart`; stale design notes
  fixed.
- Checks: 1,590 PC tests pass. x4pro 5,642,778 B, default 5,473,903 B
  (15 strings). Emulator: the contact, note and task pickers match the spec
  scenarios; Link existing; Back to page 2 of Bob; Make it a task (Garden
  plan stays one item); Attach a recent item in one tap; Schedule it
  (Thu 10 Dec 14:00-15:00); New task for Bob; no Schedule it on the
  repeating "Bins"; the shared Existing note chooser. Not checked on
  hardware.
- Left open: Search in the Link picker moves to 6.3; the task view's Back
  position was not re-checked in the emulator (no task there has a second
  subtask page); four copies of a `today()` helper could become one.

## 2026-12-10 (pim-apps-ui 5.3: contact editing; group 5 done)

- Contact editing in `ContactViewScreen`: tap a line, or use Details, which
  lists every field. Each change saves at once. New
  `pim::ui::parseContactDate()` (a date may have no year; a two-digit year
  is the latest year not after this one, refused without a clock). Design
  D31.
- Owner choices: tapping a line plus a Details list of every field; the
  label first, then the number; first and last name as separate entries.
- Review fixes: only name and company edits rebuild the title (a phone edit
  on a nameless contact was refused); "25/12/26" no longer becomes 1926;
  phone/email saves check the entry is still the one shown; menus built as
  strings (no cut characters); unchanged imported streets keep their lines;
  the loaded contact is moved, not copied; "Delete" reuses `STR_DELETE`.
- Checks: 1,588 PC tests pass. x4pro 5,635,058 B, default 5,472,519 B
  (+1,296 B, 17 strings). Emulator: Mobile relabelled Main; Smith renamed
  Smythe (title rebuilt, list re-sorted); Add phone Mobile 0791; birthday
  "1 5" shown as "1 May"; Custom 2 renamed "shoe"; a phone changed after the
  fixes. Some taps right after a keyboard closed were lost; a retry worked.
  The list's shorter rows came from the fresh store's default density. Not
  checked on hardware.
- Left open: Link (6.1); `load()` copies the store settings for the four
  labels on each reload.

## 2026-12-10 (pim-apps-ui 5.2: the contact view)

- Built `ContactViewScreen`: the name, "Company · Job", every field with a
  value in a label column (phones, emails, address, birthday, anniversary,
  custom fields under the shared labels or "Custom N"), notes and linked
  items. Logic in `lib/PimUi` `PimContacts.*`; new `DateStyle::Date`.
  Design D30.
- Owner choices: a Palm-style label column; long contacts page with small
  up/down arrows and "n/m" (not Earlier/Later bars), plus the side buttons;
  dates show no age.
- Calendar birthday and anniversary taps open the contact; linked contacts
  open from any view, and a linked row now opens the view of the role its
  label shows (it used to go by a fixed role order).
- New on the view depends on the app; `PimScreen::newTask()` and
  `newContact()` were extracted from the task view and the Contacts list.
  The Tasks list and Calendar keep their own new-task code (they set the
  category, due date or floating).
- Review fixes: paging no longer sticks after a reload shrinks the contact;
  page starts are a fixed array, not a per-frame allocation; "Custom N" is
  built at load; the emulator showed a too-narrow label column (now 136 px)
  and a cut town line (the postcode now has its own line).
- Checks: 1,587 PC tests pass; x4pro 5,622,710 B, default 5,471,223 B (+1,112
  B, 14 strings). Emulator: Bob Smith over 2 pages with the arrows; Jane
  Adams's birthday on Wed 9 Dec opens her contact and Back returns. The
  emulator's old store was moved aside, not deleted, to re-seed. Not checked
  on hardware.
- Left open: field editing (5.3); Link (6.1); more than 64 field lines are
  cut; `customLabel()` copies the store settings once per custom field
  (loop task, small).

## 2026-12-09 (pim-apps-ui 5.1: the Contacts list)

- Built the Contacts list (`ContactsListScreen`, logic in `lib/PimUi`
  `PimContacts.*`): rows "Smith, Bob" with the company on the right, sorted
  by last name, then first name; a strip of 13 letter pairs at the right;
  New asks for the first and last name. Design D29.
- Owner choices: "Smith, Bob" in the list but the title stays "Bob Smith"
  elsewhere (the Calendar's birthday line still reads naturally); a paired
  letter strip, always shown; the old 5.1 split into 5.1 list, 5.2 view,
  5.3 editing.
- The store summary gained `lastNameAt` (where the last name starts in the
  title), so the list sorts without an SD read per contact. It fits in
  padding and summaries are rebuilt at open, so there is no format change.
- `PimNavigation::appBuilt()` removed: every app now exists.
- Review fixes: one refresh per page (companies read before the page is
  shown, `PimListScreen::beforePage()`); the strip at the 48 px touch
  minimum; Back restores a letter jump's exact top; the sort looks each
  summary up once; the unused `exact` option of `firstInPair` dropped.
- Checks: 1,585 PC tests pass; x4pro 5,614,526 B, default 5,470,111 B (+312
  B, 3 strings). Emulator: sorted list with companies, S-T puts Smith at the
  top, New "al"/"ox" listed as "ox, al" under O. Not checked on hardware.
- Left open: row taps wait for 5.2; Search waits for 6.3; names not starting
  with A-Z can't be reached from the strip; a first-name-only or
  company-only contact lights its pair by its title.

## 2026-12-09 (pim-apps-ui 4.8: changing one date of a repeating event)

- Changing or deleting a repeating event asks "Change/Delete which dates?":
  "Only Tue 8 Dec" or "All dates". Owner decision: two choices, not three;
  the spec lists two and the store has no "this and later".
- Only+change saves a copy for that date (`changeOccurrence()`) and shows
  it in place of the series (new `PimNavigation::replaceItem()`).
  Only+Delete drops the date (`deleteOccurrence()`) after a confirmation
  that says it can't be undone (it doesn't go to Trash). Repeat always
  changes the series. If the shown date isn't one the series gives, it
  changes all dates without asking.
- Review fixes: an All-dates move now goes by the calendar step (days;
  months for monthly; years for yearly) via `pim::ui::seriesShift()` /
  `moveSeries()`, and moves excluded dates and changed occurrences (new
  `PimStore::shiftOccurrences()`), so a changed date isn't shown twice; a
  simple imported rule naming a weekday is written again so it follows the
  new start; Only failures show a message; change lambdas capture by value
  (`saveChange()` is now virtual and deferred in the event view).
- Checks: 1,581 PC tests pass (2 new UI, 1 new store). Builds clean: x4pro
  5,606,182 B, default 5,469,799 B (6 strings). Emulator: Move one training
  (Tue 8 Dec to 17:00 with Only; 15 Dec stayed 18:00); Only delete of
  15 Dec (22 Dec kept); All dates from 22 Dec to Thursday 10 Dec moved the
  series to Thursdays, kept the 8 Dec copy, left 26 Nov and 3 Dec empty
  (the replaced and deleted dates, moved); the Only-delete confirmation.
  Not checked on hardware.
- Left open: the copy made by Only keeps none of the series' links; an
  empty series (every date deleted) is kept. Group 4 is done and the
  standing approval is used up: group 5 (Contacts) needs the owner.

## 2026-12-09 (pim-apps-ui 4.7: New in the Calendar and the event view)

- New in the Calendar: Appointment, To-do, Floating to-do on the shown day,
  in the Calendar's notebook. Tapping an empty hour starts an appointment
  there. Events now open `EventViewScreen` (title, day, time, repeat,
  location, due date if also a task, notes, linked items); Details has
  Title, Date, Time, Repeat, Location, Add note.
- Owner decisions: times are picked as the hour, then 00/15/30/45 (a
  minute set elsewhere stays listed); New > Appointment asks the title,
  then the start time (tapping an hour skips that).
- Decided here: a new appointment is an hour long and ends by 23:59, so
  nothing made here ends at midnight (settles the question left in 4.2).
- Shared code: event rules in `lib/PimUi` `PimEventEdit.*` (5 PC tests);
  `repeatRuleText()` shared with tasks; `saveChange`, `editTitle`,
  `pickRepeat` moved into `PimRecordScreen`; one `PimScreen::typeDate()`
  now serves the due date, Go to and the event date (the duplicate left
  over from the 4.5 review).
- Review fixes: the shown occurrence resets when the event moves; a task
  that is also an event shows its time in the task view (spec "Same item
  from two apps"); repeat on a task-event restarts the task count; an
  imported event with no end shows only its start; no menus on a missing
  event; comment fixes; a fixed array instead of a vector in the minutes
  list; no second `Item` copy in the view.
- Checks: 1,578 PC tests pass; both builds clean (x4pro 5,599,006 B,
  default 5,469,223 B, the default's growth being the 15 strings).
  Emulator (portrait): an empty 09:00 tap made "gym" 09:00-10:00; End
  11:30; Start 10:30 kept the length (to 13:00); a floating to-do made on
  Monday shows on Wednesday marked "Mon 7 Dec"; a weekly Yoga occurrence
  opens on its own day; New > Appointment asks the time. Not checked on
  hardware.
- Left open: 4.8 (edits and deletes of a repeating event change the whole
  series, and a moved series keeps its excluded dates); birthdays open the
  contact in group 5; Link in Details waits for 6.1, notebook/Also a/
  Private/alarms for 6.2. New on an event opened from Tasks makes an
  appointment (not a task).

## 2026-12-09 (pim-apps-ui 4.6: Show... in the Calendar)

- Show... is a popup: Day hours (start, then an end after it, up to
  Midnight), Month marks or titles, and Views. Month titles now show no
  time (Week boxes lines still do).
- Owner decisions: Views lists every view (the row's first, each "shown"
  or "hidden"); choosing one offers Hide/Show, Move left, Move right,
  then the list shows again. Private records moved to 11.1 with the PIN,
  as nothing can hide them before it.
- The row is `CalendarSettings::views`/`viewCount`, settings area 8 tag 5;
  `showView()`, `moveView()`, `viewShown()`, `sameCalendarSettings()` in
  `lib/PimUi` `PimSettings.*` (PC test `PimSettings.CalendarViewRow`).
  `PimService::setCalendar()` compares with `sameCalendarSettings()`.
- Review fixes: a change keeps the shown view unless it hid it, saving
  the last view in the same record; view-row buttons carry view ids, not
  places; only actions that change something are offered; `showView()`
  can't read past a hand-filled `views`; the existing `STR_SHOW` /
  `STR_HIDE` reused; a `static_assert` ties the registry to `kViews`;
  docs list what adding a view now takes (a view new to a saved row
  starts hidden).
- Emulator (portrait): Titles in cells; Day hours 07:00-20:00; Boxes
  hidden and Month moved left; all three survived a restart (the Day
  view then started at 07:00); after the fixes, the first view offers
  only Hide and Move right, the view stays after a move, and row taps
  open the right view.
- 1,573 PC tests. Sizes: x4pro 5,584,930 B; default 5,468,055 B (+1,416 B
  on 4.5: 12 new string keys and the generated tables; `nm` shows no
  organiser code in the default image).

## 2026-12-09 (pim-apps-ui 4.5: the Calendar screen)

- `src/activities/pim/CalendarScreen.*` (history kind `kScreenCalendar`,
  anchor = the day shown): a registry view above a 48 px view row (Today,
  Day, Week, Boxes, Month); action bar Back, New, Go to, Show... (New and
  Show... greyed until 4.7 and 4.6). Left/Right move by the view's step,
  Jump to today, Go to takes a typed date. The Calendar slot in the strip
  and Launcher is now live (`appBuilt()`: only Contacts greyed).
- Owner decision: a Day view or Week grid that doesn't fit pages with
  Earlier/Later bars (`PageUp`/`PageDown` boxes from `grid::begin()`,
  laid out by `grid::paged()`) and by holding Left/Right, which in the
  Calendar replaces the mapped hold (new `PimScreen::onSideHold()`).
- The content is one tap area; the handler reads the tap position again
  with `wasScreenTapped()` and `calendarHit()` picks the box. Days, day
  boxes and "N more" open the Day view; tasks open their view; events,
  birthdays and empty hours do nothing yet (4.7, group 5).
- `CalendarDataSource::build()` takes the picked notebook (and those
  below it); `firstOf()`, `entryCount()`, `swap()` added. The last view
  is saved in settings area 8 tag 4 (`PimService::setCalendar()`).
- Review fixes: a notebook loop from sync would have hung the Calendar
  (scope now adds each notebook once); Month with marks no longer copies
  titles; the view is saved only when it changes; `laidOut` set where the
  layout is made; two drawing edge cases; stale task numbers in D22.
- Emulator (portrait): Day (weekday strip, multi-day holiday, floating
  task marked "Mon 7 Dec" on today, 06:30 event before 08:00, birthday),
  Week grid (week 50, Right gives week 51, paging by bar and by hold,
  header opens the day), Week boxes (busy Saturday, a tap on its line
  opens Saturday), Month (Sun 6 -> Month marks the 6th, a day opens its
  Day view), Reopening after a restart, Back from a task to the same day.
  Landscape was checked by forcing the orientation in the emulator copy
  only (the organiser is portrait-only on this build): Week boxes 4x2 with
  "2 more", Week grid, whole month with marks, a tap on a box line.
  Not checkable yet: tapping a birthday opens the contact (group 5).
- Left for later: a shared "type a date" helper (Go to and the task due
  date are near copies; 4.7 needs a third); the midnight-end event check
  moves to 4.7 (the editor).
- 1,572 PC tests. Sizes: x4pro 5,579,934 B; default 5,466,639 B (+944 B:
  12 string keys, about 80 B each).

## 2026-12-09 (pim-apps-ui 4.4: Month view layout)

- `lib/PimUi/src/PimCalendarMonth.cpp`: weekday names, week numbers, day
  boxes with the neighbouring months greyed (`outside`), today and the
  shown day flagged; a tap anywhere in a day opens it. Marks (a drawn-only
  box with the count) or titles, the new `CalendarSettings::monthTitles`
  (area 8 tag 3).
- Owner decisions: landscape shows the whole month in short cells (about
  108 by 31-38 px, under the 48 px rule, now an exception in the spec)
  with marks only; portrait titles are the day number, up to two title
  lines and "+N". New "Landscape month" scenario.
- Review fixes: the landscape rule and the two-line cap are checked
  directly, as the first version took them from what fitted, so a smaller
  font would have shown titles in landscape or four lines in portrait;
  tests for four-week February and Sunday-first weeks.
- Open for the owner: the architecture review suggests splitting 4.5
  (screen and views; Show...; New and the event view), as it now carries
  about 13 emulator scenarios.
- 7 PC tests (1,571 in all). Emulator checks in 4.5. Sizes: x4pro
  5,554,862 B (+48 B, the settings tag); default 5,465,695 B.

## 2026-12-09 (pim-apps-ui 4.3: Week grid and Week boxes layouts)

- `lib/PimUi/src/PimCalendarWeek.cpp`, with the Day view's hours grid and
  pages moved to `PimCalendarGrid.*` and shared. Week grid: week number
  and day headers fixed; untimed rows (two, one in landscape) with
  "N more"; each day's hours and events in its column. Week boxes: seven
  day boxes and the week number, compact lines with "N more".
- Owner decisions: Week boxes use compact lines and a tap anywhere in a
  box opens the day, since finger-sized lines would leave one item per
  box (spec changed, new "Tapping a box" scenario; a birthday line opens
  the day too); landscape Week boxes are four columns of two, since two
  columns of four would leave 54 px boxes.
- Review fixes: a tap on a Week grid hour label no longer starts an event
  on the first weekday; landscape Week grid keeps one untimed row so a
  page shows two hours, not one; `CalendarBox` back to 24 bytes with a
  `static_assert`; an unused field for Month removed until 4.4; the
  "Week number" scenario no longer says "title".
- 7 PC tests (1,564 in all). Emulator checks in 4.5. Sizes unchanged:
  x4pro 5,554,814 B; default 5,465,695 B (nothing calls the layouts yet).

## 2026-12-09 (pim-apps-ui 4.2: Day view layout)

- `CalendarView::layout()` fills a list of `CalendarBox`es (day headers,
  untimed rows, hour lines, event blocks) and `calendarHit()` maps a tap to
  one, so the screen needs one tap area for the content. Day view in
  `lib/PimUi/src/PimCalendarDay.cpp`: week strip, untimed rows, hours that
  grow for early or late events, overlapping events in lanes. New settings
  area 8, calendar views, with the Day view hours (08:00-18:00 by default;
  `docs/pim-record-format.md`). 8 PC tests (1,557 in all).
- Review fixes: rows, hours and blocks are at least 48 px (spec
  pim-appearance touch targets; the first version had 44 px rows and 24 px
  blocks); lanes are at least 48 px wide, up to 8 in portrait, and events
  past that are counted on the last block instead of drawn on top of it;
  y positions are 32-bit, as 745 carried tasks on one day wrapped int16;
  the view goes by pages of whole rows and hours instead of cutting them
  at a pixel scroll, as the other organiser lists page.
- Plan change: 4.2's emulator checks moved to 4.5 by name, since nothing
  draws the view until the Calendar screen; 4.5 now also lists Show...
  options. To check in 4.5: how an event ending at midnight is stored.
- Sizes: x4pro flash 5,554,814 B; default 5,465,695 B (unchanged).

## 2026-12-08 (pim-apps-ui 4.1: calendar views registry and data source)

- `lib/PimUi` `PimCalendar.*`: the `CalendarView` interface (id, range,
  step) and registry (Day, Week grid, Week boxes, Month), ISO
  `weekNumber()`, and `CalendarDataSource`, which builds up to six weeks of
  day entries in three store queries. Store: `ItemSummary::birthday` /
  `anniversary` (month and day), `PimStore::tasksDueBetween(from, to,
  today)` and `PimStore::hasAttached()`. 7 new PC tests (1,549 in all).
  No screen yet, so no emulator check.
- Owner answers: Link stays out of Details until 6.1; the "N more linked
  items" list stays (spec amended: more than three links show two rows and
  the "N more" row); the shortened 3.3 labels stay; the editor key stays
  "Enter". Floating tasks in the calendar: on their own date and on today
  only (Palm Date Book rule), chosen over every day from the due date to
  keep Week and Month clear; spec scenarios now say "today is Wednesday".
- Found by size check: the first version's views had a virtual destructor,
  so a static constructor kept them in the build without the organiser
  (+1,188 B). Constant objects with no virtual destructor fixed it.
- Review fixes: repeating tasks show only the latest missed date before
  today (spec pim-recurrence), not every past date; a task whose rule can't
  be read counts as a single task, as in the store; birthday rows get the
  contact's mark (the spec has no exception); multi-day events keep their
  times; carried tasks sort before other tasks; the link check no longer
  allocates and is cached per item; entries are sorted in place (no second
  list). The summary grows 8 B per item, not 4 (padding), noted in D22.
- Not done: the year of a birthday or anniversary is not kept, so they
  also show in years before it (spec says "every year"). NotesListScreen
  and TaskRows still have their own attached-link loops; they could use
  `hasAttached()` later.
- Sizes: x4pro flash 5,554,682 B; default 5,465,695 B (unchanged).

## 2026-12-08 (pim-apps-ui 3.7: task categories)

- Categories are store tags, one per task (`lib/PimUi` `PimCategories.*`,
  `PimStore::allTags()`). Details, Category: the existing ones, New
  category... (typed), No category; the task view shows "Category: X". The
  Tasks title bar holds the category filter (All, each, No category) in
  place of the notebook picker, and Tasks shows every notebook; New while a
  category is shown gives the task that category (default notebook).
- Decided: the filter goes by each task's topmost parent, so a tree stays
  together (an open subtask of a done step was dropping out); so Category
  is offered only on top-level tasks. Tags differing only in case (from
  sync) are one category, the one `findTag()` picks. Menus list at most 40.
  There is no way to delete a category yet.
- Reviews found and we fixed: the All filter costing allocations per task
  on every list load (now free; other filters build one set per load), the
  same-name tag mismatch (a new task could vanish from the list it was made
  in), a stale approval note in HANDOVER.
- Next: group 4 (Calendar), approved through 4.6.

## 2026-12-08 (pim-apps-ui 3.6: Details menu and linked items)

- Task Details gained Add note: New note (typed, created in the task's
  notebook, attached and opened in the current app) or Existing note (the 20
  most recently changed notes not yet linked). Note and task views list
  linked items (link mark, role, title), each opening with one tap; Back
  returns. Logic in `lib/PimUi` `PimLinks.*`; the Delete confirmation now
  counts the same linked items (a link each way from sync counts once).
- Decided without the owner, to be confirmed: Link is left out of Details
  rather than greyed until 6.1, because CrossPoint's `OptionPopup` can't
  grey an entry; and with more than three links the third row opens a list
  of them all, against the spec's "never in a menu", because the task view
  already uses up to 33 of 36 tap areas (design D27).
- Reviews found and we fixed: the note layout not redone when a link went,
  an unbounded copy of every note when listing recent ones, the "N more"
  count and its list disagreeing, a new attached note jumping to Notes,
  wording ("Linked items", a translatable "%s: %s").
- The scratchpad helper scripts for the emulator were wiped mid-session and
  restored from the session transcript (the copies under
  `crosspoint-builder-test/tools` were not affected).
- The owner then approved 3.7 and group 4 (Calendar) in one go.
- Open: owner comment on the two departures above, the 3.3 short labels and
  "Enter" vs "New line".

## 2026-12-08 (pim-apps-ui 3.5: the note editor, brought forward)

- The owner asked why the keyboard was a full page rather than an overlay as
  on Android. It isn't a hardware limit: it was CrossPoint's keyboard screen,
  reused until the planned editor (7.2). The owner asked for that editor now
  ("as it's impacting testing"), so a plain-text first version became task
  3.5; the Details menu and categories moved to 3.6 and 3.7.
- `PimEditorActivity`: the note on ruled lines at the top with a cursor
  (tap to place it; the buttons move it), the keyboard under it with Enter.
  Word wrap and cursor logic in `lib/PimUi` `PimTextEdit.*` with PC tests.
  Bodies up to 8000 bytes are edited whole. Titles stay on CrossPoint's
  keyboard.
- 3.4's line-break mode in CrossPoint's `KeyboardEntryActivity` was taken
  out again, so that upstream file is unchanged; the editor copies the
  keyboard's set-up instead (recorded in design D11 and its risk entry).
- Reviews found and we fixed: a quadratic wrap for long runs without spaces
  (now bounded, with a test counting measured bytes), cursor moves re-wrapping
  everything, Up/Down and taps landing on the wrong line at a soft wrap, long
  non-English words breaking one character early, taps below the last line
  scrolling, the cursor drifting off the edge after trailing spaces.
  `STR_KB_ENTER` became `STR_PIM_ENTER`.
- Open: time a key press in an 8000-byte note on the device; Back discards
  unsaved typing without asking; right-to-left cursor placement; the owner's
  comment on the 3.3 shortened labels and on "Enter".

## 2026-12-08 (pim-apps-ui 3.4: record bar, tap-to-edit, Enter key)

- The owner, testing the 3.3 build, asked why notes still needed Edit and
  could only be changed a line at a time, and why New in a task made a
  plain task. Those were 3.4-3.6, not yet built. The keyboard could only edit
  one line (no Enter key), so the owner was asked how a multi-line body
  should be edited and chose adding Enter to the keyboard (over tapping a
  line to edit it, or append-only).
- Record views are Back / New / Delete / Details. Notes: tap the title or the
  body to edit; the body is edited whole with line breaks up to 2000 bytes;
  dotted ruled lines. Tasks: tap the title; New from Tasks makes a subtask;
  Details holds the old Edit list until 3.5.
- `KeyboardEntryActivity` gained an opt-in `newLines` mode (Enter key,
  line-aware wrap, scrolling field), compiled only with `CROSSPDA_PIM` so
  other builds and callers are unchanged. Chosen over a new organiser editor
  now, because 7.2's editor replaces keyboard editing anyway; recorded in the
  design's merge list as a larger-than-hook upstream edit.
- Reviews: a trailing line break hung the render loop (also seen in the
  emulator); fixed. Wrapping a long paragraph was quadratic; measuring is now
  capped at the field width in bytes. The mode cost flash and RAM in non-PIM
  builds; now compiled out (+204 B left from the helpers). Docs updated.
- Open: time a key press in a 2000-byte note on the device; the owner's
  comment on the shortened labels from 3.3; the label "Enter" (a reviewer
  suggested "New line", as "Enter" sits beside OK).

## 2026-12-08 (pim-apps-ui 3.3: Back on every screen)

- Back is the first action-bar button on every organiser screen, drawn by
  the shared frame; greyed when there is nowhere to go back to (Launcher or
  Today from Home). The Back button and the bar button share one path.
- Screens keep at most three actions of their own: record views are New /
  Edit / Details until 3.4 (Link, which was greyed, moves into Details in
  3.5); moving notes ends with Back instead of Done.
- Labels shortened to fit a quarter of the bar: Launcher "Resume", Trash
  "Delete" / "Empty" (confirmations keep the full words), picker
  "Previous" / "Next". Shown to the owner; awaiting comment.
- Review fixes: Back's enabled state is read when the screen opens, not on
  the render task (no race with the history); the tap highlight is cleared
  in one place; a screen with too many actions is logged; the Trash key is
  `STR_PIM_EMPTY_TRASH_SHORT` so translators see it is a verb.
- Sizes: x4pro flash 5,527,366 B, RAM 114,692 B; default flash 5,464,543 B
  (+152 B of strings), RAM 67,920 B; 1,521 PC tests pass.

## 2026-12-08 (pim-apps-ui: owner review, spec revision)

- The owner tested groups 1-3 and asked for: an on-screen Back, notes
  edited by tapping title and body on ruled lines, Delete as its own
  button, Details holding the task settings plus Add note and Link, New in
  a task making a subtask, and task categories with a list filter.
- Decisions (owner): Back is the first action-bar button on every screen;
  record bar Back / New / Delete / Details with Link in Details; categories
  are tasks-only, stored as store tags (no store format change; Joplin tags
  appear too, accepted); the Tasks title bar filters by category in place
  of the notebook picker. The Calendar's Today moves to its view row to
  keep four actions. Details saves each choice instead of OK/Cancel.
- Spec, design (D28) and tasks revised: new tasks 3.3-3.6 before group 4;
  6.1 and 6.2 trimmed. The owner approved building them before the
  Calendar, each committed and pushed after the usual checks.

## 2026-12-08 (pim-apps-ui 3.2: task view and editing)

- Task view: title with a tick box, due date and priority, a repeating
  task's repeat line with its missed and next dates and Done/Skip buttons,
  3 lines of notes, subtasks two levels deep (tick and open), paged. Tasks
  list rows and New now open it. Design D27.
- Edit popup: Title, Due date (Today, Tomorrow, In a week, a typed date,
  No due date), Priority 1-5, Repeat (none, day, week, 2 weeks, month,
  year). `lib/PimUi` `PimTaskEdit.*` with 6 PC tests.
- Decisions: a `PimRecordScreen` base now holds the record action bar and
  Delete for the note and task views. Due date, priority and repeat sit in
  Edit for now; 6.2 moves them into Details as the spec says. The typed date
  is a stopgap until the Calendar brings a date picker. Repeat rules name
  no weekday or month day, so they follow the due date.
- Review fixes: monthly repeats no longer keep an old day when the due date
  moves; changing a repeat or its due date counts it from today; a rule the
  firmware can't read counts as no repeat so the task can be ticked; a
  custom rule is kept unless another choice is picked; subtask pages stay on
  page boundaries; the "not a date" message wraps; the typed date always
  starts filled in; subtask dates are worked out only for the shown
  subtasks.
- Sizes: x4pro flash 5,527,094 B, RAM 114,692 B; default flash 5,464,391
  B (+1.8 KB of strings), RAM 67,920 B; 1,521 PC tests pass.
- Open: New in the view always makes a task (events and contacts can't
  open this view yet); linked items wait for 6.1.

## 2026-12-08 (pim-apps-ui 3.1: Tasks list)

- The owner approved group 3 (3.1 and 3.2) on the same terms as group 2:
  commit and push each task, stop before group 4.
- Tasks list with its own row drawing: tick box, priority, title, link
  mark, done/total subtasks, due date; subtasks two levels deep; a
  repeating task's missed and next dates; the "Mark it done too?" offer
  after the last subtask; Show... for open/all and the sort. `lib/PimUi`
  `taskRows()` and `lastOpenSubtask()` with 6 PC tests. Design D26.
- Decision: `UiAppHost`'s tap areas go from 24 to 36 on organiser builds
  only, so each row can have a row and a tick-box area (384 B RAM per open
  screen on the X4 Pro; default build unchanged). Show... choices are kept
  in RAM, not settings.
- Review fixes: repeating tasks with an unknown clock stay listed with no
  date instead of vanishing or showing as done; tasks in a synced loop of
  parents are listed instead of lost; the "Mark done" offer re-checks the
  parent; an unknown time is not saved as a completion time; Show... names
  the sort not in use; subtasks are read once per task.
- Sizes: x4pro flash 5,512,506 B, RAM 114,692 B; default flash 5,462,591
  B, RAM 67,920 B (unchanged); 1,514 PC tests pass.
- Open: row taps open nothing until 3.2; a loop of parents has no PC test
  (the store refuses to make one).

## 2026-12-08 (pim-apps-ui 2.5: delete and Trash)

- Delete from the note view's Details (a Delete-only popup until 6.2), with
  a confirmation that names the effect ("It will be removed from 1 note. The
  note is kept."), and the Trash screen from the Launcher tile: Restore,
  Delete now, Empty Trash. `lib/PimUi` `PimTrash.*` with 5 PC tests. Design
  D25 records the choices; the spec's list action bar rule now names Trash
  as the exception.
- Decisions: CrossPoint's `ConfirmationActivity` was dropped for the
  screen's own message popup, because it cut the body at 3 lines and lost
  the link sentence (seen in the emulator). Titles are shortened to 40
  bytes so the sentence always fits.
- Review fixes: one whole sentence per role and count instead of a
  separately translated noun (agreement breaks in other languages);
  `STR_DELETE` reused; "All 1 items" wording replaced; "Emptying Trash..."
  shown while many items are written; D13 references corrected.
- Sizes: x4pro flash 5,494,638 B, RAM 114,684 B; 1,508 PC tests pass.
- Open: Empty Trash still writes one log entry per marker (batching like
  compaction would make it fast); deleting a repeating series also removes
  its changed occurrences, which the confirmation does not say yet (matters
  once tasks and events can be deleted); Back gestures not checked.

## 2026-12-08 (pim-apps-ui 2.4: plain note editing, Quick note)

- New (list and view), Edit (Title / Add a line / Note text) and the Quick
  note button action, all through CrossPoint's `KeyboardEntryActivity`, with
  `lib/PimUi` `PimNoteEdit.*` (5 PC tests).
- Decisions: the keyboard cannot type line breaks and its field does not
  scroll, so bodies change by added lines, and only a one-line body of up to
  300 bytes is edited whole (300 checked in the emulator to fill the field
  to the keys). Short typed text is the title; long text is kept as the body.
  Quick note opens the new note's view; cancel creates nothing.
- Review fixes: the 2,000-byte limit cut to 300; keyboards made with
  `makeUniqueNoThrow`; titles trimmed and an empty one ignored; New from a
  note whose notebook is gone uses the default; "Whole text" renamed
  "Note text".
- Sizes: x4pro flash 5,487,414 B; 1,503 PC tests pass.
- Open: `newNote` will become a per-app New flow when Tasks and Calendar
  arrive; the store part could move to a helper then.

## 2026-12-08 (pim-apps-ui 2.3: note view)

- Added `lib/PimUi` `PimNoteLayout.*` (wrapping, list indents, pages,
  checkbox toggle; 13 PC tests) and `NoteViewScreen`; Notes list rows open it.
- Decisions: the layout measures through a `TextMeasure` interface, so it is
  tested on the PC and the screen measures with `getTextAdvanceX` (Rendered),
  because `getTextWidth` gives ink width only (spaces measured 0 and words
  ran together). Layout runs on the render task, page by page, since the
  renderer's SD font cache is not safe to use from the loop task. The whole
  first line of a checklist item is the tap area; at most 12 per page.
  Placeholders follow the spec: "[image: name]".
- Review fixes: lazy layout instead of the whole body under RenderLock; a
  linear, always-advancing long-word break (malformed UTF-8 could loop);
  widths kept as int (a 3,000-character word wrapped int16_t); the box cap
  moved into pagination so every shown box can be tapped; page kept in the
  history as a source offset; a tick re-reads the card once, refuses a
  trashed note, and non-notes show "no longer here"; date and book source
  wording translatable.
- Sizes: x4pro flash 5,481,662 B, RAM 114,684 B; default 5,459,247 B. 1,498
  PC tests pass.
- Open: Back to the same page not checked (gesture). Linked items (6.1) will
  need the layout to report where the body ends.

## 2026-12-08 (pim-apps-ui 2.2: Notes list)

- Added the list base `PimListScreen` and the Notes list in Memo style
  (`NotesListScreen`), with `lib/PimUi` `PimList.*` and `PimListTest.cpp`
  (rows by density, paging, move targets, reorder persisting, tree order).
  The Launcher's Notes tile and the app strip's Notes now open it.
- Decisions: moving notes lives under Show... > Move notes (tap a note, then
  Up / Down / To top / Done), because the spec forbids hidden gestures and
  Show... holds sort and display preferences. New and Search are shown
  greyed until 2.4 and 6.3. The title stands in for the "first line". The
  link mark counts attached items only.
- Review fixes: the choice popup moved into `PimScreen` (`showOptions()`,
  created on first use) instead of a copy per screen; the list page is
  saved in the history for Back; the selection follows the moved note and
  is cleared on a notebook change; Back ends move mode; a cycle guard in
  the notebook walk; old rows freed after RenderLock is released; row taps
  accepted only after the new rows are drawn; `PimStore::itemCount()` added
  to reserve the scan buffer.
- Sizes: x4pro flash 5,469,766 B (+14.0 KB), RAM 114,684 B. 1,485 PC tests
  pass. Emulator checks listed in HANDOVER; Back not checked (gesture).
- Open: row taps open nothing until the note view (2.3). Tasks (3.1) will
  need its own row drawing for the tick box. Each move reloads the list
  from the store (fine for hundreds of notes; reorder in place if slow).

## 2026-12-08 (pim-apps-ui 2.1: Markdown parser)

**Changed**
- Owner approved group 2 (2.1-2.5) with commit and push per task; stop
  before group 3. The untracked `openspec/changes/private-encryption/` is
  the owner's, for a future build (likely needs an Android app): leave it.
- `lib/PimUi` `PimMarkdown`: line blocks and styled runs with source
  ranges (design D10 now lists the parser rules). PC tests.
- Review fixes: linear-time scanning (a failed closer search is remembered
  per marker kind; link scans stop at brackets), a nesting cap of 8,
  fenced code via line state (an API change better made now), backslash
  escapes, one `reserve` for whole-body parses, comment corrections.
- Firmware size unchanged: nothing calls the parser yet.

**Open**
- For the editor (group 7): marker ranges for removing a style, link
  targets, code spans.

## 2026-12-08 (pim-apps-ui 1.16: merge-conflict watch list)

**Changed**
- `HANDOVER.md` has a "Merge-conflict watch list": every CrossPoint file the
  fork edits (14 entries, from the diff against `origin/develop`'s merge
  base) and what each hook does. The old planned list became a pointer;
  `BaseTheme.cpp`, `SleepActivity` and `EpubReaderActivity` are still
  expected later.
- Group 1 of `pim-apps-ui` is done (1.1-1.16). Stopped before group 2, as the
  standing approval asked.

**Open**
- Not guarded by `CROSSPDA_PIM`: `renderedFrames`, the OTA "not in this
  build" message and release URL, `displayWindow()`, `organiserButtonsOn()`
  and its `if`, and the rewritten status-bar tap condition; all small. The
  upstream update URL is removed for every board.

## 2026-12-08 (pim-apps-ui 1.15: organiser settings)

**Changed**
- `PimSettingsScreen` (Launcher > Settings) with a Buttons page, both in the
  screen history. Design D13 now says where settings are changed: an
  organiser screen, not a section in CrossPoint's settings (a non-goal), so
  "Reader and device settings" opens CrossPoint's settings one way.
- `lib/PimUi` `PimSettingsRows`: rows, choices and which area to save; PC
  tests including a restart. `PimService::setNavigation` skips unchanged
  saves (each save appends a record).
- Choices use CrossPoint's `OptionPopup` via a new
  `PimScreen::renderOverlay()`; `PimScreen::checkStrip()` split out so the
  clock keeps ticking while the popup has the input.
- Review fixes: popup `show()` under `RenderLock`; smaller stack buffers;
  release-safe index check; `static_assert` on the button row order;
  "Every N changes" became "After some changes"; a sentence-case
  "Continue reading" string.
- Strings: 26 added, `STR_PIM_PIN`/`STR_PIM_UNPIN` removed (unused since
  pinning became a long press). Default env +2,192 B; x4pro +8.0 KB flash,
  RAM unchanged.

**Open**
- Owner to confirm: settings reached from the Launcher only; the refresh
  choice list; offering actions whose apps aren't built yet.
- The C3 default env pays ~80 B per new string key.

## 2026-12-08 (pim-apps-ui 1.14: notebook picker)

**Changed**
- `lib/PimUi` `PimNotebookPicker`: picker rows (All, Recent, Pinned, the
  tree one level at a time with Up and "All in X"), recent (3) and pinned
  (8) lists, `newItemNotebook()`. Recent is settings area 4 tag 7 (device
  only); pinned is area 3 tag 2 because Today's pinned widget shows them.
  Area 4's struct renamed `ButtonSettings` -> `NavigationSettings`.
- `NotebookPickerScreen` opens over the app with `startActivityForResult()`
  rather than as a history entry: it is modal and returns a choice (D4 now
  records this exception). Each app's notebook lives in `PimService`, RAM
  only, with a cached name because the store is loop-task only.
- Review fixes: leaf notebooks could not be pinned (Pin acted on the level
  shown), so pinning is now a long press on any notebook row; stale taps
  before a redraw are ignored; the tap flash is cleared on level change;
  rows per page capped at 12 (tap-area limit); decoding drops duplicates
  and extras; deleted notebooks leave the lists; rows use the SDK `list`
  (the SDK button always centres its label).
- Strings: 6 new (`STR_PIM_ALL_IN_FORMAT` named so translators see the
  `%s`); paging reuses `STR_PREV_PAGE`/`STR_NEXT_PAGE`. Default env +336 B;
  x4pro +10.0 KB flash, +224 B RAM.
- Emulator (builder test screen, now seeds the spec's notebook tree):
  levels, pick, long-press pin, Recent/Pinned across a restart, paging,
  and Home from the picker all behave as the spec says.

**Open**
- Owner to confirm: long press to pin; caps of 3 recent and 8 pinned; the
  current notebook resets to All after a restart.
- Not checked: Back inside the picker (touch gesture); feedback when 8
  notebooks are already pinned (none yet).

## 2026-12-07 (pim-apps-ui 1.13: Launcher and home routing)

**Changed**
- `ActivityManager::goHome()` with no item opens the organiser home
  (`PimNavigation::homeScreen()`), so boot, wake and every CrossPoint "go
  home" land there; `goToBooks()` opens CrossPoint's home, which on CrossPDA
  is no longer "the home activity". Today opens the Launcher until it exists
  (owner decision).
- `PimNavigation` moves between organiser screens with `replaceActivity()`
  and the screen history; Back pops it. `appBuilt()` is false for every app
  yet, so unbuilt apps are greyed in the strip and the Launcher and do
  nothing (owner decision). Strip Home has its own `STR_PIM_HOME`.
- `LauncherScreen`: 12 Lucide tiles (Books, Settings, Files work), Continue
  Reading and Library. Spec `pim-home` "Opening the e-reader" now says Books
  opens CrossPoint's home, matching D3 and the task text.
- Greying: the SDK adapter draws dithered text and bitmaps black on
  CrossPoint's renderer, so `PimScreen::greyOut()` clears every other pixel.
- After waking, the home screen's first draw is a cleaning refresh whatever
  the refresh setting (review finding).
- Emulator: boot, wake and Home from Books, Files, Library, the reader and
  Settings all reach the Launcher. x4pro +12.9 KB flash, +776 B RAM; default
  env +616 B (strings).

**Open**
- Owner to confirm: Back on Books opens the last book as in CrossPoint.
- Not checked: Continue Reading with no book, and the saved position.

## 2026-12-07 (pim-apps-ui 1.12: button actions)

**Changed**
- `lib/PimUi/include/PimButtons.h`: the fixed action list of spec
  `pim-navigation` (numbers stored in settings area 4), defaults and
  lookup; only chosen actions are stored, so Home's defaults follow the home
  screen. 5 PC tests; record format documented.
- On organiser screens (`Activity::usesOrganiserButtons()`, CROSSPDA_PIM
  only) `MappedInputManager` skips CrossPoint's Home-key classifier and
  exposes the raw tap and hold; `PimScreen` maps Home and the X4 Pro side
  keys (`Up`/`Down`, untouched by the reader's remapping) through the table.
  Today/Launcher go to CrossPoint Home until those screens exist.
- Why this seam: overriding `handleHomeGesture()` would only see Home after
  CrossPoint's classifier (double-tap delay, frontlight/refresh actions on
  Home still firing).
- Emulator: Next/Previous on side taps, nothing on a side hold, Today and
  Launcher on Home tap/hold, CrossPoint's Home handling unchanged elsewhere.
  Default env size unchanged; x4pro +1.8 KB flash, +16 B RAM.

**Open**
- Whether picking the current default for Home should stick when the home
  screen changes (decide with the settings screen, 1.15).

## 2026-12-07 (pim-apps-ui 1.11: screen history)

**Changed**
- `pim::ui::ScreenHistory` (`lib/PimUi/include/PimHistory.h`): fixed array
  of 16 entries (screen kind, app, subject item, scroll anchor), 776 B, no
  heap. Reset by the app strip, push for links, pop for Back, cap keeps
  Home. 8 PC tests.
- Design D4 now says PIM screens move with `replaceActivity()` and the
  history is the only record of Back (a parallel history, because keeping
  whole activities on the stack costs RAM per level). Task 1.13 now
  includes wiring it in.

**Open**
- What Back does at Home (nothing, or leave to CrossPoint) is decided in 1.13.
- A search query doesn't fit an entry; the search screen (6.3) keeps it.

## 2026-12-07 (separate pre-install backups; start of 1.11-1.16)

**Decided (owner)**
- Before 1.11-1.16, approved to commit and push without asking: Home goes
  to the Launcher until Today exists; apps not built yet are greyed out in
  the Launcher and the app strip and do nothing when tapped; the strip gets
  its own short Home label; pre-install backups are kept separately.

**Changed**
- `PimStore::backupNow(..., BackupKind::BeforeUpdate)` writes
  `...-update.log`; the newest two are kept apart from the four regular
  backups and don't count as the weekly one (the reason: a few failed
  install attempts would push out every weekly backup). Design D14, the
  `pim-store` spec (new "Update backups" scenario) and the record-format doc
  updated. Four reviews, no blockers.

## 2026-12-07 (refresh policy and tap band, pim-apps-ui 1.9-1.10)

**Changed**
- Strip layout at the owner's request: date left, time centred, battery
  right with the marks to its left (they can't reach the time).
- 1.9: `pim::ui::RefreshPolicy` decides fast or cleaning (half) refresh for
  organiser screens; PC tests cover all three settings.
- 1.10: organiser screens open the control centre only from the 32 px strip,
  through a new `Activity::controlCentreTapBand()` (PIM builds only).
- Builder test screen can open the other app and a same-app screen.

**Decided**
- Cleaning uses CrossPoint's half refresh (its refresh button's waveform,
  and the drivers' "scrub" on UC81xx).
- Strip pushes never flash by themselves; after an hour of them the next
  whole-screen redraw cleans (except "only when asked").
- From review: the tap-band virtual first cost other boards 282 B, so it is
  behind `CROSSPDA_PIM` (default env back to 5,454,503 B). Coming back from
  a CrossPoint screen first never cleaned after the first time; now any newly
  opened organiser screen after another screen counts as an app switch,
  while closing the control centre does not. The SDK's first-draw Full hint
  is ignored, or every new screen would clean.

**Open**
- An SDK note: `setScreen(..., Fast)` can't lower a new FreeInkApp's Full hint.
- Hardware checks for 1.9/1.10 in HANDOVER.

## 2026-12-07 (status strip, pim-apps-ui 1.8)

**Changed**
- Task 1.8: the organiser status strip (time, date, marks, battery) drawn by
  `PimScreen`, with a once-a-second check that pushes only the strip through a
  new `GfxRenderer::displayWindow()` when the minute or a mark changes.
  Status mark registry in `PimService`; strip text and key in `lib/PimUi`
  (PC tests, `PimUiTest` 70). Builder: the emulator logs every refresh and a
  window updates only its rectangle; the frame test screen toggles marks.

**Decided**
- Owner: day and month names stay English for now; CrossPoint's 12/24-hour
  setting decides; hiding the percentage reuses CrossPoint's setting. One
  switch each, so organiser and CrossPoint can't disagree.
- Owner approved 1.8-1.10 to be committed and pushed without asking.
- After review (all four reviewers found it): a strip-only push happens only
  for the loop's own tick. First version pushed only the strip for any
  request not made through `PimScreen`, so the slide switch, USB or font
  recovery could leave the content stale. A new day redraws everything.

**Open**
- 1.9 should decide whether strip pushes count toward ghosting cleanup.
- Hardware checks listed in HANDOVER (controller type decides whether the
  window is real).

## 2026-12-07 (emulator, start of step 2)

**Changed**
- Windows emulator: a new `emulator-freeink` port in crosspoint-builder (now a
  private GitHub repo) builds and runs CrossPDA. Checked by hand at `1295311d`
  and `8381fc7b`: boot, Home, keys, touch, file browser, EPUB reading, page
  turn, sleep and wake. It also defines `CROSSPDA_PIM=1`, as the x4pro envs do.
- Committed `openspec/changes/pim-apps-ui/tasks.md` (`564caf85`).
- `pim-apps-ui` task 1.1: `lib/PimUi/` with a `PimUiTest` host target, added
  to the `[crosspda]` `lib_deps`. Four reviews, no blocking findings; two
  comment wording fixes applied.
- Task 1.2: `scripts/check_flash_budget.py`, a post script on the X4 Pro
  envs that fails the build (and `-t upload`) above 95% of the app slot,
  using PlatformIO's own size figure. Checked: x4pro passes (5,360,530 of
  6,225,920 B), `CROSSPDA_FLASH_BUDGET_PERCENT=50` fails before
  `firmware.bin` and before upload, x4pro-gh_release passes. Four reviews, no
  blocking findings.
- Task 1.3: `src/activities/pim/PimService` owns the store as `PIM_SERVICE`;
  `loop()` opens it once the first frame is painted (new
  `ActivityManager::renderedFrameCount()`), then makes the Inbox notebook and
  checks the weekly backup. Emulator: first boot creates
  `/CrossPDA/records-1.log` and a backup, serial shows the open time, a wake
  paints Home before opening and writes no second backup. New string
  `STR_PIM_INBOX`.
- Task 1.4: OTA and SD-card firmware installs call
  `PIM_SERVICE.backupBeforeUpdate()` first and stop with its message
  ("Backup failed, not installed" or "Clock not set: connect to Wi-Fi").
  Neither install runs in the emulator; a throwaway build that called it after
  opening wrote a backup and returned "go ahead".
- Task 1.5: `PimSettings` in `lib/PimUi` (appearance and home areas, spec
  defaults), loaded by `PimService` after open and saved per area. Settings
  area numbers fixed in `docs/pim-record-format.md`.
- Task 1.6: `PimDateFormat` in `lib/PimUi`: time and date text for every
  combination of clock, first weekday and date order (42 parameterised PC
  tests plus edges). Not called by the firmware yet, so sizes are unchanged.
- Task 1.7: `PimScreen` frame and `PimFrameLayout`; five new strings for
  the app strip and the notebook slot (+312 B on `default`). Verified in the
  emulator with a scratch test screen and the builder's new scripted input
  (`data/emulator-input.txt`), because SDL ignores posted mouse messages
  and focus-stealing input fails while the PC is in use.

**Decided, and why**
- Store open after the first frame, not in `setup()`: the embedded review
  found that screens are only painted from `loop()`, so opening in `setup()`
  would hold every wake (reading included) until the store had loaded.
- Translated strings go into every board's tables (+144 B on `default` for
  one string). Accepted for now because the task asks for `tr()`; a separate
  PIM string table is worth deciding before strings arrive in bulk.
- Backup before update, defaults the spec didn't give (now spec scenarios):
  a store that isn't open or isn't writable installs without a backup, so
  an update can still fix it (the correctness review found the first version
  refused every update on a read-only store); an untrusted clock refuses,
  because backup names need the date, and says so on screen.
- Settings areas: buttons (4) and security (7) have areas of their own so
  sync (step 3) can keep them on one device; this settles the record-format
  doc's open point on area numbering, not which areas sync.
- Full refresh "every N screen changes" defaults to N = 15, CrossPoint's own
  refresh-frequency default (`REFRESH_15`); the spec gives no number.
- Settings saves that change nothing are skipped: each save appends a record
  to the log, and a future stepper (N, 1-99) must not write on every tap.
- A new value for an existing setting needs a new tag: older firmware reads
  an unknown value as the default and writes the default back.
- Day and month names are passed in (`DateNames`, English only for now)
  rather than translated, so the strings-cost question can be settled
  before 1.8 instead of adding 21 keys to every board now. The spec's
  "Sat 6 Dec" example is 2025 (6 Dec 2026 is a Sunday); tests use 2025.
- 12-hour time uses "AM"/"PM" to match CrossPoint's `HalClock::formatTime`.
  The review found CrossPoint's own 12/24-hour setting duplicates
  `PimSettings::clock24h` (added in 1.5); which one owns it is left to the
  owner before 1.8.
- `PimScreen` after review: one frame handler instead of three, frame taps
  registered before the content, and the SDK layout area narrowed to the
  content band; both the embedded and architecture reviews found that
  content filling the 24 tap areas would otherwise silently drop the
  navigation taps, and that SDK lists would draw over the title row.
- App strip labels use the small font so "Calendar" fits a fifth of the
  width; the test screen stays out of the repo (scratch only) rather than
  shipping a debug activity.
- Hooked the SD-card updater too, not just OTA: the spec says "an update".
- Flash budget: the 95% limit lives only in the script, with an environment
  variable to test a failure. Reviewers found a per-env ini option repeated
  the value in four places for no gain (`pio run` cannot override options).
  The command is split before paths are substituted, as PlatformIO does, so
  a Windows profile path with a space still works.
- The owner gave standing approval for tasks 1.1-1.7 (commit and push each,
  no check-ins), on the same terms as step 1, so progress doesn't wait on them.

## 2026-12-07

**Changed**
- Task 3.6 committed (`c3adee3d`, compaction; details in the 2026-12-06 entry).
- Group 4 (tasks 4.1-4.8): `lib/PimStore/include/PimItem.h` (the `Item` with
  all four roles' fields, encode/decode, validation, add/remove role,
  normalise) and `PimStore.h` (items, trash, settings, simple queries,
  compaction at open). 36 new host tests cover the `pim-items` scenarios, the
  deletion, unknown-field, large-body, trash and settings scenarios of
  `pim-store`, and compaction on open.

**Decided, and why**
- **Memory: a summary per item, not the whole item.** Round-1 review estimated
  a full `Item` at about 700 B, so 10,000 items would need 7-9 MB and could
  abort at boot. The store now keeps a 120 B `ItemSummary` per item and reads
  the full item from the card on `getItem()`. Bodies are cached separately up
  to the 4 MB budget, for search. D4 rewritten (about 2.2 MB at 10,000 items).
- `saveItem()` writes the whole item, so edits start from `getItem()`; the
  item is normalised first (fields of absent roles, all-day times, a repeat
  rule without a task or event role are cleared) so memory matches the card.
- An item trashed while the time is unknown gets its 30 days counted from the
  first open with a known time (review found it would be purged at once).
- Trash, restore and note moves skip validation, so an old record with a bad
  value can still be trashed. An out-of-range priority reads as 1.
- A repeat rule needs a start (event start or task due date).
- Custom contact field names: the store returns empty when unset and the
  screens supply a translated default (the format doc changed to match), to
  keep English strings out of the library.
- A contact's title is its display name (D4), so the contact list sorts
  without reading the card.

- Group 5 (tasks 5.1-5.6): notebooks, links, subtasks and tags
  (`PimRecords.h/.cpp`, `PimOrganise.cpp`), with 22 host tests in
  `test/pim_store/OrganiseTest.cpp` covering every `pim-organisation` and
  `pim-links` scenario plus the two trash-with-links scenarios. Defaults chosen
  under the standing approval: tag names ignore ASCII case only; trashed items
  don't block deleting their notebook; the Inbox name comes from the caller
  (`ensureDefaultNotebook()`, which also repairs a store with no valid
  default); where synced copies disagree the lowest record ID wins, so all
  copies agree. Review also found notebook loops (two synced moves) could
  stall queries; walks now stop at a repeat.

- Group 6 (tasks 6.1-6.4): repeats. `PimRecurrence.h/.cpp` holds the RRULE
  subset parser/writer, date maths and an occurrence walker that jumps to the
  first period of a range (so an old series costs no more than a new one).
  `PimRepeats.cpp` adds occurrences for a range, deleting or changing one
  occurrence, and repeating tasks (missed/next, complete, skip). Tests:
  `test/pim_recurrence/` checks date maths against `std::chrono` for
  1900-2400 and every rule shape against a brute-force calendar walk;
  `test/pim_store/RepeatStoreTest.cpp` covers every `pim-recurrence` scenario.
  Defaults chosen (RFC 5545 behaviour, now in the format doc): weeks start on
  Monday; a day a month lacks is skipped; a changed occurrence is an event-only
  item; repeating tasks are never "done". Review found a use-after-free
  (`deleteOccurrence` passed a field of a link that `deleteItem` frees);
  `deleteItem` now copies the ID, and a sanitizer run is clean.

- Group 7 (tasks 7.1-7.4):
  - `PimSearch.cpp`: word search over titles and bodies; ASCII case only,
    title matches first. A sorted time index (created, changed, completed)
    serves `itemsByTime()` without touching items out of range.
  - `PimBackup.cpp`: backups `backups/YYYY-MM-DD-HHMMSS.log` (time in the
    name so a manual and a pre-update backup on one day don't collide),
    weekly via `backupIfDue()`, newest four kept, restore with a safety
    backup first. The compaction writer was factored into `writeSnapshot()`
    so backups reuse it (design D14). A `restore.pending` marker makes a
    restore cut by a power cut safe.
  - `test/pim_fixtures/`: five example logs with expected JSON (made by
    `FixtureTest.cpp`), and 26 RRULE cases plus 22 invalid rules whose dates
    come from a separate Python calendar walk. The C++ engine agreed with the
    Python oracle on every case the first time.
  - Reviews found:
    - partial backups (power cut) counted as real;
    - pruning could delete the newest backup (clock set back) or the chosen
      one (failed restore);
    - a failed delete let a partial restore copy load;
    - read-only stores were backed up under this format number.
    A second review found that a leftover `restore.pending` could later drop
    a good restore, and that a failed reopen could still prune the chosen
    backup. All are fixed and tested (BackupTest.cpp).
  - Defaults chosen:
    - Restore keeps the backup's copy ID, which was documented instead of
      changing the code: it is right for a device's own backups, and the
      cross-copy case belongs to sync.
    - Task 7.4 tests the pre-update backup only on the store side; the OTA
      call is wired in step 2.
    - `LinkView` gained `originalDate`.

**Left open**
- Task 4.6's link scenarios moved to the new task 5.6. Task 4.8 reworded:
  serial logging of the compaction time and compacting after saves when idle
  belong to the firmware code that owns the store (step 2).
- Review carry-overs listed in HANDOVER Next steps.

## 2026-12-06

**Changed**
- Forked crosspoint-reader/crosspoint-reader to github.com/zeroesandonesdev/InkPIM
  and cloned it recursively to `/home/ben/InkPIM`. Added the `upstream` remote.
- Created the `inkpim` working branch from upstream `develop` at `68d2bc00`.
- Set up the build toolchain: `.venv` (Python 3.13 via `uv`, because the system
  Python 3.14 has no `python3-venv`) with pioarduino PlatformIO Core 6.1.19,
  following `docs/contributing/getting-started.md`.
- First unmodified `pio run -e x4pro` build: **success**. RAM 34.5% of
  internal DRAM, flash 81.8% of the 6.4 MB app slot.
- Added HANDOVER.md and SESSIONS.md.

**Decided, and why**
- Target device: Xteink X4 Pro, running CrossPoint.
- Fork CrossPoint as the base rather than writing a new firmware on
  `freeink-sdk`: CrossPoint already does display, input, power, SD, Wi-Fi, web
  server, OTA, settings and the UI toolkit and keyboard. Keep the e-reader as one
  app behind a Palm-style launcher.
- The four apps must be built into the firmware. CrossPoint's SD plugins can't
  run code on the device (declarative `device.json` plus browser-side JS only).
- Won't upstream: CrossPoint's `SCOPE.md` restricts it to reading features.
- Keep PIM code in `src/pim/` and `develop` as an upstream mirror, to keep merges
  simple.
- One shared store with a links table, so notes, events, tasks and contacts can
  all link to each other.

**Learned**
- X4 Pro: ESP32-S3, 16 MB flash, 8 MB PSRAM, 800x480 panel, GT911 touch plus
  buttons, BM8563 RTC, no buzzer. Details in HANDOVER.md.
- The SDK's RTC wake timer only supports the RX8130. Calendar alarms will need
  the ESP32's own deep-sleep timer, and can only be visual.
- The SDK includes `BleKeyboardHost`, so Bluetooth keyboard input may be an
  option for typing notes.

**Design discussion (later the same day) — decided, and why**
- **Model B** (one item, several roles) over separate linked copies: a note
  becoming a task should be the same thing, edited once. Existing notes attach
  by two-way shared links.
- **Joplin:** E2EE + self-hosted Joplin Server rules out the device talking to
  it directly (it would need the master password and Joplin's encryption on an
  ESP32). Sync goes through a hub app instead. Measured the owner's Joplin
  database read-only (counts only): 360 notes, 1.25 MB text, 112 notebooks,
  0 tags, 0 to-dos, ~190 MB attachments. Size is not a concern if attachments
  are left out.
- **Hub with sync plugins** (the Palm Desktop/HotSync conduit idea), so the
  firmware speaks one protocol and service API changes never need a reflash.
  Order: device first, then desktop (where Joplin is easy via the Data API),
  then Android (Kotlin Multiplatform shared with the desktop).
- **Notebooks as categories** after seeing the owner's nested Joplin tree;
  picker = recent, pinned, browse one level at a time. Tags kept in the model.
- Calendar: Palm-level repeats, fixed-schedule repeating tasks (only the latest
  missed shown), local times with an optional time zone, untimed and multi-day
  events, alarms, week and month views. Subtasks are full items. Memo-style
  notes. Palm contact fields + birthdays + 4 custom fields.
- UI: portrait, Today/Launcher by choice with configurable widgets (incl.
  weather from Open-Meteo, source Off/Device/Hub/Both), app strip, remappable
  buttons, global search, quick note to Inbox, on-screen + BT keyboard.
- Captured as OpenSpec changes `core-data-model` (complete, validated) and
  `pim-apps-ui` (proposal + specs only).
- Chose an append-only checksummed log for the store over SQLite (saves
  roughly 400-600 KB of program space) and over one file per item (slow on FAT).
  Store goes in `/InkPIM/`, not `/.crosspoint/` (a disposable cache).

- Later still: Palm-faithful look; density and full-refresh are user settings;
  search matches all words in any order. Reviewing Palm screenshots: kept
  Palm's content-first view + Details popup, but rows sized for fingers
  (Palm's 3x scale gives ~3.8 mm rows, too small), and links/Link never hidden
  in a menu. Private records with a PIN. Decided **against an email client**
  (too much mail, too complex): share from native mail apps to the hub
  instead; added an optional item source for this. Added spec
  `pim-appearance`; updated `pim-items`, `pim-store`, `pim-item-screens`,
  `pim-navigation`.

- Bottom rows settled: record bar New / Edit / Link / Details, list bar New /
  Search / Show..., five-slot app strip including Home, rows always open on
  tap (no long-press). Link is context-aware and mixes role changes (Make it a
  task, Schedule it) with linking other items, so the owner's note -> task ->
  calendar workflow is one button. Owner wanted links never hidden in menus.

- Captured steps 3-5 as draft OpenSpec changes (proposal + specs):
  `hub-sync`, `joplin-plugin`, `android-hub`, so everything decided in the
  discussion is in a spec, not just in HANDOVER.md. Added birthdays and
  anniversaries in the calendar to `pim-item-screens`.
- **Renamed the project from InkPIM to CrossPalm** at the owner's request:
  folder `/home/ben/CrossPalm`, GitHub repo `zeroesandonesdev/CrossPalm`,
  branch `crosspalm` (old `inkpim` branch deleted), SD folder `/CrossPalm/`
  in the specs. `.venv` was recreated because it stores absolute paths. Older
  log entries above keep the old name on purpose. First `gh repo rename` went
  to the upstream remote by default and was refused (404); no harm done.

- **Renamed again, CrossPalm -> CrossPDA**, at the owner's request (avoids the
  Palm trademark in the name): folder `/home/ben/CrossPDA`, GitHub repo
  `zeroesandonesdev/CrossPDA`, branch `crosspda` (old `crosspalm` deleted), SD
  folder `/CrossPDA/`, capability `share-to-crosspda`. `.venv` recreated.

- Reviewed what else to consider and added it to the specs: a full **weather
  app** (owner asked for it; modelled on BigWeather), **OTA retargeting** (found
  `src/network/OtaUpdater.cpp:22` would install stock CrossPoint), **trash** and
  **backups** (SD card is the only copy until step 3), **UK date/time defaults**,
  **file import**, **book highlights to Notes**, **templates**. New specs:
  `firmware-updates`, `pim-weather`, `pim-import`, `reader-to-notes`.

- Checked that flashing keeps data: everything CrossPDA and CrossPoint keep is
  on the SD card, except NVS (device secret, time floor, hardware cache).
  App-image flashing keeps NVS; `firmware.factory.bin` wipes it (verified in
  the built image). Added flashing requirements to `firmware-updates`,
  settings-in-the-store to `pim-store`, and tasks 4.7 and 8.3.

- Owner asked for a **timeline view for Today**. Decided Today *becomes* the
  timeline (widgets form its Now block) rather than adding a separate screen;
  every past and future entry type is on by default and configurable; reach is
  a setting. New spec `pim-timeline`; `pim-home` reworked; store gains a
  time-range query (task 7.2) so pages are built on demand.

- Reviewed PDA expectations and offline use. Added specs `pim-offline`,
  `pim-clock` (silent alarms/timers: on-screen + frontlight, as the device has
  no audio), `pim-calculator`, `pim-security` (owner info, lock on wake, one
  PIN), and keyboard word suggestions in `pim-text-entry` (owner wants UK and
  US English and installable lists). FreeInkUI's keyboard has no suggestion
  support today, so this is new work. QR beaming and countdowns not chosen.

- Owner wants a persistent battery and date indicator. Found CrossPoint has
  battery + optional time in menu headers but no date, and the reader hides it.
  Added a status strip to `pim-appearance` (always on for PIM screens, on by
  default in the reader, status marks, minute updates by partial refresh).

- Wrote the step 2 design (`pim-apps-ui/design.md`) after checking FreeInkUI,
  display refresh, gestures, sleep, HTTP, fonts and time zones in the code.
  Found the status strip could not share the 56 px title row with
  finger-sized buttons (and CrossPoint's 44 px control-centre tap band
  overlapped it); owner chose a separate 32 px strip (content 616 -> 584 px,
  same row counts at every density). Font question settled: built-in Noto
  Sans and Ubuntu, both openly licensed.

- Settled step 2's open choices: word lists from SCOWL + wordfreq; weather adds
  feels-like, rain amount, humidity, dew point, visibility and cloud cover;
  the alarm-wake hardware test stays as step 1 task 1.1.

- Owner shared DateBk calendar mockups. Added Day/Week grid/Week boxes/Month
  views with a one-tap view row, a modular view framework (owner wants to
  try other views while testing), floating to-dos (new task flag in
  `pim-items`), and a New menu for appointments and to-dos. Owner declined
  status, advance notice, quick date buttons, day journal, linked
  note/contact from New and an alarm list for now.

- Owner asked how books are reached. Kept wake -> Today (owner chose this over
  resuming the book, as CrossPoint does), made the reading widget on by
  default with progress, and added Continue reading / Library button actions.
  Declined a Books slot in the app strip.

- Owner asked for note export and bold/italic/underline. Added spec
  `pim-export` (.txt/.md, note/notebook/all, plain Markdown chosen over front
  matter, so re-import makes new notes) and formatting in `pim-text-entry`.
  Owner chose formatted-while-editing with markers hidden, which replaced
  design D10's "edit raw Markdown" with a styled editor; underline stored as
  `<u>` for Joplin compatibility.

- Resumed in `~/CrossPDA`. Another chat had set up a Windows emulator that
  builds the fork from GitHub; relaunched it. Implemented task 2.3: OTA
  release URL is now build flag `CROSSPDA_RELEASES_URL`, empty by default, so
  default builds show "Updates are not available for this build" and never
  turn on Wi-Fi (no CrossPDA release process exists yet). Four review agents
  found nothing blocking; accepted fixes applied, README and a power nit
  deferred. Owner accepted the behaviour, wants OTA from their GitHub later,
  and **has no X4 Pro yet**, so testing is emulator-only for now.
- Task 2.1: empty `lib/PimStore/` library, X4 Pro only via a shared
  `[crosspda]` section (reviews pointed out the release envs would otherwise
  miss it, and that only a compile flag keeps other boards free of it).
  Baseline flash 5,360,478 B.
- Owner confirmed nothing may change the original CrossPoint GitHub repo:
  disabled pushing to `upstream`. Task 2.2: PC test wiring `test/pim_store/`
  (glob of `lib/PimStore/src/*.cpp`; device code goes in `src/device/`, D11).
  Set up PC tests: cmake via pip, owner installed zlib/expat headers. Whole
  suite 1,183/1,183 passing.
- Task 2.4: file layer `pim::FileSystem` (`lib/PimStore/include/PimFileSystem.h`),
  SD version in `src/device/`, fake card in `test/pim_store/MemoryFileSystem.*`
  (power cut at any byte, or a failed write with power on). Review found that
  SdFat's rename is not atomic (a cut mid-rename leaves two names on one data
  chain), so the layer has no rename and design D2 compaction now writes
  numbered generations `records-<N>.log` instead of `.tmp`/`.bak` renames.
  Added `truncate` so a failed append can be rolled back. 1,197 tests pass.
- Tasks 3.1-3.2: `docs/pim-record-format.md` (format version 1: entry header,
  tag numbers for every spec field, value encodings, CRC, settings with fixed
  IDs) and `lib/PimStore/*/PimEntry.*` (encode/decode, CRC32, unknown fields
  kept). Reviews: max entry cut from 16 MiB to 1 MiB (must fit in 8 MB PSRAM),
  and a no-copy `checkEntry`/`FieldReader` path added so the log scan doesn't
  make many small allocations in internal RAM (anything under 4 KB goes
  there). Open in the doc: settings vs. sync, Joplin ID import.
- Task 3.3: `PimIds.h` (record IDs, copy ID, `VersionClock` hybrid clock) with
  `RandomSource`/`WallClock` interfaces; device versions in
  `src/device/PimDevice.cpp` (`esp_fill_random`, TrustedTime). Design D8
  changed: no `bootloader_random_enable()`, because ESP-IDF warns it is unsafe
  while the ADC is in use (battery monitor); IDs need uniqueness, not secrecy.
  Mixing the Wi-Fi MAC into the copy ID was rejected (hardware ID in synced
  data). 1,220 tests pass.
- Owner gave standing approval to finish step 1 (`core-data-model`), commit
  and push each task without asking; blockers are skipped and listed at the
  end (recorded in HANDOVER.md Next steps).
- Tasks 3.4-3.5: `pim::Log` (`lib/PimStore/*/PimLog.*`) opens the store: loads
  the newest complete generation plus any newer incomplete ones (latest version
  wins), trims a save cut off by power loss, copies a damaged file once, and
  opens newer-format stores read-only. Reviews found the first scan design
  too slow for the 2 s open budget (1 MiB memmove per 16 KB) and unsafe on
  read errors (could trim saved data); fixed with a 2 MiB window and a rule
  that a read error refuses saves and trims nothing. Large buffers use checked
  PSRAM allocation (`HalMemory`) so running out fails the open, not the
  device. Added `FileSystem::listDir` and `copyFile`.
- Task 3.6: `Log::compact()` writes the live records to `records-<N+1>.log`
  with a header and a "compaction complete" marker (record count + CRC of all
  earlier bytes), then deletes every other generation except the one it
  replaced. Reads in file order in spans of up to 1 MiB and writes in 256 KB
  batches (each append syncs; only the last matters). `shouldCompact()` uses
  D2's thresholds. Review found that a final write which reaches the card but
  reports failure could leave a complete-looking file hiding later saves;
  such a file is now removed or emptied. Added task 4.8 (who triggers
  compaction: the store, after open and when idle). Not yet measured on the
  device: compaction time (task 8.1).

**Open**
- ~~Open-licence font (step 2).~~ Settled 2026-12-06: built-in Noto Sans / Ubuntu.
- ~~Openly licensed word-frequency lists (step 2).~~ Settled 2026-12-06: SCOWL + wordfreq.
- Only ~1.2 MB of app flash is free. Watch the binary size as the apps grow
  (options in HANDOVER.md, Gotchas).
- The owner needs to flash a stock build to prove the flash path works.
- Storage format: custom record files or SQLite (with 8 MB PSRAM). Undecided.
