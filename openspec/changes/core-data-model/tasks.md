# Tasks: core-data-model

## 1. Hardware checks (early: results feed the pim-apps-ui change)

- [ ] 1.1 Build a throwaway test firmware (branch `spike/wake-timer`, not merged) that draws a timestamp, enters deep sleep with `esp_sleep_enable_timer_wakeup` set to 2 minutes, wakes and draws again; verify on the X4 Pro that it wakes unattended and that the BM8563 time survives, and record the result and wake current, if measurable, in HANDOVER.md
  - Note (owner, 2026-12-23): the spike firmware won't be built. `pim-apps-ui` 10.4 now uses the ESP32-S3 timer wake in hops (design D15), and the owner's 10.4 device test answers this check: unattended wake, BM8563 time kept, and sleep current after hops (HANDOVER device checklist item 10). Tick it when that test is recorded.
- [ ] 1.2 Build a throwaway test firmware (branch `spike/ble-keyboard`) using the SDK's `BleKeyboardHost` to pair a Bluetooth keyboard and echo typed text into a FreeInkUI text field; verify typing (including Shift, Backspace and Enter) works on the X4 Pro, and record the keyboard model and result in HANDOVER.md
- [ ] 1.3 Measure free PSRAM on the stock `x4pro` build with a large EPUB open (serial log), and record it in HANDOVER.md as the ceiling for the store's 4 MB text budget

## 2. Library skeleton and file layer

- [x] 2.1 Create `lib/PimStore/` with a `library.json` and an empty store class, add it to the firmware build, and verify `pio run -e x4pro` still succeeds; record the firmware size as the baseline
- [x] 2.2 Create `test/pim_store/` with CMake and GoogleTest wiring modelled on `test/clipping_store`, register it in `test/CMakeLists.txt`, and verify a trivial test runs on the PC
- [ ] 2.3 Make the OTA release location a build flag (D15) pointing at CrossPDA releases, disabled when empty; verify on the X4 Pro that the update menu offers no CrossPoint release and makes no request when disabled
- [x] 2.4 Implement the file-access layer (D10) over `Storage`, plus an in-memory fake for host tests that can cut a write short at any byte; verify with host tests for append, read, truncate and torn writes

## 3. Record format and log

- [x] 3.1 Write `docs/pim-record-format.md`: entry header, tag numbers for every field in specs `pim-items`, `pim-organisation`, `pim-links` and `pim-recurrence`, encodings and CRC; verify every spec field has a tag
- [x] 3.2 Implement entry encode and decode with CRC32 and preserved unknown fields; verify host tests for round trips, unknown-field preservation and rejection of a bad CRC
- [x] 3.3 Implement 128-bit IDs, the copy ID and hybrid-clock versions (D7, D8); verify host tests for ID format and uniqueness, and for versions increasing when the clock is set back
- [x] 3.4 Implement opening the log (scan, latest version wins, skip damaged entries by finding the next magic, keep a copy of a damaged file) and appending; verify host tests for the `pim-store` scenarios on power cuts and corrupted records
- [x] 3.5 Implement the format-version check and read-only mode for newer stores; verify the "newer format" scenario in a host test
- [x] 3.6 Implement compaction into numbered log generations, with no renames (D2); verify host tests that a cut during compaction at any step reopens with no lost records

## 4. Items and roles

- [x] 4.1 Implement items (title, body, created and changed times) and the in-memory index with the 4 MB text budget (D4); verify the `pim-items` title and body scenarios and that over-budget bodies are read from SD in host tests
- [x] 4.2 Implement adding and removing roles in place, with role fields discarded on removal; verify the role scenarios in `pim-items`
- [x] 4.3 Implement note sort positions, task fields (priority 1-5, done, completion date, floating flag), contact fields (labelled phones and emails, birthday without year, shared custom labels), the private flag and the optional source; verify the matching `pim-items` scenarios
- [x] 4.4 Implement event fields (all-day or timed, multi-day, location, empty time zone, alarm offsets, end-before-start rejected); verify the matching `pim-items` scenarios
- [x] 4.5 Implement deletion markers for items, read markers for every record type, and exclude deleted records from all queries; verify the `pim-store` deletion scenario (notebooks, tags and links are deleted in section 5)
- [x] 4.6 Implement the trash (D13): trashed time, hidden from queries, restore, purge after 30 days or on request; verify the `pim-store` "Thirty days later" scenario (the link scenarios are task 5.6)
- [x] 4.7 Implement CrossPDA settings as store records (included in backups, never in NVS or `/.crosspoint/`); verify the `pim-store` settings scenario
- [x] 4.8 Run compaction from the store when `Log::shouldCompact()` is true, at open, never inside `Log::append`, and return how long it took; verify a host test that a store over the thresholds is compacted on open. The firmware code that owns the store (step 2) logs the time over serial and calls `compactIfNeeded()` after saves when idle

## 5. Notebooks, tags and links

- [x] 5.1 Implement notebooks (tree, sort positions, cycle rejection, delete only when empty, default notebook, "Inbox" on a new store) and subtree queries filtered by role (D5); verify all `pim-organisation` notebook scenarios
- [x] 5.2 Implement link records with indexes from both ends (D6) and the `attached` type (no duplicates, no self-links); verify the `pim-links` attachment scenarios
- [x] 5.3 Implement `subtask-of` (one parent, ordered, nested, no cycles, progress counts); verify the `pim-links` subtask scenarios
- [x] 5.4 Implement tags as records with `has-tag` links and case-insensitive unique names; verify the `pim-organisation` tag scenarios
- [x] 5.5 Implement delete cascades (links removed, subtasks become top-level, other items untouched); verify the `pim-links` deletion scenarios
- [x] 5.6 Hide links that touch trashed items and bring them back on restore; verify the `pim-store` trash scenarios "Undo a mis-tap" and "Trashed parent"

## 6. Recurrence

- [x] 6.1 Implement the RRULE subset parser and writer (FREQ, INTERVAL, BYDAY with 1st-4th ordinals, BYMONTHDAY, UNTIL), rejecting anything else; verify round trips and rejections in `test/pim_recurrence/`
- [x] 6.2 Implement occurrence expansion for a date range, including multi-day events and excluded dates; verify the `pim-recurrence` pattern, end-date and range scenarios, with dates checked against a real calendar
- [x] 6.3 Implement changed occurrences (`occurrence-of` links with the original date) and deleting a series with them; verify the matching `pim-recurrence` scenarios
- [x] 6.4 Implement fixed-schedule repeating tasks with the last-handled date: next, latest missed, complete and skip; verify the `pim-recurrence` task scenarios

## 7. Search and shared fixtures

- [x] 7.1 Implement words-in-any-order search over titles and bodies, including bodies over the budget, with title matches listed first; verify the `pim-store` search scenarios
- [x] 7.2 Implement listing items by created, changed or completed time within a range, using an in-memory time index; verify the `pim-store` time-range scenario and that a query touches only items in range
- [x] 7.3 Create `test/pim_fixtures/` with example logs, their expected contents as JSON, and RRULE cases with expected occurrences (D12); verify the C++ tests load and pass every fixture
- [x] 7.4 Implement backups (D14): on request, weekly, before an update, keep the newest four (install backups counted separately, newest two), restore with a safety backup first; verify the `pim-store` backup scenarios and, for the `firmware-updates` pre-update backup scenario, that a failed backup is reported (the OTA call is added when the firmware first opens the store, step 2)

## 8. On-device integration check

- [ ] 8.1 Add a temporary debug hook (serial command, compiled only into the `x4pro` debug environment) that creates sample data matching the measured Joplin size (360 items, 112 notebooks, 1.25 MB text) and reports open time, compaction time, PSRAM and firmware size; verify on the X4 Pro that open is under 2 s and that the store's added code is within the 120 KB budget, and record the figures in HANDOVER.md
  - **Hook built (2026-12-23):** `CMD:PIMSAMPLE JOPLIN` (360 items, 112 notebooks, 1.25 MB) and `CMD:PIMSAMPLE COMPACT` in the `x4pro` build's serial test hooks (not in `x4pro-gh_release`); they report create, open and compaction times, PSRAM and heap. The device run and figures remain; see HANDOVER's device checklist, item 5.
- [ ] 8.2 Power-cycle the device during repeated saves from the debug hook (at least 10 times), and verify every reopen loads cleanly with no lost saved records
- [ ] 8.3 Flash-over check: with sample data, changed CrossPDA settings, a saved Wi-Fi network and a book in progress, flash a newer build with `pio run -e x4pro -t upload`, then with the web installer's "Custom .bin" using `firmware.bin`; verify after each that all of them survive, and record in HANDOVER.md which offset the web installer writes

## Workflow follow-up

- Update HANDOVER.md and SESSIONS.md with the results and commit and push them, per the owner's global instructions.
- Archive the change once all tasks are done and reviewed.
