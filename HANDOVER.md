# CrossPDA — handover

Current state of the project. Rewritten in place; the dated history is in
[SESSIONS.md](SESSIONS.md).

## What this is

CrossPDA is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
(open-source ESP32 e-reader firmware, MIT licence) that adds a Palm-Pilot-style
personal information manager to the **Xteink X4 Pro**:

- **Notes, Calendar, Contacts, Tasks**, all backed by **one shared store** so any
  item can link to any other (a note with a calendar entry, a task on the
  calendar, a contact linked to a note, a note turned into a task).
- A Palm-style launcher as the home screen; the CrossPoint e-reader stays as one
  of the apps.
- Look and feel is *Palm-inspired* (layout, button bar, speed), not a copy of
  Palm OS artwork or fonts.

The owner is not upstreaming this: CrossPoint's `SCOPE.md` is reading-only, so a
PIM would not be accepted there.

## Target hardware (Xteink X4 Pro)

From `platformio.ini` `[env:x4pro]` and `freeink-sdk/docs/xteink-x4pro-support.md`:

- ESP32-S3, **16 MB flash, 8 MB octal PSRAM** (board `esp32-s3-devkitc1-n16r8`).
  Far roomier than the X4's ~380 KB, but code shared with CrossPoint must still
  respect its memory rules.
- 800x480 e-ink panel (SSD1677, with UC8179/UC8279 variants auto-detected).
- GT911 touch plus physical buttons. Frontlight (warm/cool).
- **RTC: BM8563** (PCF8563-compatible) at I2C 0x51, supported by
  `freeink-sdk/libs/hardware/Rtc`. Note: the SDK's `Rtc::armWakeTimer()` only
  supports the RX8130, **not** the BM8563.
- **No buzzer or haptics** (`FREEINK_CAP_BUZZER` / `FREEINK_CAP_HAPTIC` are off for
  X4 Pro), so alarms can only be visual.
- SD card (native SDMMC), Wi-Fi, BLE. The SDK has `BleKeyboardHost`, so a
  Bluetooth keyboard may be usable for typing notes (not yet tested).

## Repository layout

- `/home/ben/CrossPDA` (inside WSL, not `/mnt/c`, for build speed).
- Remotes: `origin` = github.com/zeroesandonesdev/CrossPDA (the fork),
  `upstream` = crosspoint-reader/crosspoint-reader.
- Branches: **`crosspda`** = our work. `develop` = untouched mirror of upstream;
  merge `upstream/develop` into `crosspda` to pick up CrossPoint fixes.
- Planned: the store in `lib/PimStore/` (builds into firmware and host tests),
  PIM screens in `src/activities/pim/`, host tests in `test/pim_*`. Touch
  CrossPoint's own code as little as possible (mainly the home screen and Home
  key), so upstream merges stay easy.
- Upstream code: `src/activities/` (screens), `src/components/`, UI toolkit
  FreeInkUI in `freeink-sdk/libs/ui/FreeInkUI` (submodule `freeink-sdk`).
- Upstream's `AGENTS.md` / `CLAUDE.md` and `.agents/rules/` describe CrossPoint's
  coding, memory and UI rules. They are worth following for code quality; their
  PR/commit approval rules are for upstream contributions.

## Build and flash

```sh
cd /home/ben/CrossPDA
source .venv/bin/activate        # pioarduino PlatformIO Core 6.1.19, Python 3.13
pio run -e x4pro                 # build
pio run -e x4pro -t upload       # flash over USB (owner does this; replaces device firmware)
```

**Flash budget (design D21):** every X4 Pro build ends with a line like
`Flash budget: 6,2xx,xxx of 6,356,992 B (97% of the 6,553,600 B app slot)`
and fails if the program passes 97% of the app slot. The limit was 95%
(6,225,920 B) until 2026-12-25, when the owner raised it for device sync
(hub-sync 7.1: session, export and TLS left 418 B under 95%). The X4 Pro envs
set it with `custom_flash_budget_percent = ${crosspda.flash_budget_percent}`;
an env without the option gets 95%. It uses the same figure as PlatformIO's
`Flash:` line; the real `firmware.bin` is a few KB bigger (headers and
padding), which the 3% margin covers (about 196 KB). The check is `scripts/check_flash_budget.py`, added to the X4 Pro envs
through the `[crosspda]` section of `platformio.ini`. To see it fail, run
`CROSSPDA_FLASH_BUDGET_PERCENT=50 pio run -e x4pro`. A failed check stops the
build and `-t upload` before `firmware.bin` is written, but an older
`firmware.bin` from an earlier build stays in `.pio/build/x4pro/`.

**Build cache:** `build_cache_dir = .cache` speeds up rebuilds, but SCons never
cleans it (it reached 150 GB in three weeks). `scripts/prune_build_cache.py` runs
at the start of every `pio run` and deletes entries no build has used for 7 days;
SCons updates an entry's time on each hit, so entries still in use stay. Heavy work
can still reach about 50 GB in a week. `.cache` is always safe to delete when no
build is running. Test: `python3 test/test_prune_build_cache.py`.

**PC tests** (GoogleTest; store tests in `test/pim_store/`):

```sh
source .venv/bin/activate          # has cmake 4.5 and clang-format 21 (pip)
cmake -S test -B build/test        # once; fetches GoogleTest
cmake --build build/test --target PimStoreTest -j8
ctest --test-dir build/test -R PimStoreTest --output-on-failure
ctest --test-dir build/test -j8    # whole suite: 1,588 tests, all passing (2026-12-10)
```

- Needs system packages `zlib1g-dev libexpat1-dev` (for CrossPoint's own
  font/XML tests). Install them from a normal WSL terminal: `sudo` can't ask
  for a password through Claude Code's `!` prompt.
- Formatting: `./bin/clang-format-fix -g` (changed tracked files); new
  untracked files need `clang-format --dry-run --Werror <file>` or `-i`.
- `upstream` push URL is set to `DISABLED-no-push-to-crosspoint`, so nothing
  can be pushed to CrossPoint's repo by accident; fetching still works.

- The venv was created with `uv venv --python 3.13 --seed .venv` because the
  system Python 3.14 lacks `python3-venv` (installing it needs sudo). Then
  `uv pip install 'https://github.com/pioarduino/platformio-core/archive/refs/tags/v6.1.19.zip'`.
- Clone with `--recursive`; the `freeink-sdk` submodule is required.
- Output: `.pio/build/x4pro/firmware.bin`. It can also be flashed with the web
  installer at crosspointreader.com ("Custom .bin") or
  `esptool.py --chip esp32s3 --port /dev/ttyACM0 --baud 921600 write_flash 0x10000 firmware.bin`.

## Releases (owner's steps)

CrossPDA releases are X4 Pro only, built by `.github/workflows/release.yml`
when a GitHub release is published (the inherited CrossPoint release,
release-candidate and font workflows were replaced or removed, owner
2026-12-24). Nothing is published until the owner does it.

1. Set `release_version` in the `[crosspda]` section of `platformio.ini` (starts at
   `0.1.0`; own number line, not CrossPoint's; not named `version`, because the
   emulator build reads every `version =` line), commit and push `crosspda`.
2. On GitHub: Releases -> Draft a new release, tag `crosspda-v<version>`
   (e.g. `crosspda-v0.1.0`) on branch `crosspda`, then Publish. For a test
   build tick "pre-release" and tag `crosspda-v<version>-rc<n>`; it is built
   from `x4pro-gh_release_rc` and never offered as an update (the updater reads
   `releases/latest`, which skips pre-releases).
3. The workflow refuses any other tag, builds `x4pro-gh_release` (or `_rc` for
   a pre-release), and attaches
   `crosspda-<version>-x4pro.bin` (app image, what updates download),
   `crosspda-<version>-x4pro-factory.bin` (full image from 0x0) and `LICENSE`.
   Watch it under Actions; a failed run attaches nothing. Devices see the new
   release at once but find no file until the run finishes (harmless). If it
   fails (for example the 95% flash budget check), re-run the job after a fix,
   or delete the release and its tag, fix, and publish again. Don't turn a
   pre-release into a full release: that doesn't rebuild, and the rc build
   would be offered as an update; publish a new tag instead.
4. First flash: `esptool.py --chip esp32s3 write_flash 0x10000
   crosspda-<version>-x4pro.bin` keeps saved settings (if an earlier update
   left the device running from the second slot, use the factory image once).
   The factory image (`write_flash 0x0 ...-factory.bin`) wipes NVS (see
   Gotchas); the SD card is untouched either way.
5. After that: Settings -> Check for updates. Only the release builds carry
   the URL and the CrossPDA version (`x4pro` dev builds have no URL, so they
   never update themselves; they still show CrossPoint's `2.1.0-dev-<branch>-<sha>`
   from `scripts/git_branch.py`, while releases show `0.1.0`). The update
   screen shows the raw tag ("crosspda-v0.1.0").

## Status

- Version: unmodified upstream CrossPoint at `68d2bc00` on branch `crosspda`.
- Stock `pio run -e x4pro` **builds successfully** (about 4 minutes from a cold
  cache). RAM 34.5% (113,140 of 327,680 B internal DRAM, not counting PSRAM);
  **flash 81.8%** (5,362,782 of 6,553,600 B app partition).
- **The owner has no X4 Pro yet** (as of 2026-12-06). All testing is in the
  Windows emulator (below); every on-device check (hardware tasks 1.1-1.3, the
  on-device parts of 2.3 and 8.3) waits for the device.
- **Size baseline (task 2.1, empty `lib/PimStore/`):** `pio run -e x4pro` RAM
  113,140 B, flash **5,360,478 B** of 6,553,600 (81.8%). Compare later store
  and UI work against this. The organiser is X4 Pro only: the `[crosspda]`
  section of `platformio.ini` adds `PimStore`, `PimUi` and `CROSSPDA_PIM=1` to `x4pro`
  and both `x4pro-gh_release` envs; store-using code goes behind
  `#if CROSSPDA_PIM` (design D11).
- Task 2.3 done in code (updates off unless `CROSSPDA_RELEASES_URL` is set; see
  Gotchas). Owner accepted the behaviour on 2026-12-06.
- **Store progress (step 1, `core-data-model`):** groups 2-7 done (2.3 on-device
  check open). `lib/PimStore/` has the log (`PimLog`: generations, open, append,
  compaction), the item codec (`PimItem`) and the store (`PimStore`: items,
  roles, trash, settings, simple queries), plus `PimRecords` and
  `PimOrganise.cpp` (notebooks, links, subtasks, tags), `PimRecurrence`
  (RRULE subset, date maths, occurrence walker) and `PimRepeats.cpp`
  (occurrences, changed occurrences, repeating tasks), `PimSearch.cpp` (text
  search, time index) and `PimBackup.cpp` (backups, restore). Shared fixtures
  for the Kotlin apps are in `test/pim_fixtures/` (see its README). Firmware
  code uses the store through `PimService` (step 2, below). Host tests:
  `ctest --test-dir build/test -R 'PimStoreTest|PimRecurrenceTest'` (176
  tests). Next: group 8 (on-device checks), which needs the X4 Pro.
  Planning for steps 1-2 is captured in OpenSpec (below).
- **UI progress (step 2, `pim-apps-ui`):** group 1 (1.1-1.16) done; group 2 (Notes) done (2.1-2.5); group 3 (Tasks) done (3.1-3.7); the owner's review of 2026-12-08 added 3.3-3.4 and 3.6-3.7 (Back in every action bar, record bar Back/New/Delete/Details, tap-to-edit notes with ruled lines, New makes a subtask, Details menu with Add note and linked items, task categories as tags; design D28). 3.5 (the plain note editor) was brought forward from 7.2 at the owner's request. Group 4 (Calendar) done (4.1-4.8: the Calendar screen, Show..., New, the event view and repeating-event edits). Group 5 (Contacts) was split by the owner on 2026-12-09 into 5.1 list, 5.2 view, 5.3 editing; all three are done (2026-12-10). Group 6 (6.1-6.4: Link picker, Details menu, global search, templates) done 2026-12-10. Group 7 (styled editor): 7.1 (the caret map, `PimStyledEdit`) and 7.2 (the styled note editor) done 2026-12-10; 7.3 (word-list generator) and 7.4 (word suggestions and typing aids) done 2026-12-11. Owner review of 2026-12-11 added group 16 (design D36, D37): Calendar Events/Tasks modes without notebooks (16.1-16.2), Week boxes with the shown day double and no week-number box (16.3), a link search screen with role tabs replacing recent items and long popups (16.4), and one Settings screen for reader and organiser in the organiser's look (16.5-16.6). group 8 (Today) done 2026-12-11: 8.1 timeline page builder (`PimTimeline.*`, settings in area 3 tags 3-11) and 8.2 Today screen (`TodayScreen`, `PimToday.*`, `PimRowText.*`, widget settings in area 3 tags 12-14, row icons). Group 9 (weather) under a standing approval (commit and push each task, stop after group 9): 9.1 parsing and cache (`PimWeather.*`) done 2026-12-11; 9.2 fetching at sleep, Update and place search (`PimWeatherFetch.*`, `WeatherPlacesScreen.*`, settings area 5) done 2026-12-12; 9.3 weather screens, weather on Calendar, events and Today, weather settings page done 2026-12-12. Group 9 is finished except 9.4 (a real fetch on the device, the owner's check). Group 10 (clock and alarms) under a standing approval (commit and push each task, stop after group 10; 10.4 is a device check): 10.1 time zone evaluator (`PimTimeZone.*`) and 10.2 Clock app (`ClockScreen`, `PimClock.*`, settings areas 6 and 11) done 2026-12-12; 10.3 wake scheduler (`PimWake.*`, `PimIanaZones.*`, event alarm notices while awake) done 2026-12-12; 10.5 zoned events shown in device time (`PimEventTime.*`) done 2026-12-12. Group 10 is finished except 10.4, which needs the owner's hardware check 1.1 (core-data-model) first. Group 11 (lock, PIN, private) under a standing approval (commit and push each task, stop after group 11): 11.1 PIN and private items (`PimPin.*`, `PinPadScreen`, the `PimStore` private filter) and 11.2 lock on wake and owner information (`PimLock.*`, `PimWakeLock.*`, `LockRtc`) done 2026-12-12. Group 11 is finished. 7.5 (Bluetooth keyboard) skipped by the owner until the device checks. Group 14 (Calculator) done 2026-12-12: 14.1 engine `lib/PimUi` `PimCalculator.*` (immediate execution, pocket-calculator %, owner choices), `CalculatorScreen` from the Launcher, memory and shown number in settings area 12, Copy to note (new note titled with the number, or appended to a note picked in the link search). Group 13 (Reader) under a standing approval (commit and push each task, stop after group 13): 13.1 Send to Notes done 2026-12-12 (`PimHighlights.*`, `PimReaderNotes.*`, a 4th "Notes" selection button, settings area 9 tags 2-3); 13.2 done 2026-12-12 and reworked the same day at the owner's request: one reading status bar, CrossPoint's own, at the Bottom or Top (Settings > Reader > Status Bar Position, area 2 tag 7), its clock updating every minute, and the date in CrossPoint's header clock. Group 13 is finished. Owner change 2026-12-12: Home is always the Launcher (the Home button: tap Launcher, hold Today), the strip's first slot is Today, and the Home screen setting is gone (area 3 tag 1 retired; `STR_PIM_HOME`, `STR_PIM_HOME_SCREEN` removed). Group 17 (copy and paste, D38, owner 2026-12-12, RAM only): 17.1 done (clipboard in `PimService`, PSRAM, 64 KB, cleared on sleep, on hiding private items and on the PIN lock; Copy/Cut/Paste in the note editor's suggestion bar; Copy in Details; pure parts in `lib/PimUi` `PimClipboard` and `StyledDoc::selectedText`/`paste`); 17.2 done (a 5th Copy button in the reader's selection bar; Copy and Paste in single-line fields; search, owner info, alarm label and place rename moved from CrossPoint's keyboard to the organiser editor's title mode; dates, PIN and CrossPoint's own fields have no Paste). Import and export done 2026-12-21 (group 12): Settings → Organiser → Import picks a `.vcf`/`.ics` file or a Joplin export folder ("Import this folder") in the Files browser's import mode; a summary popup lists added, updated, unchanged and skipped. Re-imports match by source reference (UID, else path plus name; Joplin: export-relative path) and keep device edits unless the file changed (file-side hash in source field tag 36, `docs/pim-record-format.md`). Export: a note's Details → Export, or Settings → Organiser → Export → All notes / A notebook, then `.md` or `.txt`, into `/CrossPDA/export/<YYYY-MM-DD HHMM>/` (" (2)" in the same minute). Code: `lib/PimUi` `PimImport*`, `PimImportFiles`, `PimExport`; `src/activities/pim/PimTransfer` (loop task, render lock, progress popup). As-built details in design D17 and D23. The owner's real 360-note Joplin export and timings are device checklist item 20. Offline states done 2026-12-21 (15.1): the weather screens never show a failure popup. The Weather screen's age line reads "5 h old", "5 h old · Loading" or "5 h old · Offline" (or the failure text); with no forecast it says "Weather needs Wi-Fi". The Agenda weather row and each saved place show "12°C · 5 h old" (`pim::ui::formatForecastAge`, `joinWithDot`; no age when `fetchedAt` is 0, because the clock was unset). Place search offline says "Place search needs Wi-Fi"; a failed places Update is an inline line. `StatusMark::Offline` is set when a weather job finds no network (`PimWeatherFetch.cpp` `markNetwork`), and cleared when a job gets past the join, when weather is turned Off, or as soon as Wi-Fi is connected by any path (`pim_weather::clearOfflineIfOnline`, polled from the strip check each second). RAM only. Not done: the Sync scenario waits for hub sync, which doesn't exist (the Launcher tile stays greyed); OTA and clock sync are shared CrossPoint code and already say "No networks found" / "Wi-Fi not connected", so they were left unchanged to keep the X4 build the same. Share from a book done 2026-12-19 (15.5, owner): from a book, every Share New and Add to opens the item instead of "Done". A note opens in the note screen (`ShareScreen::editNote`), with the caret after a blank line below the text; Back keeps it as saved, OK saves the edit (unused empty lines are dropped, and nothing is saved if nothing changed). Tasks, events and contacts open in their views. Leaving returns to the book's page. Shares from notes and item views still say "Done". `pim::ui::sendHighlight` takes an optional `RecordId* saved`. App strip spacing done 2026-12-19 (15.4, owner): the five strip labels are equally spaced. Each slot is its label plus equal padding (`pim::ui::appStripSlots`, measured by `pim_bar::appStripSlots`), falling back to equal slots if the labels don't fit or a slot would be under 48 px. `PimScreen`, the reading bar (`pim_bar::appStrip`) and CrossPoint list screens (`pim_bar::drawAppStrip`, taps by `appSlotAt` over the same slots) all use it, so the labels sit in the same places and at the same height everywhere. 15.2 layout sweep done 2026-12-19. Organiser screens run in portrait only: outside the reader the UI is always drawn portrait, and the Calendar's landscape layouts are not reachable on the device. Every screen was swept in the emulator at Small, Medium and Large row size (Row size changes only the PIM list rows and the Agenda rows). Fixed: (1) the action bar's top rule stays solid above greyed actions (`PimScreen` greys below the rule; Launcher tile greying clipped to the content); (2) organiser popups stay inside the content band and scroll there (`OptionPopup::limitTo`, organiser-only, set by `PimScreen::ensurePopup`); (3) Calendar Tasks-mode rows have 12 px side margins and a 12 px gap before the date; (4) Day-view event blocks are inset from the right edge; a short cut block keeps one whole line; (5) every Agenda run of entries shows a piece of line, a quarter row short of its ends, so single entries on later pages have one and no stub reaches a day separator; (6) item-view link titles sit in the labelled rows' value column; (7) the contact name picker is titled "Name" (`STR_PIM_NAME`); (8) Notebooks headings sit 14 px below the row above; (9) Library cover titles are never broken mid-word (small font, then one line with "..."); (10) selection handles stay 4 px in from the text area's sides; (11) Files' Back row with the strip is the 64 px action bar, so Back sits where it does in other apps; (12) the date picker has 8 px side margins and an 8 px gap under the title row; (13) organiser settings pages have no row separators (the SDK showed them only under label-only rows) and a 20 px label-value gap. Not changed: the 13-cell Contacts letter index (owner design D40) is 45 px a cell, under 48; the owner kept 13 cells on 2026-12-19; Files keeps CrossPoint's header (no title tab); Books rows don't follow Row size. Not reachable: weather screens with data (no forecast on the card; use the dummy weather in test/pim_ui/weather). Library Covers done 2026-12-19 (30.5, owner request 2026-12-18; D42): a List/Covers chip at the Library title row's right, using the category chip's slot. It is saved in settings area 9 tag 5 (absent = List; `ItemSettings::libraryCovers`). Covers is a grid of cells at least 150x250 px, at least 3 cells (`pim::ui::coverGrid`), so 3x2 in portrait. It pages like the list, with Earlier / N more cells. Covers are CrossPoint's own `thumb_200.bmp` files (one height in every orientation, so one cached file per book; scaled down in landscape). Existing ones are found when the page is read. Missing ones are made one per loop pass after the page is drawn, holding RenderLock for about 1 s each. This is skipped while an activity change is pending or a popup is open. Failures are remembered until restart (64 path hashes in PSRAM). A book with no cover shows a box with its title. Group 30 is complete. Note screen done 2026-12-19 (30.6, owner request 2026-12-18; D42): new and existing notes open one screen, `PimEditorActivity::Mode::Note`. It has a one-line Title in the heading font, a 2 px divider, then the styled Body with the format row, the bar and the keyboard. Each field shows a grey "Title" or "Body" guide while it is empty. Tapping a field types in it. Enter or Down in the title goes to the body, and Up from the body's first row goes back. A format button moves to the body. Title paste is single-line (`pasteSingleLine`). OK returns "title\nbody", which `pim::ui::noteFromScreen` (`PimNoteEdit`) splits at the first newline, trimming the title. A new note with neither a title nor a body is not made, and a body with no title is saved untitled. The first-line-is-the-title rule is gone from these paths; `noteFromEditor` remains for Share and highlights. `PimScreen::newNote` heads the screen "New note"; `NoteViewScreen::edit` heads it "Edit note", with a title tap putting the caret in the title and a body tap at the tapped place. Known limits: a long title shows only its caret line; a title edit now also opens the body, so a note too big for `StyledDoc::open` (over 900 KB, or a failed PSRAM probe) can't be renamed; clearing both fields of an existing note saves an empty untitled note. Group 30 Files done 2026-12-19 (30.7-30.8, owner request 2026-12-18, CROSSPDA_PIM only): Files always opens in the organiser look with the app strip (`ActivityManager::goToFileBrowser`). There is no header "<"; the Back row (left quarter) sits above the strip, with the path line above it (`UiListActivity::organiserFooterTop()`). Back goes up a folder and goes home at the root; the folder chooser cancels instead. Tapping an app while choosing a folder abandons the move or copy. The firmware picker keeps CrossPoint's look. Copy in a file's long-press popup (Open, Delete, Rename, Move, Copy) uses the Move chooser with "Copy to" and "Copy here"; "Copy here" also works in the file's own folder. It copies the file alone, with no cache, bookmarks or highlights. A taken name becomes "name (2).ext", up to (99) (`pim::ui::numberedFileName` in `PimBooks`). The copy uses a 4 KB buffer, which comes from internal RAM because `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` is 4096. It feeds the task watchdog after each block, shows a blocking "Copying..." popup, and deletes the partial copy on failure. Afterwards it marks the library dirty and calls `sleepImageChanged`. Device check: copy a 50 MB+ file (no watchdog reset; no surprise input afterwards). X4 build unchanged; x4pro 5,993,342 B. Group 30 part 1 done 2026-12-19 (owner request 2026-12-18, design D42; 30.1-30.4): (1) Back is always the left quarter of an organiser action bar, also when it is alone; the other actions share the remaining three quarters equally (`pim::ui::actionBarSlot`/`backQuarter` in `PimFrameLayout`; `actionSlot` removed). Without Back (the Launcher), the actions share the whole bar. The CrossPoint-drawn settings Back row puts its label and tap area in the left quarter. On the reading bar, Back is the fixed quarter and the rest are sized to their labels. (2) Books: the top box with the cover and title is gone. It showed "Welcome to Crosspoint", the title of the sample book `Welcome.epub`, which the owner read as a greeting. Continue Reading is an 80 px row with the last book's title under it in the small regular font; older notes below that mention the Books cover describe the earlier screen. (3) The book's touch selection (`ClipSelectionActivity` Clip mode, organiser builds) has no floating popup; a bottom bar shows Back / Copy / Share / Highlight (`pim_bar::drawActionBar`/`actionBarSlotAt`, plain labels like PimScreen's bar). Back is the fixed quarter and the other three are sized to their labels so that "Highlight" fits. Share reads Look Up when exactly one word is selected and a dictionary is installed. A press on the bar wins over a handle, and handles are kept above the bar. A selected word on the last lines is hidden under the bar (known limit). The bar's Back leaves the selection; the hardware Back clears the range first. The dictionary word select (Lookup mode) still uses the popup. (4) The note editor and item views use the book's drop handles and its light grey band with black text (`pim_text::drawSelectionHandle`/`markSelection`, kept inside the text area; a touch outside the area is never a handle). X4 build byte-identical (5,454,749 B); x4pro 5,991,618 B (440 B less). Agenda timeline (24.5, owner 2026-12-18): the Agenda is one continuous paged timeline across the reach (`lib/PimUi` `PimAgendaPages`, `pim::ui::AgendaTimeline`; days read lazily). Page 0 holds the Now line (all-day entries that don't fit move to page -1); later pages cut forward, earlier pages backward; a page starting inside a day repeats its date line; no Earlier/More rows. Bar Back / left arrow / Now / right arrow (`PimScreen::actionArrow`; disabled arrows solid light grey; Now greyed on page 0). It re-anchors at now on entry, Now, the Agenda slot or button, when an entry passes now while page 0 is shown (5 s check) and at midnight only on page 0. A weather line (forecast for now + N h) tops page 0 and later pages; N is Settings > Organiser > Agenda view > Weather ahead (Now/+1/+2/+3/+6/+12 h, area 3 tag 20, default 3). History anchor = day + page. Group 29 done 2026-12-18 (Files, X4 Pro / CROSSPDA_PIM): a file's long-press popup in the file manager has Move, which opens the file manager in a folder-pick mode (`FileBrowserActivity` `Mode::PickFolder`: folders only, a "Move here" row greyed in the file's own folder, dot-folders, System Volume Information and /CrossPDA hidden; Back goes up, cancels at the root). `relocateBook` (organiser-only) repeats `renameSelectedFile`'s steps (cache, bookmarks, `ClippingStore::moveBook`, recent books, open-book path, sleep image old and new) - keep the two in step; CrossPoint's rename was left untouched because a shared helper grew the default build by 36 B. A move marks the library index dirty; Library, Bookmarks and Highlights rebuild a dirty index first (`LibraryScreen::openFreshIndex`). Name taken in the target: refused with a popup. Files only, not folders. Old /CrossPDA/reading.log entries keep the old path. Tasks Show filter (21.8, owner 2026-12-18): Show offers "Showing: <status>" (Open / Completed / All tasks) and "Due: <range>" (Any date / Last 30 days / Next 30 days), set independently and kept in RAM (`PIM_SERVICE.taskShow`, `taskRange`; `pim::ui::TaskRange`, `dueInRange` in `lib/PimUi` `PimList`). Both ends inclusive; undated tasks always kept; Completed mirrors Open (done subtasks of open tasks move to the top level); a repeating task's missed row stays whenever its next row is shown, so there is always a tickable row. Group 28 done 2026-12-18 (reading bar and menu, X4 Pro / CROSSPDA_PIM, EPUB reader only): a middle tap shows CrossPoint's toolbar sheet (slider, chapter/page line) with an organiser bar Back / Bookmark / Font / Menu and the app strip, drawn full width at the organiser frame's rects (`src/activities/pim/PimBarDraw.*`; bar slots sized to their labels by `pim::ui::fitSlots`). Bookmark only adds (an existing one is kept). Font opens `TextSettingsActivity` on its Font tab in the organiser look (Back row, strip); this look also applies when Font is opened from organiser Settings. Menu popup (`lib/PimUi` `PimReadingMenu`): Index, Bookmarks and Highlights (this book, CrossPoint's screens, shown only when the book has some), Night mode, Front light (only with a frontlight), Display (Orientation, Frontlight, Night mode), Pages (Go to %, Auto turn Off/1/3/6/12); Take screenshot, QR, Go home and Delete cache are gone from it; Reader Menu Style is hidden. GOTCHA: `UiAppHost` allows only 6 action handlers, so the strip taps arrive as `ACTION_TOOL` values from `ReaderToolbarUi::kAppToolValue` (10) up; a 7th `app.on()` is silently refused. Modify link (21.7, owner 2026-12-18): a long press on a linked item offers Edit linked item (opens it), Edit link (the link search opens on the old item's tab, leaving out items already linked; the item tapped is linked first, then the old link is removed, so a failure never loses a link; `PimRecordScreen::replaceLink`, `LinkSearchScreen` `startRole`) and Remove link. Group 27 done 2026-12-18 (part 2: 27.4-27.5): Highlights read CrossPoint's clipping files in place (`/.crosspoint/clippings/epub_<hash>.bin`; no conversion, nothing written except on Delete, which records the sync deletion as the reader does): Books > Highlights lists books with highlights, a book's highlights (start and date; tap opens the book at it), long press opens one highlight (screen kind 36, own history entry) with Back and Delete. The reader's selection popup in organiser builds is Copy / Share / Highlight / Look Up (Look Up only with a dictionary); Share from a book keeps the book as the note's source (`ShareScreen::fromBook`). Organiser builds say Highlight(s) instead of Clipping(s) everywhere (`src/ClippingLabels.h`). Highlights to Notebook: Off (default, owner) / One per book / One per highlight (area 9 tag 4). Default build symbol-identical. Group 27 part 1 done 2026-12-17 (27.1-27.3, X4 Pro / CROSSPDA_PIM only): Books screen (last book's cover, Continue Reading, Library, Bookmarks, Highlights greyed until 27.4, Transfer, Get books = OPDS browser, Plugins; owner: OPDS and Plugins live here since CrossPoint's home is no longer reached); Library (view row Recent/Title/Author/Read, paging by side buttons and Earlier/N more rows, bar Back/Sync = Refresh Library/Search; /CrossPDA is skipped by the library walk under CROSSPDA_PIM); Bookmarks (grouped by book, newest first, long press Delete with confirmation, delete by index). Tapping a bookmark opens the book at it (`ActivityManager::goToReaderAt`, owner). Leaving a book returns to the screen it was opened from (`PimNavigation::markReturn`, `pim::ui::returnsToMarked`; RAM only). Bookmarks gain a `"t"` creation time in organiser builds (CrossPoint ignores it). Shared reader/library files changed only under CROSSPDA_PIM; default build checked symbol for symbol. Group 26 done 2026-12-17 (Launcher, D40): apps on pages of 12 in the user's order (Settings > Organiser > Launcher: Hide/Show, Up, Down; Settings can't be hidden); stored in area 4 tags 9-10 (kept on this device; absent = default order; unknown ids dropped; apps added later appended after the shown ones). Action bar Previous, Resume (Open reader: last book or Library), Search, Next, and no Back (`PimScreen::showsBack()`, slots from `pim::ui::actionBarLayout()`). Back from an app returns to the Launcher page left (`homeEntryKeepingPage()`); Home goes to page 1. Books still opens CrossPoint's home until group 27. Settings pages allow 12 rows. Group 25 done 2026-12-17 (Settings and button gestures, D40): Settings tree System, Device display, Reader, Controls, Library, Organiser, Weather, Security, Connectivity; Organiser > Agenda view is a fixed list (Past/Future events None or 1-7 days, old values above 7 read as 7; Tasks All / Completed only / Due only; Notes; Birthdays; Notebooks; Categories; Weather); the Today page, Widgets and Timeline pages are gone. CrossPoint list screens opened from organiser Settings get the organiser font and a 48 px Back row (`pim::ui::backRow()`, reserved in `UiListActivity::syncListViewport`, portrait touch only; on touch boards `buttonHintsHeight` is 0, which is why a fixed band is needed). Organiser buttons offer only the D40 lists; Quick note removed (owner 2026-12-17, New note stays); Toggle frontlight hidden without a frontlight; dropped stored actions read as the default. Home double tap (area 4 tag 8) reuses `HomeButtonInput` (350 ms), and waits only when double tap has a real action. The reader's Home Button Gestures and Organiser buttons stay separate pages (owner). NOTE: older per-task notes below that mention the Today screen, the Now block, Jump to today or Quick note describe code that has since been replaced by the Agenda (group 24) and group 25. 24.4 done 2026-12-16 (Agenda by category, owner request 2026-12-16, D41): Settings > Organiser > Today > Timeline > Categories has Tasks/Events/Notes/Contacts rows, each All or ticked categories plus None (paged ticked popup, up to 16). Stored in settings area 3 tags 16-19 (absent = All); IDs are read as their canonical (case-folded) tag, stale IDs dropped. Birthdays and anniversaries follow Contacts; timed task-events follow Events; alarms, reading and weather are never filtered. Settings pages now allow 11 rows. Group 24 done 2026-12-16 (Agenda, replaces Today): `lib/PimUi` `PimAgenda` builds one day (reach 1-7 back/ahead; events, alarms, birthdays, notes and contacts at their latest change, reading entries, tasks by the Calendar's rule - overdue on today at Now, oldest first - plus undone undated tasks on today at Now, owner 2026-12-15); `AgendaScreen` (date, weather, entries on a vertical line, parts with Earlier/N more, action bar Back/Earlier/Today/Later); the strip's first slot reads Agenda (`kScreenAgenda` = 19, enum still `AppSlot::Today`). Reading log `/CrossPDA/reading.log` (`PimReadingLog`, plain text by owner decision, written once per book opening from `ReaderActivity` under CROSSPDA_PIM, merged within 30 min, trimmed past 8 KB). The old Today settings pages remain until 25.1 (Widgets hidden; day choices above 7 act as 7). Group 23 done 2026-12-15 (Calendar): action bar Back/Previous/New/Next; tapping the title's date opens the date picker (Go to); the old Show... menu is gone - day hours, Month marks/titles and the views list are in Settings > Organiser > Calendar, and private records follow the global setting; Tasks-mode Week is a list by date ("No tasks here" when empty); dotted hour lines in the Day view and the Week grid. Older notes below that describe Calendar Show... (4.6) are history. Group 22 done 2026-12-15. 22.4-22.5: Share (`ShareScreen`, pushed over the editor or a view: Note/Task/Event/Contact, then New or Add to; text rules in `lib/PimUi` `PimShare`; a new event or contact opens its view; Add to leaves out the item being edited; Share only in item-text editors) and selection in item views (long press selects a word; drag handles and multi-line within one block - title, one value or the notes; a long press on another word extends; a tap while selected only clears). Screens shown over the editor are "opened over" (inherited): no app strip, no leaving button actions, links disabled, Home blocked while an editor is anywhere on the stack (`Activity::blocksHome`, PIM only), and the device stays awake (stack-wide `preventAutoSleep`, PIM only). Known limit: power-button or low-battery sleep still loses unsaved editor text. Earlier,  a tap on a note's view opens the editor at that place (below the text adds empty lines, with a third-of-a-gap slack); a long press selects a word with handles and the word strip becomes an actions bar (Cut, Copy, Paste, Share and Look Up); a drawn Paste icon at the strip's right end while the clipboard has text; Look Up reuses CrossPoint's `DictionaryWordSelectActivity` (hidden with no dictionary; lookups from private items are not saved to vocabulary history, owner 2026-12-15, via an organiser-only flag). Group 21 done 2026-12-15. 21.4-21.6: labelled task, event and contact views where tapping a line edits it, paging with Previous/Next (`lib/PimUi` `PimViewPages`; notes wrap, capped at 400 lines then "..."), task Details with Week today, Priority 1-5, "Every X day" (weekday repeat, `FREQ=WEEKLY;BYDAY`; moving a series rotates the days) and the date picker for Other date, Skip missed date in Details (the view has no Done/Skip buttons), an Event time popup (date through the picker, start, end), contact Details as a field list, a 13-cell letter index (last cell YZ#, accented initials folded), and a No year key on the contact date pad. Earlier: 21.1-21.3 done 2026-12-15: categories in every app (store tags; per-app filter with All, None and paging, kept in RAM; new items take the filter's category; subtasks follow the parent's, also when changed), Notes title row with Notebooks and the filter, Details in every app with Move (Move to notebook, New notebook; an existing name is reused) and Category, "Also a" and the Notebook line removed, Link = New (note, task, event) / Existing replacing Add note and the D32 link actions, and a long press on a linked row opens Modify link (Remove link, Edit link); a long press elsewhere acts as a tap. Owner decisions 2026-12-15: Category for notes and contacts, Move for every app, subtasks follow; a "No year" key for contact dates (to build in 21.6). Older entries below that mention Add note describe the earlier design. Group 20 done 2026-12-14 (fields): phone fields on a number pad, typed dates on a number pad filling the date-order pattern (impossible dates refused as typed; KeyboardEntryActivity no longer used for dates), email endings suggested in email fields, and a date picker screen (`PimScreen::pickDate`, wired in by group 21). Open owner question: in year-month-day order a contact date without a year can't be typed (the pad needs 8 digits). Group 19 done 2026-12-14 (owner review quick fixes): dummy weather for the emulator, templates removed, Calculator Copy to the clipboard with outlined keys, Clock screens titled World clock/Stopwatch/Timer/Alarm; 19.5's paging audit found the event and task views' notes cut at 3 lines and the task view's subtasks paged only by the side buttons, deferred to group 21 which rebuilds those views. news-reader 1.1 (label build gate) done 2026-12-14: `scripts/gen_i18n.py` builds `STR_PIM_*` only with `CROSSPDA_PIM` and `STR_NEWS_*` only with `CROSSPDA_NEWS`; X4/X3 default build −26,112 B. Owner UI review 2026-12-14 (`docs/owner-ui-review-2026-12-14.txt`, answers recorded in design D40) is planned as pim-apps-ui groups 19-29, not approved to build; group 18 is replaced by group 22. Build order: news-reader 1.1 (label build gate, since D40 needs 40-60 new labels) first, then 19 quick fixes and dummy weather, 20 fields and date picker, 21 categories/Details/links/views, 22 selection, 23 Calendar, 24 Agenda (Today renamed and rebuilt as a per-day chronological list), 25 Settings tree and gestures, 26 Launcher pages, 27 Books/Library/Bookmarks/Highlights (X4 Pro only), 28 reading bar and menu (X4 Pro only), 29 moving files (X4 Pro only); then 15.2, 12 and 7.5. Owner direction 2026-12-13: CrossPDA is to be a full alternative to CrossPoint, so CrossPoint's `SCOPE.md` exclusions (no organiser, no RSS) don't bind it. A news reader is planned as openspec change `news-reader` (port of chrisdiana/crosspoint-reader-rss's parser and extractor; articles as EPUBs in `/News`; on-demand, at-sleep and timed-wake refresh; hub delivery later; no JavaScript scripting; first task: a label build gate so organiser and news labels cost nothing on X4/X3), not approved to build. Group 18 (selection popup with Cut, Copy, Look Up and Share; Paste as a clipboard icon; D39) is planned but not approved to build. Group 17 device checks: the 5-button selection bar in a long language and in landscape, and the title-mode layout with the kept suggestion band. The next group needs the owner. 13.2 device checks: the header text "Sat 12 Dec 14:33" fitting on every theme, the bar at the Top in both landscapes, and the minute update on the panel in use (grey or night pages redraw the whole page once a minute; plain pages push only the bar band; a UC8179 panel refreshes the whole panel). Device checks waiting: 9.4, 10.4 (firmware side built 2026-12-23 with timer hops; its device test also answers hardware check 1.1, so no spike firmware), and 11.2's RTC memory across deep sleep, short-sleep no-lock, owner box over grey covers, and wake time with the lock (logged as "Lock screen drawn N ms after boot"). Any `lib/PimUi` file that includes ArduinoJson must be wrapped in `#if defined(CROSSPDA_PIM) || !defined(ARDUINO)`, or X4/X3 grows (about 750 B for `PimWeather.cpp`). 16.1-16.6 done 2026-12-11 (organiser settings placed by what they affect: Date order, First weekday and Typing in System, Organiser buttons in Controls, the Organiser page keeps Row size, Full refresh and Templates; one Settings screen in the organiser's look: `SettingsScreen` lists CrossPoint's sections and Organiser, `SettingsSectionScreen` shows a section from the shared `SettingsRows`, opened from the Launcher and the reader; link search screen with role tabs, no recent items in Link or Add note; Week boxes: today double, no week-number box; Events / Tasks switch in the Calendar's title row, saved as area 8 tag 6; Tasks mode without hours; New by mode; design D36 "As built"). Standing approval: do 16.1-16.6 in order, committing and pushing each; then ask before group 8 or 7.5 (Bluetooth keyboard, a device task).
  - `lib/PimUi/` (namespace `pim::ui`) is the host-safe library for the
    organiser's UI logic (design D2): no display, input or Arduino code. It is
    in `[crosspda]` `lib_deps` next to `PimStore`. Host tests:
    `cmake --build build/test --target PimUiTest -j8` then
    `ctest --test-dir build/test -R PimUiTest`.
  - Flash budget check (1.2): see "Build and flash".
  - `src/activities/pim/PimService` (1.3) owns the one `PimStore` (SD file
    system, trusted clock, hardware random) as `PIM_SERVICE`. Activity screens
    are painted from `loop()`, not `setup()`, so `loop()` calls
    `PIM_SERVICE.begin()` once the render task has finished its first frame
    (`ActivityManager::renderedFrameCount()`): a wake shows its page first,
    then opens the store. Input waits while it opens. `setup()` skips it after
    a panic and in recovery mode; a store that crashes on open therefore
    alternates crash boots with crash-report boots instead of crashing every
    boot. `begin()` opens the store, calls
    `ensureDefaultNotebook(tr(STR_PIM_INBOX))` and `backupIfDue()` (only when
    the clock is trusted; not retried later in the same session), and logs
    e.g. `[PIM] Store created in 3 ms: ...` (`opened` on later boots) and any
    compaction time. Callers check `isOpen()`, and `writable()` before edits.
    Today as Home (task 1.13) needs the store before its first paint and
    will have to change this order; Today must read the store on the main
    task, not from `render()`.
  - Backup before updates (1.4): both install paths, OTA
    (`OtaUpdateActivity::runUpdateInstall`) and SD card
    (`SdFirmwareUpdateActivity::performUpdate`), call
    `PIM_SERVICE.backupBeforeUpdate()` first and stop with "Update failed"
    and the message it returns: "Backup failed, not installed"
    (`STR_PIM_UPDATE_BACKUP_FAILED`) or "Clock not set: connect to Wi-Fi"
    (`STR_PIM_UPDATE_CLOCK_NOT_SET`). Defaults chosen (the spec doesn't say): if the store isn't
    open (skipped after a panic, in recovery mode, or failed to open) or
    isn't writable (read-only newer format, or a write failed this session)
    the update installs without a backup, so an update can still fix a store that
    won't open; an update only rewrites the app area, never the SD card. If
    the clock isn't trusted the update is refused, because backup names need
    the date; a device that has never been online (no saved time floor in
    NVS) therefore can't install from SD until it connects once. Both
    defaults are also scenarios in the `firmware-updates` spec delta. Each
    install attempt writes a `-update.log` backup; the newest two of those
    are kept separately from the four regular ones, so failed attempts can't
    push out weekly backups. Neither install runs in the emulator (no network, no flash
    partitions), so the backup call was checked with a throwaway emulator
    build that called it after opening: it wrote a backup and returned true.
  - Settings (1.5, design D13): `lib/PimUi/include/PimSettings.h` holds the
    appearance and home settings with the spec defaults, and encodes and
    decodes them as store settings records. Areas and tags are listed in
    `docs/pim-record-format.md` ("0x14 Settings"): 2 appearance and formats,
    3 home, 4-7 reserved for navigation, weather, clock and security. A
    missing or out-of-range field means the default; unknown tags are kept
    when a setting is saved. `PIM_SERVICE.settings()` holds them after the
    store opens (defaults before); `setAppearance()` / `setHome()` save one
    area. Default chosen: cleaning refresh "every N changes" uses N = 15, as
    CrossPoint's own refresh-frequency default. Tests: `PimUiTest` (now links
    PimStore and its in-memory card). Emulator: a scratch build saved
    12-hour and Launcher, and a restart read them back.
  - Date and time text (1.6): `lib/PimUi/include/PimDateFormat.h` formats
    times (24-hour "09:05", 12-hour "9:05 AM") and dates in four styles for
    each date order (table in the header: Short "Sat 6 Dec", DayMonth,
    Long, Numeric), plus `startOfWeek()` / `weekdayInColumn()` for the first
    day of the week. It writes into a caller's buffer (no allocation). Day
    and month names come in a `DateNames` table; only English exists.
    **Owner decisions (2026-12-07):** names stay English for now (no
    strings; translated names would also need a word-order pattern per
    language, e.g. German "Sa. 6. Dez."); 12/24-hour time follows CrossPoint's
    `SETTINGS.clockFormat`, and `PimSettings::clock24h` is stored but not
    read. Styles chosen where the spec
    gives only "Sat 6 Dec" and "14:32": "AM"/"PM" after a space as
    `HalClock` writes them,
    leading zero on 24-hour hours, year-month-day short dates as "Sat
    12-06", and dates with no year (birthdays) shown without weekday.
  - Screen frame (1.7, design D1): `src/activities/pim/PimScreen` is the
    base of every organiser screen (an `Activity` plus `UiAppHost`). It
    draws the status strip (below), a black title tab with
    `title()`, the notebook slot ("All" until the picker in 1.14), ruled
    lines, the action bar (`actionCount()`/`actionLabel()`, capped at four,
    48 px minimum touch areas) and the app strip (Today, Calendar, Contacts,
    Tasks, Notes; the current app inverted; Home is the device's Home button,
    owner 2026-12-12). Strip labels get 96 px in the
    small font and end in "..." if longer: keep translations short. The first
    slot uses `STR_PIM_TODAY`. Subclasses draw
    `buildContent()` and use action ids from `kFirstScreenAction`. The Today
    slot opens Today over the Launcher (highlighted only on Today); app-strip handling is not virtual, so
    every screen navigates the same way (design D4). Band sizes are in
    `lib/PimUi/include/PimFrameLayout.h` (PC tests). The frame narrows the
    SDK layout area to the content band before `buildContent()`, so
    `screen.list()` and friends stay inside it.
    **Tap budget:** `UiAppHost` allows 36 tap areas (24 on builds without
    `CROSSPDA_PIM`) and 6 handlers per screen. The frame uses 1 handler (one
    action id, the value says which control) and up to 10 tap areas,
    registered before the content so the navigation never loses its taps;
    content gets 26. The Tasks list uses 2 per row (12 rows x 2 at Small
    density). A month grid (42 cells) won't fit: use one tap area for the
    grid and work out the cell from the tap position.
    An overflow logs `too many tap areas or handlers`.
    **Later tasks:** Back currently calls `finish()`; 1.13 replaces it with
    the screen history. Emulator check: a test screen kept in the builder repo
    (`tools/crosspda-checks/pim-frame/`, never committed here) with scripted
    taps confirmed the bands, every tap target and the layout area.
  - Status strip (1.8, design D8): `PimScreen::buildStatusStrip()` draws
    the date on the left (`formatDate`, Short), the time centred
    (`formatTime`), the battery on the right and the marks that are on to its
    left, always left to right (layout chosen by the owner, 2026-12-07).
    Marks stop before they reach the time (only four or more marks with
    12-hour time get that close). Redraw key: `lib/PimUi/include/PimStatusStrip.h`
    (PC tests). Percentage hidden only by CrossPoint's
    battery-percentage setting "always" ("in reader" still shows it here; the
    reader uses CrossPoint's own bar, which honours it). Marks: features call
    `PIM_SERVICE.setStatusMark(StatusMark::..., on)` from any task; icons are
    Lucide via `src/activities/pim/PimStatusIcons.manifest` (the generator
    needs `rsvg-convert` and Pillow; with neither installed, a cairosvg shim
    works). `loop()` checks once a second; when the minute or a mark changes
    it rebuilds the screen but pushes only the 32 px strip with the new
    `GfxRenderer::displayWindow()` (wrapping the SDK's experimental
    `displayWindow`). Any other update request, a screen change or a new day
    redraws the whole screen. Battery changes show with the next minute.
    Build flag `CROSSPDA_NO_DISPLAY_WINDOW=1` pushes the whole buffer
    instead (noted in `platformio.ini` `[crosspda]`). The emulator now logs
    `[SIM] refresh fast|half|full` and `[SIM] refresh window x,y wxh`, and a
    window copies only that rectangle, so the check is real: a mark change
    and the 21:48 tick each gave one `refresh window 0,0 32x480` and changed
    55 pixels; with the flag, a fast refresh. `setAppearance`/`setHome` take
    `RenderLock` (the strip reads settings on the render task): never call
    them while holding it.
  - Refresh policy (1.9, design D7): `pim::ui::RefreshPolicy`
    (`lib/PimUi/include/PimRefreshPolicy.h`, PC tests), one instance in
    `PimService`, used on the render task. "Clean" is CrossPoint's half
    refresh, as its refresh button uses. On app switch (default): a newly
    opened screen of another app, or any newly opened organiser screen after
    a non-organiser screen, cleans; returning to a screen (closing the
    control centre) doesn't. Every N counts every screen change, including
    closing the control centre. Only when asked never cleans by itself;
    CrossPoint's refresh button and the control centre's tile still do (and
    don't reset the policy's counts). After 60 strip pushes (an hour) the
    next whole-screen redraw cleans, except with only when asked; idle
    screens never flash on their own. A screen can ask with a Full or Clean
    hint, except on its first draw: a new FreeInkApp always reports Full
    then, and `setScreen()` can't lower it (worth an SDK issue). Known gap: a
    CrossPoint screen pushed over an organiser screen and popped back (none
    yet) returns without a clean. Every-N and only-when-asked are checked by
    PC tests only until the settings screen (1.15).
  - Screen history (1.11, design D4): `pim::ui::ScreenHistory`
    (`lib/PimUi/include/PimHistory.h`, PC tests) is a fixed array of 16
    entries (screen kind, app, item ID, scroll anchor; about 0.8 KB, no
    heap). `resetTo(home, app)` for the app strip, `push()` for links
    (above 16 the oldest entry after Home is dropped), `pop()` for Back
    (false at Home), `setAnchor()` before leaving a screen. Screen kinds are
    numbers owned by `src/activities/pim`. Not wired yet: 1.13 (Launcher)
    puts the one instance in `PimService`, moves PIM screens with
    `replaceActivity()` (design D4) and replaces `PimScreen`'s `finish()` on
    Back; it also decides what Back does at Home.
  - Markdown parser (2.1, design D10 "Parser rules"): `lib/PimUi`
    `PimMarkdown.h` turns a body into one block per line (paragraph,
    heading, bullet, numbered, checkbox, code) and styled runs with source
    ranges; text runs are exact source ranges, so the editor can map
    visible text back. `parseMarkdownLine()` takes a `MarkdownLineState`
    (fenced code), so lines are parsed in order. `checkOffset` is the byte
    to rewrite when a box is ticked. Not linked into firmware until 2.3.
    PC tests cover every construct, nesting, unclosed markers, escapes,
    fences and a 100 KB line of unclosed markers (linear time). Known gaps,
    for group 7: marker ranges for removing a style, link targets, code
    spans (`` `x` ``), titles in links (`![a](:/id "t")` stays text).
  - Lists and the Notes list (2.2, design D1): `PimListScreen` is the list
    base (see D1); `lib/PimUi` `PimList.h` has row heights by density
    (48/64/80 px, so 12/9/7 rows), paging, `notesUnder()` (every note under
    a notebook in tree then manual order, one store pass, safe against a
    synced parent loop) and `noteMoveTarget()`. `NotesListScreen`
    (history kind `kScreenNotes`; the Launcher tile and app strip open it)
    shows each note's title (standing in for the spec's "first line"), "Untitled"
    when empty, and a link mark only for attached items (not tags or
    subtasks). Search opens global search (6.3). `PimScreen`
    `actionEnabled()` greys an action and ignores its taps. Moving notes:
    Show... > Move notes, tap a note, then Up / Down / To top / Done; Back
    also ends it. In the All view a note only moves within its own
    notebook. Private notes are listed until the PIN exists (11.1).
    Emulator: the three densities, paging, link marks, Untitled, truncated
    titles, Up/Down/To top keeping the selection on the moved note, and
    the order after a restart, all checked. Not checked: Back (gesture).
    A row tap opens the note view.
  - Note view (2.3, design D10 "Viewing"): `NoteViewScreen` (history kind
    `kScreenNoteView`, opened with `PimNavigation::openItem()`) shows the
    title, the source line ("Email from Bob Smith, 4 Dec"), then the body in
    Noto Sans 14 (headings 18/16/14 bold), one page at a time with
    Previous/Next. Layout runs on the render task (only it measures with the
    renderer) and lazily, so the page count shows once the last page is
    reached ("2", then "7/7"). Tapping a checklist item's first line ticks it
    and saves the item. The bar is now Back/New/Delete/Details (3.4);
    Link is in Details (6.1). Emulator: formatting, underline, lists, placeholders, long-word
    breaking, headings moved to the next page, ticking on the first and last
    page and the tick after a restart, all checked. Not checked: Back to the
    same page (gesture). The view derives from `PimRecordScreen` (3.2).
  - New note and Quick note (2.4, replaced in 7.2): `PimScreen::newNote()`
    (list New, view New, and the Quick note button action, into the default
    notebook) opens the styled editor (7.2 below); the first line becomes the
    title. Cancelling, or an empty title, creates nothing.
  - Delete and Trash (2.5, design D25): Delete is on the record bar since
    3.4.
    `PimScreen::confirmDelete()` names the effect (one whole sentence per
    role and count, for translators) through `PimScreen::confirmAction()`,
    which shows the screen's `OptionPopup` in message mode (CrossPoint's
    `ConfirmationActivity` cuts its body at 3 lines). `TrashScreen` (history
    kind `kScreenTrash`, Home app, Launcher Trash tile): newest first with the
    deleted date; tap selects; Restore / Delete now / Empty Trash. Logic in
    `lib/PimUi` `PimTrash.*` (5 PC tests). Emulator: delete with a linked
    note, Back to the list, Trash, Restore with its link, Delete now and
    Empty Trash, all checked. Note: the emulator test screen re-seeds its
    linked notes when "Warm-up drills" is missing, so a deleted one comes
    back after a restart. `PimScreen` holds `showOptions`, `showMessage`,
    `confirmAction`, `newNote` (also used by list New and Quick note),
    `tickTask`, `typeDate`, `pickTime` and `newAppointment`; `confirmDelete`,
    `saveItem`/`saveShown`, `editTitle`, `pickRepeat`, the shared Details
    lines and every role's settings (6.2, D33) are in the `PimRecordScreen`
    base.
  - Tasks list (3.1, design D26): `TasksListScreen` draws its own rows (tick
    box, priority, title, link mark, done/total subtasks, due date) with a
    row tap area and a tick-box tap area registered after it, so the box
    wins. Logic in `lib/PimUi` `PimList.*` `taskRows()` and
    `lastOpenSubtask()` (6 PC tests). Show... (open/all, sort) is kept in RAM
    in `PimService`. Row taps and New open the task view. Emulator: sorting,
    progress, link mark, two levels with the third hidden, missed and next
    "Bins", ticking, the "Mark it done too?" offer, Open/All, untick, New,
    all checked. The emulator test screen seeds tasks once (when there are
    none).
  - Task view and editing (3.2, design D27): `TaskViewScreen` (history kind
    `kScreenTaskView`) derives from `PimRecordScreen` (record action bar).
    Rows come from `TaskRows.*`, shared with the list; ticking is
    `PimScreen::tickTask`. Details menu: Title, Due date (quick choices
    or a typed date), Priority, Repeat (simple choices), Add note (3.6);
    then Category (3.7) and Link (6.1). Logic in `lib/PimUi` `PimTaskEdit.*`
    (6 PC tests) and `PimList` `subtaskRows()`. Emulator: Done 8 -> 15 Dec
    and Skip 15 -> 22 Dec on the weekly "Bins", Done 24 Dec -> 24 Jan on a
    monthly task, two levels of subtasks and the third by opening, tick,
    "Mark done" and untick in the view, priority, typed date "24 12", the
    "not a date" message, repeat monthly, and the note view's Delete after
    the refactor, all checked. Tap areas: 10 + 1 + 2 + 8 x 2 = 29 of 36.
  - Back (3.3, design D28): the `PimScreen` frame draws Back as the first
    action-bar button on every screen; screens declare at most 3 actions of
    their own (`kMaxScreenActions`; more are logged and not drawn), indexes
    unchanged. Back and the Back button both run `goBack()`: `onBack()`,
    else the history. A screen whose `onBack()` acts must override
    `backEnabled()` (the picker: always; Notes while moving notes). By
    default Back is live when the history had a screen behind this one on
    entry (read in `onEnter()`, not on the render task). Shortened labels
    (owner kept them, 2026-12-08): Launcher "Resume", Trash
    "Delete" / "Empty", picker "Previous" / "Next"; moving notes ends with
    Back instead of Done. Emulator: Launcher greyed, note -> list ->
    Launcher, task view, Trash, Settings -> Buttons -> Settings, picker
    Back closing it, moving notes ended by Back, all checked. The emulator
    test screen logs "too many actions" (it declares 4); harmless.
  - Record bar and tap-to-edit (3.4, design D28): record views are
    Back / New / Delete / Details (`PimRecordScreen`: `onNew()`,
    `onDetails()`, Delete calls `confirmDelete()`). Note view: tapping the
    title edits it (the editor's Title mode since 7.2); tapping the body opens
    the note editor; dotted ruled lines under each line and on down the page;
    Details offers Title / Note text. Task view: tapping the
    title edits it; New on a task opened from Tasks makes a subtask
    (`addSubtask`, last); Details holds the old Edit list. A subtask's own
    view also counts as opened from Tasks, so New there makes a third level,
    reached by opening its parent. Strings: `STR_PIM_NEW_SUBTASK` added,
    `STR_PIM_EDIT` removed. Emulator: ruled view, bar, title tap, Delete
    confirmation, New subtask "a" under "mow", task title tap, task Details,
    all checked.
  - Note editor (3.5, design D11, brought forward from 7.2 at the owner's
    request): `PimEditorActivity` (`src/activities/pim/`), the note text on
    ruled lines at the top with a cursor (tap to place; Left/Right and
    Up/Down buttons move it) and the keyboard under it with an Enter key
    (`STR_PIM_ENTER`; owner kept "Enter", 2026-12-08) before OK. Word wrap and cursor maths in `lib/PimUi`
    `PimTextEdit.*` (12 PC tests); the view scrolls to the cursor line. OK
    returns a `KeyboardResult`, Back cancels (unsaved typing is dropped).
    Since 7.2 this plain-text path is only the editor's Title mode. Text
    measuring shared with the note view in
    `PimTextRender.*` (also `drawRule()`). The keyboard part (layer with
    Enter, tap routing) is copied from `KeyboardEntryActivity`, which is
    unchanged (design D11). Not yet timed on a device: a key press in an
    8000-byte note. Emulator: open from the body, tap after "milk" and type,
    Enter, word wrap of a long line, scrolling after several new lines,
    deleting, OK and the note view showing the result; after review fixes,
    a tap past a wrapped line keeps the cursor on it, Shift releases after
    one letter, and Back discards, all checked. Sizes: x4pro flash
    5,536,114 B; default 5,464,551 B (no organiser code).
  - Details menu and linked items (3.6, design D27 "Details menu", "Linked
    items on the view"): task Details is Title, Due date, Priority, Repeat,
    Add note (New note / Existing note, found in the link search screen
    since 16.4) and Link (6.1). `PimRecordScreen` draws linked
    items (link mark, role, title; up to 3 rows, then "N more linked items"
    opens a list; owner agreed 2026-12-08, though the spec says never in a
    menu, because the task view has only 3 tap areas left) under a note's title and above a task's subtasks; a tap
    opens the item in the current app, Back returns. Logic in `lib/PimUi`
    `PimLinks.*` (3 PC tests). `PimScreen::newNote()` takes an item to
    attach the new note to. Emulator: Existing note on "Fix fence" (already
    linked note left out of the list), the note listed, opened with one tap
    and showing "Task Fix fence", Back to the task, New note attached and
    opened in the current app; after review fixes, a fourth link gives "2
    more linked items", its list opens each item, all checked. Budget on
    the task view: tap areas up to 10 + 2 + 2 + 16 + 3 = 33 of 36, handlers
    6 of 6 (none left).
  - Task categories (3.7, design D27 "Categories"): store tags, one per
    task (`lib/PimUi` `PimCategories.*`, 6 PC tests; `PimStore::allTags()`
    added). Details, Category lists every category in name order (case
    ignored), then New category... (keyboard) and No category; the view shows "Category: House". The Tasks
    title bar holds the filter (All, each category, No category) in place
    of the notebook picker (`TasksListScreen` overrides `pickerLabel()`
    and `onNotebookPicker()`); the filter is kept in RAM in `PimService`
    (`taskCategory()`), and Tasks shows every notebook. The filter goes by
    each task's topmost parent, so subtasks stay with their tree. New in
    the list puts the task in the default notebook with the shown
    category. Only top-level tasks offer Category (subtasks follow their
    tree); tags whose names differ only in case are one category; menus
    list at most 40. Emulator: New category "house" on "Fix fence", the view line,
    the filter list (All, house, No category), house showing Fix fence and
    its open sub-subtask "Get quote", New under house getting the
    category, a subtask's Details without Category, all checked. Sizes:
    x4pro flash 5,554,574 B; default 5,465,695 B (+328 B: strings).
  - Calendar data (4.1, design D22 "As built"): `lib/PimUi` `PimCalendar.*`:
    the `CalendarView` registry (Day, Week grid, Week boxes, Month; range
    and step per view; `weekNumber()` is ISO), and `CalendarDataSource`,
    which builds up to six weeks of day entries once per range: events,
    birthdays and anniversaries, or (Tasks mode, since 16.1) due tasks
    with every undone overdue task carried to today. Store additions: `ItemSummary::birthday` / `anniversary`
    (month * 100 + day; +8 B per summary), `PimStore::tasksDueBetween()`
    and `PimStore::hasAttached()` (2 PC tests). No screen yet (4.5). Keep
    the views constant objects with no virtual destructor: a static
    constructor would put them (about 1.2 KB) into builds without the
    organiser. Sizes: see the 4.1 entry in SESSIONS.md.
  - Day view layout (4.2, design D22 "As built (4.2)"): `layoutDay()` in
    `lib/PimUi/src/PimCalendarDay.cpp` returns `CalendarBox`es (week strip,
    untimed rows, hour lines, event blocks in lanes at least 48 px wide;
    the hours grid is now shared in `PimCalendarGrid.*`)
    and `calendarHit()` maps a tap to a day, an hour or an entry. Rows,
    hours and blocks are at least 48 px. Below the strip the view goes by
    pages of whole rows and hours (`scroll` / `nextScroll`). The hours
    (default 08:00-18:00, growing to take in earlier or later events) are
    in the new settings area 8 (`CalendarSettings`). 8 PC tests (7 in
    `PimCalendarDayTest`, 1 in `PimSettingsTest`). Nothing draws it until
    the Calendar screen (4.5). An event ending at midnight from an import
    (an end date of the next day) shows as a two-day untimed row; events
    made or edited here end by 23:59 instead (4.7).
  - Week layouts (4.3, design D22 "As built (4.3)"): `layoutWeekGrid()`
    and `layoutWeekBoxes()` in `lib/PimUi/src/PimCalendarWeek.cpp`, with
    the hours grid shared with the Day view in `PimCalendarGrid.*`. Week
    boxes (since 16.3): the first four days then the last three, as two
    columns (portrait) or rows (landscape), today (or the shown day) twice
    the size in its group, week number in the title; compact lines, and a tap anywhere in a box opens the day (owner,
    2026-12-09; spec changed). Week grid: up to two untimed rows per day
    (one in landscape), the last "N more". 7 PC tests. Emulator checks in
    4.5.
  - Month layout (4.4, design D22 "As built (4.4)"): `layoutMonth()` in
    `lib/PimUi/src/PimCalendarMonth.cpp`: weekday names, week numbers, day
    boxes with neighbouring months greyed; marks, or with the new
    `CalendarSettings::monthTitles` (area 8 tag 3) up to two title lines
    and "+N" in portrait. Landscape: whole month, short cells, marks only
    (owner, 2026-12-09; spec changed, with a 48 px exception). 7 PC tests.
    Emulator checks in 4.5.
  - Calendar screen (4.5, design D22 "As built (4.5)"):
    `src/activities/pim/CalendarScreen.*`, history kind `kScreenCalendar`
    (`anchor.time` = the day shown, so Back returns to it). The view sits
    above a 48 px view row (Today, Day, Week, Boxes, Month); action bar
    Back / New / Go to / Show...; Left/Right step by the view; Go to takes a typed date. Tap
    budget: frame 10 + view row 5 + one content area = 16 of 36; handlers
    3 of 6. The content handler calls `wasScreenTapped()` again for the
    position (it reports the whole frame) and `calendarHit()` picks the
    box; taps are ignored until the new layout is made (`laidOut`). Pages
    (owner): Earlier/Later bars and holding Left/Right
    (`PimScreen::onSideHold()`, which overrides mapped holds here). Data
    is built on the loop task for the mode (Events / Tasks, 16.2; every notebook),
    with titles copied (none for Month with marks), swapped in under
    RenderLock. Without a clock it shows 1 January 2026 and Today does
    nothing. The last view is saved in area 8 tag 4 when it changes.
    Birthday and anniversary taps open the contact. The organiser is portrait-only: landscape was checked by
    forcing it in the emulator copy.
  - Calendar Show... (4.6, design D22 "As built (4.6)"): Day hours, Month
    marks/titles, Views (pick a view: Hide/Show, Move left/right). The
    row is `CalendarSettings::views` (every id once: shown first, then
    hidden in id order; change it only with `showView()`/`moveView()`)
    and `viewCount`, area 8 tag 5. A new `CalendarSettings` field must
    also go into `sameCalendarSettings()`, or `setCalendar()` skips the
    save. Adding a view: see D22 "Adding a view". Private records in
    Show... moved to 11.1.
  - Calendar New and the event view (4.7, design D22 "As built (4.7)"):
    New is Appointment (Events mode) or To-do / Floating to-do (Tasks
    mode, since 16.2) on the shown day, in the default notebook; an empty
    hour tap starts an appointment there. `EventViewScreen` (history
    `kScreenEventView`, `anchor.time` = the occurrence) with Details Title,
    Date, Time, Repeat, Location, Add note. Times: hour, then 00/15/30/45
    (owner). Logic in `lib/PimUi` `PimEventEdit.*` (5 PC tests). Linked
    events now open. A task that is also an event shows its time in the
    task view. Emulator: Tap an empty hour and Floating to-do scenarios,
    End/Start edits, a Yoga occurrence, New > Appointment's time list.
  - Repeating events (4.8, design D22 "As built (4.8)"): changing or
    deleting one date asks "Only <date>" or "All dates" (owner: no "this and
    later"). Only+change saves a copy for that date and shows it; Only+Delete
    drops the date after a confirmation (not Trash); Repeat changes the
    series. An All-dates move goes by days, months or years
    (`seriesShift()`), moving excluded dates and changed occurrences
    (`PimStore::shiftOccurrences()`, 1 store test) too. `saveChange()` and
    `confirmDelete()` are virtual; change lambdas capture by value. Sizes:
    x4pro 5,606,182 B, default 5,469,799 B. Emulator: Move one training,
    Only delete, an All-dates move to Thursdays with a changed copy and a
    deleted date, the delete confirmation.
  - Contacts list (5.1, design D29): `ContactsListScreen` (history
    `kScreenContacts`, 11). Rows "Smith, Bob" with the company on the right
    (read from the cards of the page about to be shown, in
    `PimListScreen::beforePage()`); title stays "Bob Smith" (owner). Sorted
    by last name, then first name, using the summary's `lastNameAt` (no card
    reads). Letter strip of 13 pairs at the right; a tap puts that pair's
    first contact at the top (`showRow(index, atTop)`). New: first name,
    then last name. Row taps open the contact view. Logic in `lib/PimUi`
    `PimContacts.*` (3 PC tests) plus 1 store test. Sizes: x4pro
    5,614,526 B, default 5,470,111 B. Emulator: sorted list with
    companies, the S-T jump, New "al"/"ox" listed as "ox, al".
  - Contact view (5.2, design D30): `ContactViewScreen` (history
    `kScreenContactView`, 12). Name, "Company · Job", then each field with a
    value in a 136 px label column (owner), notes and linked items. Long
    contacts page with up/down arrows and "n/m" at the bottom right, or the
    side buttons (owner: not Earlier/Later). Dates with no age
    (`DateStyle::Date`). New by app (note, task, appointment today, contact);
    Details lists every field (5.3). Calendar birthday and anniversary
    taps and linked rows open it; a linked row opens the view of the role
    its label shows. `PimScreen::newTask()`/`newContact()` are shared.
    Logic in `PimContacts.*` (2 more PC tests). Sizes: x4pro 5,622,710 B,
    default 5,471,223 B (14 strings). Emulator: Bob Smith over 2 pages,
    Jane Adams's birthday opens her contact and Back returns. The
    emulator's old store was moved aside to
    `data\sdcard\CrossPDA.seed-20261209` in the builder folder to re-seed it.
  - Contact editing (5.3, design D31): tap a line or use Details, which
    lists every field (owner). Each change saves at once; name and company
    edits rebuild the title and are refused if no name or company is left.
    Phones/emails: the label, then the text; Change, Change label or Delete.
    Address in 5 parts. Dates may have no year (`parseContactDate`, 1 PC
    test). Custom labels renames the 4 shared labels. Sizes: x4pro
    5,635,058 B, default 5,472,519 B (17 strings). Emulator taps right after
    a keyboard closes are sometimes lost; a retry works.
  - The Link picker (6.1, design D32): Link is the first shared Details line
    on the note, task, event and contact views. One popup (owner): the view's
    actions (`pim::ui::linkActions()`, PC-tested), Search... (the 5 recent
    items were removed in 16.4), then "New linked item..." (Note,
    Task, Event, Contact; owner). Events mirror tasks (owner). A repeating
    record is offered no new role (owner: the task repeats from its due
    date, the event from its start). Item choosers, Add note's Existing note
    too, open `LinkSearchScreen` since 16.4 (search row, role tabs, recent
    first; `pim::ui::linkableItems()` / `linkableMatches()`).
    `PimScreen::newTask()`/`newAppointment()` take an `attachTo`. The
    contact view keeps its page, and the task view its subtask page, in the
    history anchor, so Back from a link returns there. The role column of
    linked rows is 92 px. "Search..." in the picker came with 6.3. Sizes: x4pro
    5,642,778 B, default 5,473,903 B (15 strings).
  - The complete Details menu (6.2, design D33): every view's own lines,
    then Link, "Notebook: <name>" (the notebook picker screen in a record
    mode: no All, the record's notebook marked), "Also a..." (the four roles
    as [x]/[  ]; removing asks and names every field that goes; the last
    role stays; removing the open view's role switches view) and "Task /
    Event / Contact settings..." for each other role (owner choices
    2026-12-10). The task, event and contact edits moved from the views to
    `PimRecordScreen` (`PimRecordSettings.cpp`, `PimRecordContact.cpp`);
    `addRoleSettings()` lists a role's settings once and `runPart()` runs
    them. Two saves: `saveItem()` (whole item, at once) and the virtual
    `saveShown()` (the event view of a series asks Only/All dates), so task
    and contact fields are never saved to one date. Private moved to 11.1.
    A one-off event view now shows its start (a stale opened date made a
    later series move skip the question). Sizes: x4pro 5,656,094 B,
    default 5,475,407 B (14 strings).
  - Global search (6.3, design D34): Search is the Launcher's fourth action
    (Back / Resume / Library / Search); the Notes, Tasks and Contacts Search
    buttons and the Search button action search everything, with that app's
    group first (owner choices 2026-12-10). `SearchResultsScreen` (history
    kind `kScreenSearch`) lists `pim::ui::searchRows()` under Notes / Tasks /
    Events / Contacts headings, title matches first, at most 200; Back from
    an opened item returns to the same page. Search again replaces the
    results. The query and first role live in `PimService` (one last
    search; a page turn resets a history anchor, so they can't go there).
    The Link picker has "Search..." above "New linked item..."
    (`pim::ui::linkableMatches()` in PimLinks). The search runs on the loop
    task, again on each Back: time it in 8.1 with bodies on the card.
    Sizes: x4pro 5,664,798 B, default 5,475,743 B (5 strings).
  - New from a template (6.4, D35) was removed on 2026-12-14 (owner review, D40, task 19.2): New acts at once everywhere (Calendar Tasks mode keeps its To-do / Floating choice); settings area 9 tag 1 is retired (read and dropped, never reused).
  - Styled editing (7.1, design D10 "Editing with markers hidden"):
    `lib/PimUi` `PimStyledEdit.h` reads one line as the editor shows it
    (`StyledLine`: visible bytes, styles, pieces back to the source) and
    edits the Markdown: `insertText`, `deleteText` (also joins lines),
    `splitLine` (Enter), `toggleStyle`, `pressStyleButton` (selection,
    else the word the caret is inside, else the pending typing style).
    Each edit builds the new line, parses it back, and keeps it only if
    it shows exactly what was asked; else it changes nothing and returns
    false. Owner rules (2026-12-10): typed Markdown shows as typed
    (backslashes stored as needed); an edit that must move markers
    rewrites that one line's markers in one form (`**`, `*`, `<u>`, with
    `_`/`__` where `*` would merge); deleting fence text is allowed and
    reported (`BodyChange::belowChanged`). Not used by firmware until
    7.2. Cost: each check copies and re-parses the line (up to 14 parses
    for a style change), so a very long single paragraph may be slow on
    the device; not yet measured there (7.2's emulator/device check). The
    parser fix that came with it: an escaped `\*` or `\</u>` no longer
    closes a run, and `\~` is an escape.
  - Styled note editor (7.2, design D10/D11): `PimEditorActivity` has two
    modes. Title: one plain line, no Enter, no formatting row. Body: the
    Markdown body shown formatted with markers hidden (`StyledTextArea` in
    `src/activities/pim/`), Enter, a formatting row (B, I, U, bullet,
    checkbox, H; filled when on), the 64 px suggestion bar (7.4), long press (500 ms, hand-timed, because
    `wasScreenLongPress` would also cancel the keys' long presses) to
    select a word, handles to drag its ends. Library: `lib/PimUi`
    `PimStyledDoc.*` (body in PSRAM up to `kStyledBodyMax` 900 KiB, line
    table, caret/selection, keys and buttons; `open()` refuses a body that
    is too long or won't fit, and the editor then cancels), `PimStyledLayout.*`
    (the editor's own wrap: it keeps every space, unlike the view's),
    `noteFromEditor` in `PimNoteEdit.h`, markers in `PimStyledEdit.h`.
    Owner choices 2026-12-10: new note = editor with first line as title;
    note title = editor, one line; word-processor lists; keep the
    suggestion space now. Typing pushes only the band from the first changed
    row down (`displayWindow`; `CROSSPDA_NO_DISPLAY_WINDOW` in
    `PimTextRender.h`). Emulator: typing, bold as you type, Bold on a
    long-press selection, list Enter/end, bullet and heading buttons,
    Title mode, OK (title from first line), Back, a 100 KB note (each key
    pushed a band, never the full screen) and a caret tap in the same row,
    all checked. Not checked: handle dragging (the emulator driver has no
    drag), the Left/Right buttons (the emulator's arrow keys are not
    Left/Right in the editor), and device timing. Known open items from
    review: `StyledTextArea`'s scroll/band maths has no host tests (it could
    move into `lib/PimUi` behind `TextMeasure`); each key rescans the line
    table below the edit (could shift offsets when `belowChanged` is false);
    a very long single paragraph is re-laid out per key; whole-body copies
    when opening and saving (up to about 4x the body) are not probed. Sizes:
    x4pro 5,697,938 B; default 5,476,183 B (strings only).
  - Word lists (7.3, design D12): `tools/words/make_word_lists.py` makes
    `en-GB.txt`, `en-US.txt` and `LICENSES.txt` for `/CrossPDA/words/` from
    a SCOWLv2 checkout (built with `make`) and wordfreq; `tools/words/README.md`
    has the commands and the file format (`word<TAB>Zipf x 100`, sorted by
    ASCII-folded bytes). Owner choices 2026-12-11: SCOWL size 60; the lists
    are not committed (about 1.2 MB each, CC BY-SA), only the script. With
    SCOWL 2026.02.25 and wordfreq 3.1.1: 90,156 / 90,341 words, made in
    1.5 s. Tests: `python3 -m unittest discover -s test -p
    test_word_lists.py` (6, also run in CI's unit-tests job).
  - Word suggestions and typing aids (7.4, design D11/D12, spec
    `pim-text-entry`): `lib/PimUi/PimWords.*` has the word rules
    (`forEachWord`), `LearnedWords` (area 10 tag 1, `word<TAB>count` lines,
    at most 3000), `CommonWords` (binary search of the sorted list file with
    128-byte reads, then up to 4000 lines of the prefix; no prefix table, a
    recorded change from D12), `mergeSuggestions` and the capital/sentence
    helpers. `PimStore::setSaveHooks` reports each item and notebook-name
    save (copies pass their source via `createItem(item, copiedFrom)`);
    `PimService` learns from them (not from private items), keeps the list
    in RAM and writes it at most every 5 minutes and always before sleep,
    a silent restart, USB drive mode and an update backup
    (`saveLearnedWordsNow`; owner's choice). `PimService::suggest` merges
    learned, common (`/CrossPDA/words/<list>.txt`) and, only to fill gaps,
    StarDict headwords (`Dictionary::forEachHeadwordWithPrefix`, under
    `CROSSPDA_PIM`; skipped while the dictionary's index isn't built).
    `PimEditorActivity` shows the bar in both modes, looks words up after a
    250 ms typing pause (never per key), ignores bar taps while stale, shows
    nothing mid-word, turns Shift on at a sentence start and makes ". " from
    two spaces. Every organiser text field now uses the editor (Title mode)
    except search and typed dates; phone, email and postcode turn the aids
    off. Settings: Settings > System > Typing since 16.6 (word list, auto-capitalise,
    double-space full stop, Learned words list with Forget; area 7 tags
    1-3). Private template copies now stay private. Owner choices
    2026-12-11 are in D12/D35. Emulator checks passed (bar, capitals,
    accept, double space, auto-shift, learning, Typing page, US list, Title
    mode, Forget, mid-word, symbols and back). Not checked: StarDict
    suggestions (no dictionary in the emulator), saving before a silent
    restart or USB drive (not in the emulator), and all device timing:
    per-pause lookup time (about 20 file opens plus up to 40 KB), whether a
    quick tap during a lookup is lost, loop-task stack high-water mark,
    sleep-time cost of the learned-words write. Words already on the card
    before 7.4 are never learned (a save counts only the words it adds).
    Sizes: x4pro 5,723,034 B; default 5,477,055 B (strings only).
    Owner accepted 7.4 on 2026-12-11. Since then a long suggestion shrinks
    to 12 pt, then the 10 pt UI font, then loses its start ("…ponsibilities")
    (`pim_text::fitWord`, D11); words in different fonts don't share a
    baseline exactly.
  - Organiser settings (1.15, design D13 "Where they are changed"; since
    16.5 the Organiser row of the one Settings screen, D37): `PimSettingsScreen`
    (history kinds `kScreenOrganiserSettings` 17, `kScreenButtonSettings`;
    `PimNavigation::openScreen()` pushes them; the Launcher's Settings tile,
    kind `kScreenSettings` 2, opens the top-level `SettingsScreen`). Since
    16.6 the Organiser page has row size (density), full refresh, "full
    refresh after" (5/10/15/20/30/50 changes, shown only with "after some
    changes"). Date order (sample dates) and
    first day of week (English names) sit in Settings > System after Clock,
    Typing after Keyboard Layouts, and "Organiser buttons" (six tap/hold
    rows, all 15 actions offered: Quick note, Jump to today, Search and Sync
    do nothing until their apps exist) in Controls after Home Button
    Gestures; `SettingsSectionScreen::copyRows()` places them and
    `PimSettingsScreen`'s static helpers label, offer and save them. The
    "Reader and device settings" row is gone. Row and choice logic is `lib/PimUi` `PimSettingsRows.h`
    (PC tests); choices use CrossPoint's `OptionPopup`, drawn through
    `PimScreen::renderOverlay()`, and `show()` is called under `RenderLock`.
    (The home screen choice was removed on 2026-12-12: Home is always the
    Launcher.) Emulator: screen, popups, the extra refresh row, Buttons page,
    Left hold -> Quick note and both choices surviving a restart, all
    checked in 1.15.
  - Notebook picker (1.14, spec `pim-navigation`, design D4): `lib/PimUi`
    `PimNotebookPicker.h` builds the rows (All, Recent, Pinned, then the
    tree one level at a time: Up, "All in X" picks X with its subtree, a
    notebook with children opens its level) and keeps the lists: recent
    (3, newest first, settings area 4 tag 7, device only) and pinned (8,
    area 3 tag 2, as Today's widget uses them). Decoding drops duplicates
    and extras; deleted notebooks are dropped from a list when it next
    changes. `newItemNotebook()` gives the notebook for new items (the one
    shown, or the default under All); nothing creates items yet. PC tests.
    `NotebookPickerScreen` opens over the app's screen with
    `startActivityForResult()` (not in the history); a pick or Back at the
    top pops it and the caller's `onNotebookChanged()` runs on the loop
    task. Back inside goes up a level. Rows are drawn with the SDK `list`
    (headings the same height as rows, so a page fits); rows per page come
    from the panel, at most 12 to stay within UiAppHost's tap areas.
    Pages turn with Left/Right or the action bar. A long press on a
    notebook row pins or unpins it (`PimScreen::usesLongPress()`); with 8
    pinned, Pin silently does nothing. The store is loop-task only
    (`PimStore.h`), so rows are built on the loop task and swapped in under
    `RenderLock`; row taps wait for the new rows to be drawn (`rowsDrawn`).
    `PimService` keeps each app's notebook and a copy of its name for the
    title row (RAM only, All after a restart; not refreshed on rename,
    which nothing does yet). Screens that don't filter return false from
    `filtersByNotebook()` (Launcher, the picker). Area 4's struct is now
    `NavigationSettings` (buttons and recent notebooks). Emulator: levels,
    Up, "All in", long-press pinning of a leaf, Recent/Pinned after a
    restart, Right to page, title after a pick, and Home from the picker
    clearing the stack all checked. Not checked: Back (a touch gesture the
    emulator script can't make). Owner to confirm: long press to pin, and
    the 3/8 caps.
  - Launcher and home (1.13, design D3, D4): `ActivityManager::goHome()`
    with no item opens `PimNavigation::homeScreen()` (under `CROSSPDA_PIM`),
    so boot, wake and every CrossPoint "go home" land on the organiser home.
    `goToBooks()` opens CrossPoint's `HomeActivity`, which on CrossPDA is
    not "the home activity", so Home leaves it. Until Today exists (8.2) a
    Today home opens the Launcher. `src/activities/pim/PimNavigation.*`
    owns moving between organiser screens: screens replace each other,
    `PimService::history()` records Back (Back at Home does nothing), and
    `openApp()` maps each app slot to its list screen kind (Contacts:
    `kScreenContacts`, 11); `makeScreen()` builds each kind. `LauncherScreen` shows 12 tiles (`lib/PimUi`
    `PimLauncher.h` grid, PC tests; icons `PimLauncherIcons.h`, Lucide 40 px,
    regenerate from its manifest): Books, Settings (the one Settings screen since 16.5) and
    Files, Notes and Trash work; Weather, Clock, Calculator and Sync are greyed. Its
    action bar has Continue reading and Library. Greying: the SDK draws
    disabled icons and labels black on CrossPoint's renderer (no dithered
    text or bitmaps), so `PimScreen::greyOut()` clears every other pixel
    after drawing (about 94k pixel writes, 15-30 ms per render); drop it when
    CrossPoint's `GfxRenderer` gains `drawTextDither` (the SDK already uses
    it if present) and the SDK draws dithered bitmaps. A greyed item must
    never be drawn selected: the clearing would break its black fill. The strip's first slot is Today (`STR_PIM_TODAY`). Emulator: all
    paths above, plus sleep/wake, land on the Launcher; Books, Files,
    Library, "Continue Reading" (a book was open: the reader opened) and
    Settings each return with Home. Not checked yet: Continue Reading with
    no book (should open the library) and that the book reopens at its
    saved position (`goToReader()` restores it, as from CrossPoint Home).
    The Launcher counts as the home activity (Home there does nothing)
    until Today exists; Back there does nothing too. After waking,
    `goHome(..., clean)` makes the home screen's first draw a cleaning
    refresh whatever the refresh setting. Owner to confirm: Back on Books
    (CrossPoint's home) still opens the last book, as in CrossPoint; only
    Home returns to the Launcher.
  - Button actions (1.12, design D5): `lib/PimUi/include/PimButtons.h`
    has the fixed action list (numbers stored in settings area 4, never
    renumber), the defaults and `buttonAction()`. Only chosen actions are
    stored; Home's defaults are tap = Launcher, hold = Today (since 2026-12-12). On organiser screens
    (`Activity::usesOrganiserButtons()`, under `CROSSPDA_PIM`)
    `ActivityManager` tells `MappedInputManager`, which then skips
    CrossPoint's Home-button classifier: Home no longer exits by itself, and
    the Home key's CrossPoint actions (for example frontlight or refresh set
    on Home) don't fire; power-button actions still do.
    `PimScreen::pressedButtonAction()` reads Home tap/hold raw and the X4 Pro
    Left/Right keys as `Button::Up`/`Down` (fixed side pair, untouched by the
    reader's front-button remapping), hold 700 ms like the Home key.
    Screens override `onButtonAction()`; otherwise Today and Launcher go to
    CrossPoint Home (until 1.13/8.2), Continue reading opens
    `APP_STATE.openEpubPath` or the library, Library opens the library, the
    rest log "not available here". Emulator (builder test screen): Right/
    Left taps give Next/Previous, Left hold gives nothing, Home tap and hold
    gave Today and Launcher then (now Launcher and Today), and CrossPoint's control centre still closes
    on Home. Known gaps: the mode switches one frame after a screen change
    (a Home tap in that frame uses the old handling); picking the current
    default stores nothing; a blocking
    transfer started from an organiser screen (Sync, later) can't be
    cancelled with Home yet. Hardware checks: a Left hold with action None
    must not turn the page on release; a Right hold mapped to Library opens
    it without moving its selection; two quick Home taps land on Home once. That the reader's remapping is unchanged rests on the code:
    `Up`/`Down` are the fixed side pair, and the classifier is skipped only
    while an organiser screen is current. Settings screen for the table: 1.15.
  - Control-centre tap band (1.10, design D6): `Activity::controlCentreTapBand()`
    (only in `CROSSPDA_PIM` builds, so other boards are byte-for-byte
    unchanged) returns -1 for CrossPoint's rule (44 px on its listed
    screens); `PimScreen` returns 32, so the title row stays tappable.
  - Emulator checks for 1.9/1.10 (builder test screen, which can open the
    other app's screen and a same-app screen): first organiser screen after
    Home, and Tasks to Calendar, half; Calendar to a new Calendar screen,
    taps, and closing the control centre, fast; tap at y=16 opens the
    control centre, the title row doesn't, CrossPoint Home at y=40 still
    does.
  - Hardware checks for 1.8: which controller the unit has (SSD1677,
    UC8179 or UC8279; UC8179 has no window, so every tick is a whole-panel
    fast refresh); the strip changes with no flash elsewhere; time per tick
    against `CROSSPDA_NO_DISPLAY_WINDOW=1`; strip ghosting after 2+ hours;
    after a tick, a tapped button's grey highlight clears on the next screen
    change (UC8279 re-syncs its old plane from the whole framebuffer, so it
    may not); night mode (every tick becomes a whole fast refresh) and the
    sunlight fading fix; USB plug and slide switch redraw everything; idle
    current and auto-sleep unchanged; the date changes at midnight.
    For 1.9/1.10: time a half refresh on app switch against fast on the
    unit's controller; ghosting after Tasks to Calendar; a strip push then an
    app-switch half leaves nothing stale; ghosting after a book page and back
    to the same app; strip ghosting after an idle hour, and the clean on the
    next tap; strip taps at y=16 on the real touch panel open the control
    centre, y=40 on an organiser screen doesn't, CrossPoint Home still does;
    all marks with 12-hour time don't touch the time.
  - Hardware checks for 1.3 (with task 15.3): time from wake to first page and
    then the store open time with ~10,000 items; free internal heap after the
    silent reboot into Join Network (the store now opens there too); a short
    button press during a long open is missed, so see how long that window is.
  - Sizes after 1.5: x4pro RAM 113,636 B, flash 5,421,962 B (82.7%; the
    store itself added 59 KB in 1.3). The `default` env is 5,454,191 B flash,
    +368 B over the pre-UI baseline (three strings and the frame counter), RAM
    unchanged: PlatformIO lists PimStore and PimUi in its dependency graph (it
    ignores `#if` when scanning), but nothing from them is linked.
  - 1.8 added no strings; x4pro flash 5,422,478 B before review fixes (most
    strip code links only once a real organiser screen exists), `default`
    env unchanged.
  - Organiser strings so far (1.3-1.8): 8 keys, about 680 B on every
    board's flash (the `default` env is 5,454,503 B, +680 B over the pre-UI
    5,453,823 B, which also includes the 24 B frame counter).
  - **Watch: translated strings cost every board.** Each `STR_*` key adds its
    English text plus about 2 bytes per language (35 languages) to all
    builds, PIM or not. Hundreds of PIM strings could add 20-30 KB to other
    boards. The English blob is 11.6 KB of a 32 KB limit (15-bit offsets).
    Measured: the 8 Launcher strings (1.13) added 616 B the 6 picker strings (1.14) 336 B, and the 1.15 settings strings (26 added, 2 unused picker strings removed) 2,192 B to the default env: about 80 B per key, as each key has a slot in every language table.

### Emulator (Windows)

**Dummy weather (19.1):** emulator builds define `CROSSPDA_DEV_WEATHER` (through `CROSSPOINT_EMULATOR`; a device dev build can add `-DCROSSPDA_DEV_WEATHER=1`). Copy `test/pim_ui/weather/dev-forecast.json` to `<sdcard>/CrossPDA/dev/forecast.json` and save a place (`python3 test/pim_ui/weather/make_cache.py place --sd <sdcard> --name Nottingham --lat 52.95 --lon -1.15`, emulator closed, store backed up first); every weather screen then shows the sample week starting today (serial: "Dummy weather from …"). Delete the file to go back; the dummy cache stays until the next real fetch (see the README there).

`C:\Users\Ben\Documents\Codex\crosspoint-builder-test` (git repo, private
remote github.com/zeroesandonesdev/crosspoint-builder; its own HANDOVER.md). It runs the real firmware and SDK with the X4 Pro
hardware faked. `Run-Crosspoint.ps1` builds from GitHub, so work must be
pushed to a branch first:

```
powershell -NoProfile -ExecutionPolicy Bypass -File "C:\Users\Ben\Documents\Codex\crosspoint-builder-test\Run-Crosspoint.ps1" -Repository https://github.com/zeroesandonesdev/CrossPDA -Revision crosspda
```

`-RunLast` reopens the last build. Keys: arrows = side buttons, P = power,
H/Esc = Home, mouse = touch. SD card = `data\sdcard`. Not emulated: Wi-Fi
(always offline), Bluetooth, USB, OTA, e-ink timing/ghosting, real heap
limits, timer wake. Tested with CrossPDA `1295311d` and `8381fc7b`; new SDK
use may need emulator additions.

For unpushed work, `tools/devlocal.sh /home/ben/CrossPDA [configure]` (in
the builder, run from WSL) copies this checkout and builds
`data\builds\dev-local\Release\crosspoint_emulator.exe`; use `configure`
after adding source files or strings. For checks without touching the
mouse, write commands to `data\emulator-input.txt` (`tap X Y`, `hold X Y
MS`, `key left|right|power|home [MS]`, `wait MS`, one per line, portrait
pixels); the emulator runs and deletes the file. Scratch test screens go in
the copied source only, never in this repo.

## Plan and specs (OpenSpec)

Planning is done with OpenSpec (`openspec` CLI 2.3.0, schema `spec-driven`,
root `/home/ben/CrossPDA/openspec/`). **Read the change documents before
building anything; they hold the agreed decisions and the reasons for them.**

- `openspec/changes/core-data-model/`: **step 1, ready to implement.** Proposal,
  5 specs (`pim-items`, `pim-organisation`, `pim-links`, `pim-recurrence`,
  `pim-store`), design and tasks. `openspec validate core-data-model --strict`
  passes.
- `openspec/changes/pim-apps-ui/`: **step 2, requirements only.** Proposal and 4
  specs (`pim-home`, `pim-navigation`, `pim-item-screens`, `pim-text-entry`).
  Design and tasks are written when step 2 starts.
- `openspec/changes/hub-sync/`: **step 3, requirements only.** Desktop app,
  sync protocol between copies, plugin host, Share to CrossPDA (specs
  `pim-sync`, `hub-app`, `hub-plugins`, `share-to-crosspda`).
- `openspec/changes/hub-desktop-redesign/`: **built; owner checks left
  (2026-12-27).** Palm Desktop-style layout for the desktop app, desktop
  Sync now to a waiting device, and automatic sync on both sides (specs
  `hub-app`, `pim-sync`; design D1-D16). Groups 1-11 done; left are 12.1
  (battery figures) and 13.1-13.2 (owner reviews and X4 Pro tests). See
  "Hub desktop app", "Automatic sync" below and each task's "As built"
  notes.
- `openspec/changes/joplin-plugin/`: **step 4, requirements only** (spec
  `joplin-sync`).
- `openspec/changes/android-hub/`: **step 5, requirements only** (specs
  `hub-android`, `android-calendar-contacts`, `share-from-android`).
- `openspec list` shows changes; `openspec status --change <name>` shows progress.
  `openspec view` shows "0 specs" until a change is built and archived: specs
  live inside their change until then.

### Roadmap

1. Device: core data model + store (`core-data-model`), including two hardware
   checks (timer wake for alarms, Bluetooth keyboard).
2. Device: the four apps, home screen, navigation (`pim-apps-ui`).
3. Desktop app ("Palm Desktop") + device-to-desktop sync.
4. Joplin plugin on the desktop, via Joplin desktop's Data API.
5. Android app (shares the desktop's code) + phone sync + calendar/contacts
   plugins.

### Key decisions (details and reasons in the change documents)

- **Fork CrossPoint** rather than write from scratch. The PIM is built into the
  firmware, because CrossPoint's SD plugins can't run code on the device.
- **Model B:** one item can carry several roles (note/task/event/contact), so a
  note *becomes* a task by ticking a box, without copies. Existing notes attach
  by **two-way shared links**. Scheduling a task adds the event role, so its
  attachments come along.
- **Notebooks are the categories** for all four apps: a nested tree, one
  notebook per item, a parent includes its children, and a default notebook for
  new items. **Tags** stay in the data model, with no device screens yet.
- **Store:** an append-only, checksummed log in `/CrossPDA/records-<N>.log` on the SD
  card (not SQLite, for program space; not under `/.crosspoint/`, which is a
  disposable cache), loaded into PSRAM. Sync-ready from day one: 128-bit random
  IDs, origin copy ID, hybrid-clock versions, deletion markers, unknown fields
  preserved.
- **Repeats:** Palm-level event repeats as an iCalendar RRULE subset; tasks
  repeat on a fixed schedule, showing only the latest missed occurrence.
- **Sync architecture:** hub-based, like HotSync conduits. The device only
  speaks CrossPDA's own protocol to the desktop/Android app; plugins there
  translate to Joplin, Google and so on. The device may fetch public, keyless
  data directly (weather from Open-Meteo, as a user setting).
- **Joplin:** owner uses E2EE with a self-hosted Joplin Server, so the device
  never talks to Joplin directly. The plugin syncs **notes and to-dos only**
  (not contacts or events), **text only** (no attachments). Owner's library,
  measured 2026-12-06: 360 notes, 112 notebooks, 0 tags, 0 to-dos, 1.25 MB of
  text, ~190 MB of attachments.
- **Desktop + Android:** Kotlin Multiplatform (one codebase), from step 3.
- **UI:** portrait main view (Palm's 160x160 at 3x = 480 px width); home is
  Today (widgets) or Launcher, by user choice; app strip on every screen;
  user-remappable buttons; one detail screen for every item.
- **No email client.** Instead, "Share to CrossPDA" in the hub apps (Android
  share sheet; desktop drag and drop, paste, or an optional capture mailbox)
  turns emails, web pages and text into notes. Items carry an optional
  **source** (kind, from, date, reference) for this.
- **Private records** (flag in the data model; hidden behind a PIN on screen,
  not encryption).
- **Palm's record pattern at finger size:** content first, Details popup for
  settings, but **linked items and Link always visible**, never in a menu.
  Rows 48/64/80 px (density setting, Medium default); Palm's 3x pixel scale
  (~33 px rows, ~3.8 mm) is too small for fingers.
- **Bottom of every screen:** a context-aware action bar (record: Back / New /
  Delete / Details, Link inside Details; list: Back / New / Search / Show...) above a 5-slot app strip (Home,
  Calendar, Contacts, Tasks, Notes). Row taps always open the record; no
  hidden gestures. **Link** opens a picker suited to the open record (on a
  note: Make it a task, Schedule it, Attach to a task...; on a contact: New note
  about..., New meeting with...), then Search... and New linked item;
  choosing an existing item is a search screen with role tabs (D36).
- **Today is a timeline** (like Pebble's): a Now block of user-chosen widgets
  in the middle, past above (events, completed tasks, edited notes, shared
  items), future below (events, dated tasks, birthdays, forecasts on day
  headers). Entry types, notebooks and reach (default 30 days back, 90 ahead)
  are user settings. Undated tasks stay off it. Spec `pim-timeline`.
- **Offline first:** only weather fetch, place search, Wi-Fi sync, update checks
  and clock correction may use the network (spec `pim-offline`).
- **Clock** (world clock, stopwatch, timer, alarm clock). The X4 Pro has **no
  audio**, so alarms and timers wake the device, show a full-screen notice and
  can flash the frontlight; missed ones go to the Now block. **Calculator.**
  **Owner info** on the sleep screen, optional **lock on wake**, one PIN shared
  with private records.
- **Keyboard word suggestions:** user's own words (never from private items),
  English (UK, default) / English (US) word lists on the SD card (more
  installable), StarDict headwords. No auto-correct. Word-frequency lists must
  come from an openly licensed source (choose in step 2's design).
- **Status strip** (date, time, battery, marks) on every PIM screen and, by
  default, while reading. CrossPoint already draws battery (top right) and an
  optional clock (top left) in every header (`src/components/themes/BaseTheme.cpp`
  ~353-400) but **no date**, and the reader replaces it with its own bottom bar.
  Built in 1.8 as the organiser's own strip (`PimScreen`); the date in
  CrossPoint's header came with 13.2 (the reader keeps its own bar);
  tapping it opens CrossPoint's control centre (`ActivityManager.cpp` ~141-160:
  top 44 px on CrossPoint screens, the 32 px strip on organiser screens). Reuse `src/util/Timezones.cpp` for the world clock.
- **Step 2 design written** (`openspec/changes/pim-apps-ui/design.md`, D1-D22):
  shared `PimScreen` frame; testable logic in `lib/PimUi/`, screens in
  `src/activities/pim/`; home via one hook in `ActivityManager::goHome()`;
  timeline built a page at a time; alarms wake by BM8563 INT if wired, else
  ESP32 timer in hops; fonts = built-in Noto Sans/Ubuntu (font question
  settled); flash budget ~150 KB store / ~700 KB UI / >=300 KB spare, build
  fails above 95% of the app slot. Tasks for step 2 not yet written.
- **Screen frame:** 32 px status strip, 56 px title row, 584 px content,
  64 px action bar, 64 px app strip. The control-centre tap band is the
  32 px strip on PIM screens (built in 1.10) so the title row stays tappable.
- **Word lists:** SCOWL (UK/US spelling) + wordfreq (frequencies, CC BY-SA
  4.0), generated by `tools/words/` into `/CrossPDA/words/*.txt` with a
  `LICENSES.txt`. **Weather fields** listed in design D14 (BigWeather's plus
  feels-like, rain mm, humidity, dew point, visibility, cloud cover).
- **Calendar** (from the owner's DateBk mockups, 2026-12-06): Day view (weekday
  strip, untimed items incl. floating to-dos, hours 08-18 by default), Week
  grid, Week boxes, Month (week numbers, titles or marks); an always-visible
  48 px view row; view row Today and the views, action bar New/Go to/Show...; New makes appointments,
  to-dos and floating to-dos; tap an empty hour for a new appointment.
  **Views are modules** (design D22: `CalendarView` interface + registry), so
  new views are cheap to try; List and To-do views are the next candidates.
  Not chosen: status, advance notice, quick date buttons, day journal,
  linked note/contact from New, alarm list.
- **Books access:** Launcher -> Books (CrossPoint's library), Files, the
  reading widget (on by default, shows progress, resumes the book), and button
  actions Continue reading / Library. Waking mid-book reopens the book, as
  in CrossPoint (owner, 2026-12-11); otherwise wake opens Today at Now. No Books slot in the
  app strip.
- **Notes formatting:** bold, italic, underline (`<u>`, as Joplin uses) shown
  formatted in the viewer **and while editing** (markers hidden; own
  `StyledTextArea`, design D10), from a formatting row above the keyboard
  (B/I/U/list/checkbox/heading). **Export** one note, a notebook or all notes
  as `.txt` or plain `.md` (no front matter, owner's choice) to
  `/CrossPDA/export/<date time>/` (spec `pim-export`, design D23).
- **CrossPoint files CrossPDA edits:** see "Merge-conflict watch list"
  below. Still expected later: `BaseTheme.cpp`,
  `EpubReaderActivity`. Keep each edit a small hook.
- **Weather app** modelled on the owner's BigWeather (Pebble, `~/BigWeather`):
  now + quick answers, hourly, 7-day, details; saved places (Current from the
  phone later); coordinates rounded to 2 dp and nearest-hour readings, both
  lessons from BigWeather; forecasts on calendar days, event locations, and
  rain warnings for outdoor notebooks on Today.
- **Data safety from day one:** trash (30 days), automatic weekly backups in
  `/CrossPDA/backups/`, a backup before any firmware update.
- **Import** `.vcf`, `.ics` and Joplin Markdown exports from the SD card, so the
  device is useful before sync exists. **Book highlights to Notes.**
  **UK defaults:** 24 h, Monday first,
  day-month-year.
- **Search** matches every word, in any order; title matches first.
- **SD storage is unencrypted for now**, with all file access in one layer so
  encryption can be added later.

## Small-device budget (owner, 2026-12-11)

How this fork reads `.agents/rules/hardware-resources.md` "unused features
must cost nothing": it is strict for the X4/X3 (ESP32-C3) builds (the
`default` env and the other C3 envs). Organiser-driven changes may cost
those builds at most **4 KB of flash in total (raised from 1 KB to 2 KB on
2026-12-11 for 8.2's labels, then to 4 KB on 2026-12-12 for 9.3's), no new static RAM, and
256 B of heap held only while a screen is open**. Each use is measured on
the `default` env and recorded here with its reason; going past the budget
needs the owner. Other builds without the organiser may take small costs;
the X4 Pro's organiser code is held to its own budget
(`scripts/check_flash_budget.py`).

| Change | Flash | Heap while open | Reason |
| --- | --- | --- | --- |
| 16.5 `SettingsRows`/`Host` | 450 B | ~20 B (settings screen) | share CrossPoint's settings rows instead of copying them (D37) |
| 8.2 Today labels (12 `STR_PIM_*`) | 1,008 B | none | every label has a slot in all 35 language tables, so each costs about 84 B even where it is never shown |
| 9.2 shared sleep Wi-Fi join, `FetchOptions` abort and timeout | 58 B | none | the weather fetch reuses CrossPoint's sleep join and download code instead of copying them |
| 9.3 weather labels (7 `STR_PIM_*`) | 512 B | none | the weather app's rain answers and settings rows |
| 10.2 clock labels (3 `STR_PIM_*`) and `timezones::activeRule()` | 308 B | none | Alarm, Timer, Snooze; the device zone's rule for the organiser |
| 11.1 PIN labels (7 `STR_PIM_*`) | 488 B | none | PIN, Wrong PIN, Private, Security, Current PIN, New PIN, PINs don't match |
| 11.2 lock labels (3 `STR_PIM_*`) | 324 B | none | Lock on wake, Owner information, The SD card isn't encrypted; shared hooks inlined to 0 B |
| 14.1 calculator labels (3 `STR_PIM_*`) | 168 B | none | Copy to note (removed in 19.3), Copied to note, Error |
| 13.1 highlight labels (4 `STR_PIM_*`) | 360 B | none | Highlights to Notes, Notebook for highlights, One per book, One per highlight; reader hooks guarded, code identical |
| 13.2 reading bar position label (1 `STR_PIM_*`) | 160 B | none | Status Bar Position; reader and theme hooks guarded, code identical |
| Home screen setting removed (2 strings) | −160 B | none | Home, Home screen |
| 17.1 copy and paste (3 strings) | +160 B | none | Copy, Cut, Paste |
| **Left** | **250 B** | **~236 B** | |

**Character sets per build gate (owner, 2026-12-24):** `gen_i18n.py` built `CHARACTER_SETS` from every string, gated or not, so organiser and News text changed X4 bytes. It now emits one set per gate (`#if CROSSPDA_NEWS` / `#elif CROSSPDA_PIM` / `#else`). Default build 5,454,749 → **5,454,797 B** (+48 B, RAM 67,920 unchanged): the owner chose this over dropping the unused array (nothing reads it since upstream 82bd44e4), which would have saved 4,544 B. Gated strings no longer change the X4 build.

**Label gate (news-reader 1.1, 2026-12-14):** `STR_PIM_*` labels are no longer built on X4/X3, so the default build fell by 26,112 B to 5,454,749 B (RAM unchanged), and organiser labels now cost X4/X3 nothing. The label part of the 3,846 B above is gone; the code part stays. **Owner decision 2026-12-14: the fixed 4 KB budget is dropped.** Every change to the X4/X3 `default` build is still measured and reported (flash, static RAM, heap) with its reason, and organiser code stays under its flags; the table above is history.

## Merge-conflict watch list

CrossPoint files this fork edits, checked against
`git diff $(git merge-base HEAD origin/develop) HEAD --stat` on 2026-12-08
(everything else is new: `src/activities/pim/`, `lib/Pim*`, `test/pim_*`,
`docs/pim-record-format.md`, `openspec/`). When merging from upstream, these
are where conflicts will appear. Each hook is small and, in C++, behind
`CROSSPDA_PIM` unless noted.

| File | Hook |
| --- | --- |
| `src/main.cpp` sleep Wi-Fi join | Since 9.2: the join loop of `joinWifiForSleep` is `savedwifi::join(expired)` (declared in `src/network/SavedWifiJoin.h`, defined in `main.cpp`), log tag `WIFI`; `enterDeepSleep` cancels the weather job (`pim_weather::stopJob`) and, after `syncBookOnSleep`, fetches stale forecasts, both under `CROSSPDA_PIM`. An upstream change to the sleep join or the order of sleep-time network work needs porting here. |
| `src/main.cpp` Quick Resume sleep frame | Since 11.1: `enterDeepSleep` skips `saveSleepFrameBuffer()` when an organiser screen may show a private record (`ActivityManager::isOrganiserShown()`, `PimNavigation::mayShowPrivate()`), under `CROSSPDA_PIM`. An upstream change to the Quick Resume frame needs this rule kept. |
| `src/activities/boot_sleep/SleepActivity.{h,cpp}` | Since 11.2: `onEnter` draws the chosen mode in `renderSleepScreen()` (not guarded, `always_inline`), then `pim_lock::drawOwnerInfo()` under `CROSSPDA_PIM` (a box at the bottom centre, edges on 8-px multiples, two window pushes or `displayRetainedGrayscaleOverlay`); with a lock armed Quick Resume falls back to the default screen and transparent modes draw over white. |
| `src/activities/reader/ClipSelectionActivity.{h,cpp}`, `src/components/themes/BaseTheme.cpp` (`drawSelectionActions`), `src/activities/ActivityResult.h`, `src/activities/reader/EpubReaderActivity.cpp`, `test/test_clipping_selection_text.py` | Since 13.1: under `CROSSPDA_PIM` a 4th selection button "Notes" (`kSelectionActionCount`, the `SELECTION_ACTIONS` entry, its label and width); `ClippingResult::Action::Notes` (unguarded, no code); the reader's clip result handler sends the passage with `pim_reader::sendHighlight`; the guarded include is last in the include block; the Python test copies the `#if CROSSPDA_PIM` count block. |
| `src/activities/reader/EpubReaderActivity.{h,cpp}` (reading bar position) | Since 13.2, under `CROSSPDA_PIM`: `statusBarTopShift()` (constexpr 0 on other builds) is added at every top-margin use (clip selection, Lookup, footnotes, `clippingAtPoint`, the `renderBook` top margin); any new upstream top-margin use must add it. `renderBook` moves the bar's lane to the top and keeps the viewport height; `renderStatusBar` draws at the top XTC-style (`fillMargin=false`); `refreshPimBar` in `loop()` updates the clock each minute (grey or night pages: a normal redraw; plain pages: a band push counted toward the clean refresh) and redraws once if the position changes. The Top layout assumes `statusBarOffsetY == 0` and equal reader/status bar heights (true on the X4 Pro). |
| `src/components/themes/BaseTheme.cpp` (`applyHeaderStatus`) | Since 13.2, under `CROSSPDA_PIM`: the header clock text gains the date (organiser date order, English names) from the same `halClock` time. |
| `src/activities/ActivityManager.cpp`, `Activity.h` | Since 11.2: `controlCentreTapBand() == 0` means no control centre by tap or gesture (the lock screen); `ownBand != 0` is outside the guard but constant on other builds. |
| `src/util/Timezones.{h,cpp}` | Since 10.2 (not guarded): `activeRule(buf, size)` returns the rule `applyToClock()` sets (the table rule, or a fixed offset when DST is forced); `applyToClock()` calls it. The organiser's device zone uses the same rule. |
| `src/main.cpp` fonts, `lib/EpdFont/scripts/*`, `src/fontIds.h` | Since 10.2: the clock digit font (`notosans_digits_bold`, `CLOCK_DIGITS_FONT_ID`) is inserted under `CROSSPDA_PIM`; `fontconvert.py` has `--only-additional-intervals`; `convert-builtin-fonts.sh` and `build-font-ids.sh` list it (its id was computed with the script's formula, as ruby wasn't installed). |
| `src/network/HttpDownloader.{h,cpp}` | Since 9.2: `FetchOptions::shouldAbort` and `timeoutMs`, passed to the secure GET; defaults keep upstream behaviour. |
| `src/main.cpp` | Includes `PimService`; opens the store once the first frame is drawn (`pimOpenPending`, `renderedFrameCount()`), counting that time as not idle; skipped in recovery mode and after a panic. Since 11.2: when the lock may be due (`lockMayBeDue`: a cold boot, or locked or armed in `LockRtc`), the store opens before the first frame (after the splash on the splash path), the Quick Resume frame is not loaded, and the first screen is the PIN pad (`pim_lock::lockScreen`); a store opened late also checks the lock first. The wake routing moved, unchanged, into `routeWake()` (not guarded, `always_inline` so X4/X3 code is the same). `enterDeepSleep` calls `PIM_SERVICE.noteSleep()`, keeps `lastSleepFromReader` while locked, and saves no Quick Resume frame while a lock is armed. |
| `src/activities/ActivityManager.{h,cpp}` | `renderedFrames` counter (not guarded; used by `main.cpp`); `goHome()` with no item opens the organiser home; `goToBooks()` opens CrossPoint's home; each frame tells `MappedInputManager` whether the screen uses organiser buttons; the control-centre tap band can come from the screen (`controlCentreTapBand()`; the upstream status-bar tap condition was rewritten outside the guard, same behaviour). |
| `src/activities/Activity.h` | Virtuals `controlCentreTapBand()` and `usesOrganiserButtons()`. |
| `src/activities/settings/SettingsActivity.{h,cpp}` | Since 16.5 (D37, not guarded): the rows of a section and what a tap does moved, almost unchanged, from `SettingsActivity` into `SettingsRows` in the same files, behind a small `SettingsRows::Host` (child screens, Controls groups, redraw, theme). `SettingsActivity` and the organiser's `SettingsSectionScreen` are both hosts. An upstream change to `rebuildSettings()`, `toggleSelectedSetting()` (now `SettingsRows::activate()`), the action list or `sectionFor()` needs porting here and a look at the organiser's Settings. 450 B more flash on the default env (the virtual `Host`), and about 20 B more heap while CrossPoint's settings screen is open; accepted by the owner within the small-device budget below. |
| `src/activities/settings/SettingsActivity.cpp` action names | `SettingsSectionScreen::copyRows()` places the organiser rows by CrossPoint's `SettingAction::KeyboardLayouts`, `CheckForUpdates`/`SdFirmwareUpdate`/`About` and `HomeButton`; a removed action row moves them to the end of the section; a renamed enumerator breaks the build. |
| `src/activities/ActivityManager.cpp` `goToSettings()` | With the organiser, opens its Settings (`PimNavigation::openSettings()`) instead of `SettingsListActivity`. |
| `src/components/UiAppHost.h` | `FreeInkApp<36, 6>` under `CROSSPDA_PIM` (upstream 24): the Tasks list needs a row and a tick-box tap area per row. 384 B more RAM per open screen on the X4 Pro; other builds unchanged. |
| `src/activities/home/HomeActivity.h` | `isHomeActivity()` is false, as the organiser home is home. |
| `src/MappedInputManager.{h,cpp}` | Organiser Home-key tap and hold (with haptics), and CrossPoint's Home-button actions skipped while an organiser screen has the buttons (the `organiserButtonsOn()` helper and that `if` are not guarded; false without the flag). |
| `src/activities/settings/OtaUpdateActivity.{h,cpp}` | Backup before installing (`PIM_SERVICE.backupBeforeUpdate()`); "updates not in this build" message when no release URL is set (not guarded). |
| `src/activities/settings/SdFirmwareUpdateActivity.cpp` | Backup before installing from the SD card. |
| `src/network/OtaUpdater.{h,cpp}` | Release URL from `CROSSPDA_RELEASES_URL` and `isConfigured()` (not guarded). The upstream GitHub URL is gone for every board, so without the define no build checks for updates. |
| `lib/GfxRenderer/GfxRenderer.{h,cpp}`, `lib/hal/HalDisplay.h` | `displayWindow()` for status-strip-only pushes (not guarded; generic enough to offer upstream). |
| `lib/I18n/translations/english.yaml` | `STR_PIM_*` strings and `STR_UPDATES_NOT_IN_BUILD` (in every build: about 80 B of flash per key on the default env). |
| `platformio.ini` | `[crosspda]` section (flag, `PimStore`/`PimUi`, flash budget script) used by the three X4 Pro envs; the comment there documents `-DCROSSPDA_NO_DISPLAY_WINDOW=1`. |
| `scripts/check_flash_budget.py` | New file, but run by the X4 Pro envs. |
| `test/CMakeLists.txt` | Adds `pim_store`, `pim_ui`, `pim_recurrence`. |
| `SCOPE.md`, `USER_GUIDE.md` | Fork note; the update-check line. |

## Device checklist (X4 Pro, for the owner)

Everything here needs the real device; the emulator can't show it. Work top
to bottom (later checks depend on earlier ones), record results and figures
in this file, and tick the matching task. Serial log: `pio device monitor`.

**A. Hardware basics (`core-data-model`)**
1. 1.1 Wake timer: the throwaway `spike/wake-timer` firmware wakes unattended
   after 2 minutes of deep sleep and redraws. Needed by 10.4.
2. 1.2 Bluetooth keyboard: the `spike/ble-keyboard` firmware pairs a keyboard;
   Shift, Backspace and Enter work. Needed by 7.5.
3. 1.3 Free PSRAM on the stock `x4pro` build with a large EPUB open (serial).
4. 2.3 Updates menu offers no CrossPoint release and makes no request while
   `CROSSPDA_RELEASES_URL` is empty.
5. 8.1 Sample data (360 items, 112 notebooks, 1.25 MB text) through the debug
   hook: open time, compaction time, PSRAM, plus the 8.1 carry-overs under
   "Next steps". With the `x4pro` build (not `x4pro-gh_release`, which has no
   hook) and `pio device monitor`, type `CMD:PIMSAMPLE JOPLIN`, then
   `CMD:PIMSAMPLE COMPACT`. Record `createMs`, `openMs`, `compactMs`,
   `psramFree`/`psramLargest` and `heapFree` from the `PIMSAMPLE_OK` lines, and
   the firmware size from the build. `CMD:PIMSAMPLE CLEAR` removes the sample
   (only items marked as sample data; anything of yours stays). It also deletes
   your edits to sample event occurrences and your links to sample items, and
   removes an empty notebook of yours placed under "Sample data".
6. 8.2 Power-cycle during repeated saves, 10 times or more: every reopen
   loads with no lost records.
7. 8.3 Flash a newer build over one with data, settings, Wi-Fi and a book in
   progress (USB upload, then the web installer's "Custom .bin"): all kept.

**B. Organiser device tasks (`pim-apps-ui`)**
8. 7.5 Bluetooth keyboard typing in the organiser: on-screen keyboard hidden,
   landscape, Tab, Shift+arrows, Ctrl+B/I/U (after 1.2).
9. 9.4 A real weather fetch on Wi-Fi with 40 KB internal heap kept for TLS
   (no new firmware needed). With `pio device monitor` open, save a Wi-Fi
   network, then Weather > Update (and once more with a stale forecast,
   by putting the device to sleep). Record the `WTH` lines: "Heap after
   join: N free, N largest", "Job done in N ms: lowest heap
   N; stack N bytes unused", or "Too little internal heap ... no request"
   if it refused.
10. 10.4 Alarms that wake the device (timer hops, design D15; this also
    answers 1.1, so the `spike/wake-timer` firmware won't be built):
    - Settings > Organiser > Flash light for alarms: On.
    - Clock > Timer: start 3 min; put the device to sleep; wait. It should
      wake by itself, show the timer notice on Home and flash three times
      after the notice is drawn.
    - Clock > Alarms: an alarm 20-30 min ahead; sleep; wait. Hops in
      between must show nothing and keep the light off.
    - With the serial log (`pio device monitor`), watch for "Timer wake in N
      s" before each sleep, "Silent hop N" on each hop, and "Timer wake: due
      after N hops" at the end. Note how early or late the notice was.
    - Read a book across an alarm time, then sleep: the notice should come
      at once on Home, marked "N min late".
    - Measure the sleep current after a few hops against a normal sleep
      (button wake only); record both here for 1.1.
11. 15.3 Refresh quality (`displayWindow` against the fallback), wake-to-Today
    time, PSRAM and internal heap with 10,000 items. `CMD:PIMSAMPLE 10000`
    (optional notebook count and text KB after it; defaults one notebook per 30
    items and 400 B of text per item) adds them and reports the reopen;
    `CMD:PIMSTATS` prints items, log size and memory at any time. Then sleep
    and wake: record `First screen drawn N ms after boot` and `Store Ok in N ms`
    from the log. `CMD:PIMSAMPLE CLEAR` afterwards.

**C. Look and feel from recent work (no task numbers, just confirm)**
12. App strip at the bottom: the five names evenly spaced on every screen
    (15.4).
13. Long popups (menus, Share) scroll by touch.
14. In a book, select one word: the bar offers Look Up (30.3).
15. Library → Covers, in landscape (30.5).
16. Files → long-press a 50 MB+ file → Copy: finishes, and the copy opens
    (30.8).
17. Agenda: the weather line, its age ("5°C · 5 h old"), and the grey arrows
    (24.5, 15.1).
18. In a book, select text → Share → Note → New: the note opens with the caret
    under the text; Back returns to the page (15.5).
19. Offline mark: away from Wi-Fi, Weather → Update shows "Offline" and the
    mark in the status bar; join Wi-Fi (Settings) and the mark goes within a
    second (15.1; the emulator has no Wi-Fi).
20. Import your real Joplin export (Settings → Organiser → Import, open the
    export folder, "Import this folder"): record the time and the summary,
    check the notebook tree; import it again and expect everything
    "unchanged" (12.1-12.2). Also a phone `.vcf` and a calendar `.ics`.
21. Export a notebook as `.md` and all notes as `.txt` (Settings → Organiser →
    Export), then open the files on a PC over USB (12.3).

**D. News plugin (`news-reader` group 0; works on stock CrossPoint too)**
22. Copy `plugins/news/` from this repo to `/plugins/news/` on the card;
    Settings → Connectivity → Plugins on. Open the device's web page on a
    phone or computer → Plugins → News: add two feeds (one summary-only
    with Full text on), press Refresh. Expect EPUBs in `/News/<feed>/`
    that open in the reader, a failed-feed list for any bad URL, and Home →
    Plugins → News showing the feeds with their latest titles. Refresh
    again: nothing saved twice. Try an OPML import. Repeat once on stock
    CrossPoint if convenient (the emulator has no web server or Wi-Fi, so
    none of this has run live). On CrossPDA the device page is Books →
    Plugins → News (checked in the emulator, with the app-written page).
23. **News app (built in, `news-reader` groups 1-4.1).** With a saved Wi-Fi
    network: Launcher → News → Refresh. Expect the status line to count the
    feeds and end with "N new"; new articles appear unread (dot) and open
    in the reader; Back from the reader marks them read. Try New → Add feed
    (password field is masked), Edit, Remove (both options), Keep per feed,
    Import OPML. Refresh during reading is refused with a message. Check
    the plugin and app agree: refresh in one, then open the other.
24. **News at sleep (4.1).** Long-press a feed → Refresh at sleep → Every
    hour. Sleep with a saved network in range for more than an hour (or
    edit `lastRefresh` in `/plugins/news/app.json` to an old value). On
    wake expect new articles and a serial line `Sleep refresh in N ms ...`
    under 60 s; no `.part` files or `refresh.lock` left in `/News` or the
    plugin folder. Out of range: only one Wi-Fi try per hour. Measure how
    long sleep takes with it on; watch worker stack and heap in the log.

**E. Wait for computer (`hub-desktop-redesign` 10.1)**
25. Pair with the desktop app running on Windows, then Sync > Wait for
    computer. Press Sync now on the desktop twice with an edit between;
    each reaches the device, which waits again. Back ends waiting at once
    on the desktop (not after 30 s).
26. Sleep timer set to 1 minute, computer off, Wait for computer: the device
    sleeps at about 1 minute (serial "Auto-sleep triggered").
27. Change a setting on the desktop, Sync now while waiting, press Back: the
    device shows the new value without a restart.
28. An alarm due while waiting rings between syncs. With it ringing, press
    Sync now and then Snooze: the sync is refused (Abort 6, retry in 30 s),
    never two writers.
29. Battery % drop over 30-60 minutes of waiting (modem sleep is on while
    idle), and how long a Sync now takes to start.
30. 20+ Sync nows and an hour of idle waiting: compare the serial lines
    "TLS ... internal heap X free, largest Y", the job's "lowest heap" and
    "stack N unused" across cycles; they should stay flat.

**F. Automatic sync (`hub-desktop-redesign` 11.2-11.4, task 13.2)**
31. Settings > Sync > Automatic sync: each mode but Off warns first; Cancel
    keeps the old mode. The Sync screen's Automatic sync row shows the mode.
32. When plugged in, on USB with the desktop app running: a desktop edit
    reaches the device about 5 s later with no button pressed; a device
    edit reaches the desktop about 5 s after saving. Unplug: the connection
    ends within about 10 s (USB debounce).
33. Leave it plugged in past full charge (charging stops near 100%): live
    sync should stay on (full-charge latch); log the serial lines for USB
    and the charge state. Unplug at 100%: it should stop once the
    percentage drops.
34. Plugged in + battery, 15 min, on battery: one sync per interval while
    awake, one about 5 s after an edit (at most once a minute), one after
    waking if the last sync is an interval old.
35. Open a book: the live connection stops at once; close it: it comes
    back. Open USB Drive, the web server or the OPDS catalog during a live
    sync: the sync stops before they start (serial "Background ... stop").
36. Open a note on the device, edit the same note on the desktop and let it
    sync, then Edit and save on the device: both texts are kept (the typed
    one as a new note, with a message).
37. Serial "longest store step N ms" for a first sync and for a ~1 MB item
    (the "Syncing a large item..." strip line should show); internal heap
    ("lowest heap") while live on the heaviest organiser screen.
38. Battery use per mode for task 12.1 (Plugged in + battery at 15/30/60
    min, Always live over a day).

## Device sync store (`lib/PimStore`, hub-sync group 2, 2026-12-25)

- **Field stamps** (tag 65520, `PimSync.h`, `PimStamps.cpp`): every item and
  settings save goes through `PimStore::appendStamped()`, which compares
  with the stored version (an item read once from the card; a settings record
  rebuilt from memory) and stamps the fields that changed (`stampEntry`). Notebooks, tags and links carry none. `decodeItem` hides tag
  65520 from `Item::unknown` and `readSettings()` leaves it out, so screens
  never see it; `writeSettings()` drops one passed back. Cost on the PC: a save
  of a 2 KB note went from about 10 to 18 µs with the fake card (the extra
  card read; stamping itself is 0.6 µs).
- **Labelled markers:** `deleteItem` writes tag 65521 with the record's last
  fields on the markers of the links and changed occurrences it takes;
  `deleteRecord(type, id, deletedWith)`. The label goes in tag order; an
  unreadable or too-large record gets a plain marker. A user's unlink stays
  unlabelled.
- **Sync API on `PimStore`** (`PimStoreSync.cpp`): `idsToSend()` then
  `recordSize()`/`readRecord()` per ID (export); `applyBatch()` (clock-ahead
  check, newest-wins, one `Log::appendBytes` = one card sync, one time-index
  rebuild, vector raised, PIN change hides private items; takes the shared
  areas and refuses others); `dropUnlisted()` (ID list); `resetSyncIdentity()`
  (`Log::compact(nullptr, true)` + new sync file generation). The session
  itself (groups 5-7) is not built. Two rules it must follow: after every
  applied batch, reload `PimService`'s settings and reset its next-event and
  wake cursors (its cached settings would otherwise be written back over
  received ones, e.g. an old PIN); and if `dropUnlisted()` fails, don't mark
  the pairing's first session done.
- **Sync file** (`SyncPeers`, `PimSyncPeers.cpp`, owned by `PimStore`, opened
  at `open()`): `/CrossPDA/sync-peers-<N>.log`, rewritten into `N+1` past
  16 KB, older generations deleted at the next open. A generation written
  under another copy ID (Reset cut short) is dropped; an unreadable one is
  kept and saves are refused. It reads the Kotlin-
  written `test/pim_fixtures/sync-file/hub-written.log` (checked by hand,
  2026-12-25; no test yet, task 4.6).
- **Marker rule:** `compactNow()` drops markers 30 days old that every
  pairing's peer vector covers; no pairings, no drop.
- **PIN:** area 13 tag 1 (`kAreaSharedSecurity`). `PimStore::open()` moves an
  area 7 tag 4 PIN there, also when area 13 exists but area 7 is newer.
  Downgrade effect: firmware older than hub-sync reads only area 7, so after
  the move it acts as if no PIN were set; a PIN set on
  it comes back to area 13 at the next open of this firmware, but a PIN
  removed on it can't be seen (area 13 keeps the old one); `saveTyping()` writes area 13 only when the PIN
  changes and never an empty default record; `loadSettings()` reads it.
- **Restore** (`PimBackup.cpp`, `Restorer`): streamed through
  `Log::forEachRecord()` into the live log in 64 KB batches, modes
  `RestoreMode::FromBackup` and `Latest`; ends with `open()` and
  `compactNow()`. FromBackup deletes only after a whole clean read.
  `/CrossPDA/restore.unfinished` marks the writing; `OpenResult::
  restoreUnfinished` reports one left; `RestoreStatus` = Done, Refused,
  Unfinished or Uncompacted. `Log::restoreFrom` (byte copy) is gone; `finishPendingRestore`
  stays for a `restore.pending` left by older firmware. No device screen yet
  (task 7.3).
- **Flash (2026-12-25):** `x4pro` 6,206,234 B (94.7%; the build fails past
  95%, so about 19.7 KB is left), +15.8 KB for group 2 and its review fixes
  as linked now. Export,
  apply, ID list, reset and restore are not linked until groups 5 and 7 call
  them (about 6-8 KB more). The default build is unchanged (5,454,925 B).

## Hub desktop app (`hub/`, hub-sync groups 3-10; redesign groups 1-16, to 2026-12-28)

- **Redesign group 16 (2026-12-28, pushed e4d33852 to 55657627):** 16.1 frame;
  16.2 one button look; 16.3 DropDown filters and NoticeBar; 16.4 Agenda
  header; 16.5 Calendar header and Go to; 16.6 draggable pane dividers
  (`options.json` `paneWidths`); 16.7 Calendar side panel; 16.8 Contacts
  layout; 16.9 Sync page in sections; 16.10 other dialogs on DialogCard;
  16.11 Cut/Paste with `PimStore.createItems` / `Log.appendMany` (one append,
  all or none on a failed write; a crash can keep leading entries); 16.12
  Find (Ctrl+F, Tasks Look up, Agenda find bar); 16.13 no `<number>.dp` in
  `ui/panels` and `ui/layouts` (SourceRulesTest). Kotlin shared 212, desktop
  493, twice. Owner checks pending: 15.12 and 16.14 with
  `C:\Users\Ben\Documents\CrossPDA Hub Setup-group16.exe` (built from
  55657627, replaces Setup-dialogs.exe); also 14.7 (Setup-native.exe), then
  14.9 with `-Dhub.frame=custom`, 14.10 Mica and 14.11. Follow-up nit: make
  `PANE_LINE_WIDTH` (PaneDivider.kt) equal `LINE_WIDTH` (Basics.kt). The
  hub does not know Launcher id 13 (Projects) yet, if it keeps its own list.

- Kotlin Multiplatform Gradle build in `hub/`: `shared` (store, sync engine,
  network) and `desktop` (Compose app). Gradle 9.9.4 (wrapper committed),
  Kotlin 2.5.0, Compose Multiplatform 1.13.0, JDK 17. See `hub/README.md`.
- Run: `~/CrossPDA/hub/run-desktop.sh` (WSL; store
  `~/.local/share/crosspda`, `CROSSPDA_HUB_DIR` overrides; on Windows the
  store is `%APPDATA%\CrossPDA`). Under WSL, UDP discovery doesn't reach the
  hub, so a device or the emulator types `127.0.0.1`; a real X4 Pro on Wi-Fi
  needs the hub running on Windows itself (task 11.1, the MSI).
- Test: `export JAVA_HOME=~/.local/jdk/jdk-17.0.21.1+2 PATH=$JAVA_HOME/bin:$PATH;
  cd hub && ./gradlew --no-daemon :shared:jvmTest :desktop:check`. With the
  C++ end-to-end test: first `cmake --build build/test --target
  PimSyncE2eDevice`, then `PIM_SYNC_E2E_REQUIRED=1`. Counts on 2026-12-26:
  shared 201, desktop 292 (headless Compose UI tests); ctest 2,234. The tests read
  `test/pim_fixtures/` in place; cross-read fixtures (`sync-file/`,
  `backup/`, `pin/`) are checked by both the C++ and Kotlin tests, fail if a
  writer's bytes change, and are rewritten only with
  `PIM_FIXTURES_REGENERATE=1`.
- JDK: CI installs Temurin 17 (`hub` job in `.github/workflows/ci.yml`); in
  this WSL it is `~/.local/jdk/jdk-17.0.21.1+2`. Gradle never downloads a JDK.
- The desktop app (layout from `hub-desktop-redesign`, owner 2026-12-26;
  Palm Desktop's layout with CrossPDA's own look, names and icons — never
  Palm branding or artwork):
  - Frame (`ui/components/Frame.kt`): menu bar, toolbar, icon bar on the left
    (Agenda, Calendar, Contacts, Tasks, Notes, then Sync), status bar. Starts
    on Agenda; Tools > Options > Start in changes it. Rows: single click
    selects, double-click opens an edit window.
  - Built in layers so the look can change later (owner asked for this):
    `ui/skin` (colours, fonts, icons; built-in skins plus user skin files
    that change the look only — SVG icons are checked and drawn to bitmaps
    on the worker; a `skin-starting` marker falls back after a crashing
    skin), `ui/components` (table, timeline, tabs, alphabet strip...),
    `ui/panels` (each screen's parts), `ui/layouts` (`Screens.kt` places
    panels), then `AppModel` and the `*Data.kt` files. `Options.kt` is the
    single writer of `options.json` and keeps unknown keys.
  - Agenda: one full-width timeline with [<] / Now / [>]. Calendar: Day
    (with side panel), Week, Month; event window. Tasks: table with an
    optional details pane. Contacts: sortable columns and an A-Z strip on
    the right. Notes: three columns (notebook tree, note list, note) with
    Edit and a rendered View (`NoteMarkdown.kt` ports the device's parser;
    both sides check `test/pim_fixtures/markdown/cases.json`); opens in
    Edit.
  - Edit windows (`ui/panels/WindowParts.kt`): OK saves everything as one
    edit; links and tags are part of the draft (dropped on Cancel); new
    tasks and contacts write nothing until OK.
  - Sync page: paired devices with state, Sync now per device, Pair, Remove,
    Backup / Restore, and the sync log (`sync-log.json` in the store folder,
    last 100, with each sync's conflict notes). Private, PIN and Backup are
    in the toolbar and menus.
  - Desktop Sync now (protocol Wait `0x09` / Go `0x0A`, see
    `docs/pim-sync-protocol.md` "Waiting for the desktop"): the device
    chooses Sync > Wait for computer; the hub holds that connection without
    the store; Sync now (toolbar, F9, Sync menu) sends Go to waiting devices
    one at a time. Private items need the PIN as before.
  - Sync automatically (Tools > Options > Sync, on by default): about 5 s
    after the last change saved on the desktop, Go goes to every waiting
    device (`AutoSyncGo`); the sync log marks these "Automatic". Changes a
    sync merges never trigger it. The headless hub runs it too (a file
    named `auto-off` in its folder turns it off).
- **Threading rules (break these and the UI freezes or loses data):** store
  reads and edits run on `AppModel`'s worker; edits as
  `synchronized(storeLock) { sync.edit { ... } }` (sessions take storeLock
  then HubSync's monitor; never the reverse); `HubSync.edit` queues edits
  during a session, and correctness never depends on the "Sync running"
  flag; Compose state from other threads only inside
  `Snapshot.withMutableSnapshot`; the first store read starts after the
  window is composed (a publish during the first composition is missed —
  this caused flaky tests twice).
- **Sync safety in the editors:** saves send only the fields typed, each
  with its baseline; titles and one-line fields are newest-wins; a body a
  sync changed meanwhile keeps the synced text and the typed text becomes a
  D7 conflict note.
- Packaging (11.1, 2026-12-25): `./gradlew :desktop:packageDeb` (Linux,
  works in WSL); the Windows MSI only builds on Windows, via
  `hub/package-windows.ps1` (fetches a pinned JDK 17 and WiX 3.14.1 into
  `%TEMP%`, no install) or the manual `hub-windows` CI job. Per-user install;
  upgrade ID fixed in `build.gradle.kts` (never change it); raise
  `hub.version` in `hub/gradle.properties` for each release. Unsigned:
  SmartScreen asks once (More info, Run anyway).
- Setup.exe (2026-12-27, owner choice): `hub/package-windows.ps1` also
  fetches Inno Setup 6.7.4 (pinned SHA-256, unpacked with its own
  `/PORTABLE=1`, so nothing is installed) and builds `CrossPDA Hub
  Setup.exe` from `hub/packaging/windows/setup.iss` next to the MSI. It
  wraps the MSI (the MSI stays the installed program; Setup leaves no
  uninstall entry, no admin rights). If a copy is installed (found by
  UpgradeCode via `MsiEnumRelatedProducts`) it asks Keep my data (default)
  or Remove my data too. Order: the app must be closed; Remove backs up
  `%APPDATA%\CrossPDA` to `Documents\CrossPDA backup <date time>` and checks
  each file's size; quiet uninstall; Remove deletes the data folder; then
  the MSI's own wizard. A failed backup or uninstall leaves the data
  untouched. In the `[Code]` section no line may start with `#` or `[`
  (ISPP reads them). Copies of both files built 2026-12-27 are in the
  owner's Documents; the CI `hub-windows` job still builds only the MSI.
- Sizes with JNA (14.6, 2026-12-27): MSI 67,154,528 B and Setup.exe
  69,241,622 B (both +2.18 MB from JNA); the installed app folder is
  124,677,267 B. `jnidispatch.dll` ships in `app\resources` and
  `jna.boot.library.path` points there, so JNA unpacks nothing to %TEMP%.
- Not checked yet: the Setup.exe and the MSI on Windows (owner: fresh PC,
  Keep, Remove, Remove with the app open, cancelled MSI), the CI hub jobs
  (Actions are off on the fork), anything on the X4 Pro.

### PC sync test (owner's steps, emulator + hub, 2026-12-25)

1. In WSL: `~/CrossPDA/hub/run-desktop.sh` (first run downloads Gradle). The
   store is `~/.local/share/crosspda`. Allow Java if Windows Firewall asks.
2. Double-click the "CrossPDA Emulator" desktop icon (builder `Run-Dev.ps1`;
   the first build also downloads wolfSSL and mbedTLS).
3. In the hub window click "Pair a device".
4. Emulator: Launcher > Sync > Pair with a computer... After "No computer
   found" tap Enter address..., type `127.0.0.1` (the `.` is on the ?123
   page), OK.
5. Check both screens show the same code; Confirm on the hub, Match on the
   emulator. Then Done, Sync now.
6. Desktop Sync now: on the emulator choose Sync > Wait for computer; the
   hub's toolbar shows the device waiting; edit something on the hub and
   press Sync now (or F9); the emulator syncs and waits again. Cancel on the
   emulator ends waiting.
7. "Reset CrossPDA SD card" icon puts the emulator card back afterwards.

Scripted variant (no hub window): `./gradlew :shared:headlessHub
-PhubDir=<copy of ~/.local/share/crosspda>` — creating a file `edit` in that
folder adds a note, a file `go` sends Sync now. Checked this way on
2026-12-26 (two Go-started syncs, Cancel).

## News reader (`news-reader`, started 2026-12-24)

- Owner, 2026-12-24: news must also work if they go back to stock
  CrossPoint, so it comes in two parts sharing one set of files (design
  D12-D13): the **News plugin** (`plugins/news/`, files only, any CrossPoint
  firmware) built first, then the built-in CrossPDA News app (groups 1-4,
  under `CROSSPDA_NEWS`).
- Plugin: `plugin.js` (browser page: feeds, OPML import, Refresh, job-queue
  action `refresh`), `news-core.js` (all logic, also loaded by the Node
  tests), `FORMAT.md` (the shared contract the C++ app must follow exactly:
  `feeds.json` in the plugin folder, `/News/<folder>/<yyyy-mm-dd> <title>.epub`,
  `news-index.json` per feed), `README.md` (rewritten after each refresh as
  the on-device status page; owner chose one page over one entry per feed,
  since stock per-feed lists are JSON-only).
- Tests: `node --test test/news_plugin/news-core.test.js` (27 tests,
  including timing bounds on hostile input). Sample EPUBs:
  `node test/news_plugin/make-sample-epubs.js <out dir>`; they open in the
  emulator's reader.
- Gotchas: passwords are stored as plain text (the browser can't use the
  device key) and sent only to the feed's own origin; `/download` refuses
  dot-files, so the index isn't `.index.json`; `/api/files` answers `[]`
  for a missing folder, so always `/mkdir`; plugin-fs caps files at 256 KB,
  so the index goes through `/upload`; the relay caps bodies at 64 KB and
  doesn't follow redirects; `/api/fetch` returns no headers, so a page's
  charset must come from the file itself.

- **Built-in News app (groups 1.2-4.1, committed as f4247f27 on
  2026-12-24).** Flag `CROSSPDA_NEWS=1`
  is in `[crosspda]` in `platformio.ini` (all x4pro envs); the emulator
  needs it added beside `CROSSPDA_PIM=1` in its own CMakeLists (done
  locally in the builder folder, not committed there).
  - `lib/News/`: feed parsing (`NewsFeed`), markup/text (`NewsMarkup`,
    `NewsText`), article extraction (`NewsArticle`), EPUB writer
    (`NewsEpub`), dates (`NewsDate`, one grammar, zoneless = UTC), URLs and
    punycode (`NewsUrl`), the shared files (`NewsStore`: feeds.json,
    news-index.json, refresh.lock, app.json), the refresh pipeline
    (`NewsRefresh`, host-tested), feed/article edits (`NewsLibrary`).
    It must produce the same files as the plugin: golden tests
    (`test/news/golden/`, from `node test/news_plugin/make-goldens.js`)
    compare both, under three time zones.
  - `src/activities/news/`: `NewsFetch` (worker task pinned to the loop
    core; `start/cancel/stop/state`, plus `refreshAtSleep`), `NewsShelf`
    (loop-task edits, queued read marks), `NewsFeedsScreen`,
    `NewsArticlesScreen`, `NewsListScreen`, `NewsStatus`.
  - Limits: 200 items per feed, 2,500 index entries, 512 KB capped
    writers, 8-minute run, 3 minutes per feed, 10 s read timeout; the All
    list shows the newest 500.
  - Sleep refresh (4.1): setting in the feed long-press menu, stored in the
    app-only `/plugins/news/app.json` (`sleepRefreshHours`, `lastRefresh`,
    `lastAttempt`). Runs after weather in `enterDeepSleep()`, 60 s cap for
    the news step only, battery ≥20%, needs a feed, waits an hour after
    any try. An abandoned worker refuses further SD writes.
  - Gotchas: articles are opened only when no refresh (ours or the
    plugin's) is running, because keeping may delete files; deletes go
    through `removeBookFile()` so reader caches and clippings go too; read
    marks made during a refresh are queued (256) and saved when it ends or
    before sleep; Sync stays greyed on Launcher page one and News is alone
    on page two (owner); Sync is left off Settings > Launcher (12 rows, the
    organiser's lists don't scroll) and moves there skip it; Keep is one
    value for all feeds (feeds.json has one `keep`; owner confirmed).
  - Status page: after its own refreshes and feed changes the app rewrites
    the plugin's `status.json` and `README.md` as plugin.js does
    (`news::saveStatusPage`, FORMAT.md "Status page"; README golden-tested
    against `statusReadme()`). The app's "Last refresh" is
    `YYYY-MM-DD HH:MM` in the device's zone; the zone offset is taken on the
    loop task when the refresh starts, at a fixed 2025 date if the clock
    isn't set yet (so it can be an hour off across daylight saving). A
    cancelled run that read no feed leaves the old time.
  - The web server and Wi-Fi selection screens stop a running refresh on
    entry (`news_shelf::stopRefresh`, up to 12 s, as sleep does), showing
    "Stopping News refresh..." first. If the worker doesn't stop in time it
    is abandoned (it writes nothing more) and the loop task removes its
    refresh.lock when the token is ours (`news::releaseOwnLock`), so the
    plugin isn't locked out for 10 minutes; at sleep too.
  - Keeping spares the book the reader reopens (`APP_STATE.openEpubPath`)
    for that refresh, so a sleep refresh can't delete the article woken
    into; a later refresh removes it as usual. **Limit:** the path is a copy
    taken when the refresh starts (no string shared across tasks), so a book
    opened from the Library during a refresh isn't spared and may be deleted
    by keeping.
  - Launcher icons: `gen_icons.py` needs `rsvg-convert` and Pillow, which
    this WSL host lacks (no sudo). A shim works: `pip install --target
    <dir> pillow cairosvg` with `.venv`'s pip, and a `rsvg-convert` script
    on `PATH` that calls `cairosvg.svg2png(url=..., output_width=...,
    output_height=...)`; it reproduces the 12 older launcher icons byte for
    byte.

## Projects, tasks without notebooks, hub firmware update (to 2026-12-31)

Three OpenSpec changes, built on the PC by one Claude session (firmware and
hub) under the owner's standing approval of 2026-12-31: commit and push each
part after host tests and read-only reviews, without asking.

- **`openspec/changes/pim-projects/`**: Projects collect tasks, events,
  notes and contacts by "in project" links (link type 5); project items have
  role 16, no notebook, an optional start and target date. **D18
  (2026-12-31, owner):** one simple list, no tabs, adding by Link (New /
  Existing) like other apps, no status or priority. Tags 1280/1281/1284 are
  retired: dropped on read with their stamps, never written. Files are
  attached to notes only (role 32, link type 6, fields 1536 name / 1537
  size); their bytes live on the hub (`files/`, quarantine `files/stray/`,
  removed bytes in `files/deleted/`), never on the device in v1.
  - Device: groups 1-4 done (4.1-4.8; 4.7 = Tasks list filtered by project,
    D17). Project view = one list with section icons, counts and 1 px black
    dividers (LightGray dithers away on odd rows).
  - Hub: groups 5-6 done (store 5.1-5.2 ea3c8044; Projects screen Ctrl+6,
    Sync moved to Ctrl+7, Project dialog and project chips 6a841bc1; note
    attachments and target markers 82db921f; accessibility and the Tasks
    Project drop-down 3ba12285; review fixes 66b54a24).
  - 7.1-7.2 done 2026-12-31. Left: owner group 8 (emulator/device,
    regenerate the Projects icon with `gen_icons.py` before a PR, Windows
    drag-and-drop and Open of attachments).
- **`openspec/changes/tasks-without-notebooks/`**: tasks, projects and files
  are in no notebook (D1); a task may also be an event; note+task and
  task+contact are refused (TaskMixed). A one-time tidy
  (`lib/PimStore/src/PimTidy.cpp`, Kotlin `Store.tidyTasks`) splits mixed
  items into linked items at worked-out IDs (XOR order, so device and hub
  agree without talking) and clears tag 6 on tasks by rewriting only that
  field of the stored entry. Device: runs after open and after each
  sync/restore reload, before screens draw; update backup first when it
  splits; up to 3 tries a boot; background sync waits. Hub: at open (skipped
  after an unclean open), at the end of the device's direction in a sync
  session (so results go back in the same session), after a restore; backup
  first when it splits.
  - Done: groups 1-4 on the device (3: 5fa4982b, 4: 550580f4), hub 5-6
    (see SESSIONS). Left: emulator checks for 3.3, 4.1-4.3, 4.5, 4.6; owner
    3.5 (time the tidy on a real store, heap before/after) and 8.x; 7.1.
- **`openspec/changes/hub-firmware-update/`**: the hub's Update firmware page
  flashes the device over USB with esptool (bundled in the Windows
  installer). Every firmware env embeds `CROSSPDA-VERSION-V1`. "Reinstall
  everything" writes 0x0 boot and 0xe000 rest, skipping NVS 0x9000-0xDFFF,
  so keys survive. Built through 5.1 (3aa467f0). Left: owner 4.2 hardware
  check with `C:\Users\Ben\Documents\CrossPDA Hub Setup-firmware.exe`
  (never run it ourselves), including the download-mode buttons.
- Projects cost x4pro +43,524 B (6,282,610 -> 6,326,134 B, budget 50 KB);
  tasks-without-notebooks +8,356 B since.
- Sizes (x4pro, 2026-12-31): 6,334,490 B flash, RAM 117,068 B. Default
  X4/X3 env unchanged by all three changes (5,455,011 B, RAM 67,920 B).

## Next steps

1. `core-data-model` is done on the PC. Left: groups 1 and 8 and the
   on-device part of 2.3, which need the X4 Pro; then archive the change.
   - **Standing approval (2026-12-06):** for `core-data-model` only, the owner
     asked for tasks to be finished, committed and pushed without asking each
     time. The repo's agent guide (`CLAUDE.md`, inherited from CrossPoint) asks
     for human sign-off per change; this approval replaces that for step 1.
     Each task still gets its tests, builds and the four reviews. Hardware
     tasks stay unticked; small choices get a recorded default; anything that
     changes what the owner sees still stops for a question. Later steps go
     back to asking.
   - **Carry-overs from reviews, to do in the named task:**
     - 8.1: time `eventOccurrences()` for a 42-day range and 42 `eventsOn()`
       calls with 10,000 items and 200 series; check internal heap around
       `forEachItem`'s `std::function`.
     - Hub sync (step 3): convert `COUNT` and `UNTIL` with a time to and
       from the stored RRULE subset (recorded in the format doc).
     - Sync (step 3): links added on another copy to an item deleted here are
       hidden but kept forever; add an orphan sweep at open or compaction.
     - Before step 2: consider moving the link maps into a separate
       `LinkIndex` class, as `PimStore` keeps growing.
     - 8.1 (group 7 reviews): measure PSRAM free and largest block after
       open with 10,000 items and 4 MB of bodies, and during `backupNow()`
       and `restoreBackup()` (about 1.7 MB of buffers); time
       `rebuildTimeIndex()`, a save at 10,000 items (the time index moves
       up to ~0.5 MB per save), search (`searchRows()` with a one-letter query; it runs on the loop task and again on each Back, D34) with all bodies cached and with
       5,000 on the card, and `backupIfDue()` with a 5-10 MB log; heap
       after 100 searches.
     - Sync (step 3): a bulk import must rebuild the time index once at the
       end (as open does), not per item, or it is O(n²). Restoring copies a
       backup byte for byte, so the store takes the backup's copy ID; before
       the apps write backups, decide how a copy restoring another copy's
       backup gets its own ID (format doc, "Store copy ID"). Restored records
       keep their old versions, so a sync with a newer copy undoes a restore.
     - 6.x: a small side map (rule, excluded dates, last handled) for
       repeating items, so agenda queries don't read each rule from SD.
     - 7.2: the time index can use `ItemSummary::completedAt`.
     - 8.1: measure `open()` time and PSRAM per item at 1,000 and 10,000
       items; consider a summary-only decode at open and dropping the
       duplicate `id` in `ItemSummary` (16 B each) if memory is tight.
     - `pim::Entry`/`Field` use the default allocator, so each save makes
       small internal-RAM allocations; switch to `PsramAllocator` if
       fragmentation shows up.
   - **For step 2 (the firmware code that owns the store):** one `PimStore`
     on the main loop task only; log `OpenResult::compactMs` over serial; call
     `compactIfNeeded()` after saves when idle; supply translated default
     names for the four custom contact fields (`customLabel()` returns empty
     when unset); call `ensureDefaultNotebook(tr("Inbox"))` after `open()`;
     a month view calls `eventOccurrences()` once for its whole range, and
     Today uses `repeatingTasksDue()`; keep a contact's title equal to its display name (design D4);
     call `backupIfDue(localDate, localSeconds)` after `open()`; before an
     OTA install call `backupNow(..., BackupKind::BeforeUpdate)` (done in
     `PimService::backupBeforeUpdate()`) and stop the install if it fails
     (spec `firmware-updates`; task 7.4 tested only the store side); call
     `ensureDefaultNotebook()` again after `restoreBackup()`. Search,
     backup and restore can run for seconds (search reads bodies that are
     not cached from the card), so the owning task must not trip the
     watchdog: yield between steps or run them while showing progress.
2. `pim-apps-ui` (step 2, the apps), following `tasks.md` in order.
   - **Standing approval (2026-12-09):** groups 5 (5.1-5.3) and 6
     (6.1-6.4), each done, committed and pushed without asking (tests,
     builds and four reviews per task; stop only for a visible choice the
     specs don't settle). Ask before group 7.
3. When the device arrives: work through "Device checklist (X4 Pro, for the
   owner)" above.
3a. `news-reader`: groups 0-4.1 done and ticked (0.4 and 1.3 closed in the
   emulator 2026-12-24); left are the owner's device checks (checklist
   items 22-24) and 4.2-4.3, which wait for the battery measurement
   (5.1-5.2 are optional/later). Then archive the change.
3b. `hub-sync` (step 3, desktop app and sync): groups 2-10 and 4.6 done on
   the PC (2026-12-25; see "Device sync store" and "Hub desktop app", and
   each task's notes in `openspec/changes/hub-sync/tasks.md`). Left: 1.1 TLS
   spike and 3.2 CI run (Actions must be enabled on the fork); 11.1
   packaging built (18e533d7) and waiting for the owner's Windows install
   check; the device tests 11.2-11.3; later groups 12-14. Open owner question: an
   item that Restore from backup deletes after another copy edited it gets
   no conflict note on either side.
3c. `hub-desktop-redesign`: everything buildable is pushed (plan 9f1bee58;
   groups 1-10 to b53f5d04; 11.1 0329f97c, 11.2 1ea2afa5, 11.3 aaf3c55f,
   11.4 eda9e0cc, 2026-12-27). Left, all owner: 12.1 battery figures (they
   go into the Settings > Sync warnings; recheck Always live's "about a
   day"), 13.1 skin and screen review on Windows, 13.2 X4 Pro tests (device
   checklist sections E and F). Then archive the change.
3d. `pim-projects`, `tasks-without-notebooks`, `hub-firmware-update`: see
   "Projects, tasks without notebooks, hub firmware update". Next: the
   emulator checks agents may not run (owner) and
   tasks-without-notebooks 7.1, then the owner's device checks.
4. Release process built (2026-12-24, see "Releases"); not yet run. Left:
   the owner publishes the first release (`crosspda-v0.1.0`), checks the
   Actions run attaches the files, flashes one and tries Check for updates
   after a second release.

## Gotchas

- **Grey dividers vanish on e-ink:** LightGray is dithered, so a 1 px line on
  an odd row disappears. Use Black for thin lines.
- **Default-env growth of a few bytes** can be rodata alignment only. Before
  chasing it, build HEAD in a worktree and diff symbols and strings; the
  version text alone differs.
- **The tidy's notebook clear must never decode and re-encode:** the round
  trip drops odd fields (no tag 4, priority 1, retired or unknown tags) and
  stamps them, which can beat another copy's edits. Rewrite tag 6 of the
  stored entry only.
- **Hub tests log path:** run gradle from `hub/` with absolute log paths; a
  relative path that doesn't exist makes the redirect fail and the old XML
  results look like a pass.

- **Two Claude sessions on one repo (2026-12-28):** one owned `hub/`, the other
  the firmware. Commit only with explicit paths (`git commit -- <paths>`),
  never `git add -A`; `openspec/changes/private-encryption/` stays untracked.
  The hub's `:shared:jvmTest` uses the C++ e2e program in `build/test`, so
  firmware host tests ran in a separate tree, `build/pp-test`
  (`cmake -S test -B build/pp-test`), and never rebuilt `build/test`.
- **clang-format -g reflows whole files:** `PimRecordScreen.cpp/.h`,
  `ContactsListScreen.cpp` are not format-clean at HEAD and
  `PimLauncherIcons.h` is generated; format changed files by name instead.
- **Windows packaging cache:** if `%TEMP%\crosspda-hub-build` holds only
  `.verified` files, delete its jdk, wix and innosetup-6.7.4 folders and rerun
  `package-windows.ps1`; it unpacks again from the cached zips.

- **Automatic sync (2026-12-27):** device modes are stored in settings
  area 14 (this device only, never synced), set in Settings > Sync or by
  serial `CMD:PIMAUTOSYNC <0-3> [15|30|60]` (x4pro test-hook builds). The
  loop task holds a store gate (recursive FreeRTOS mutex, `PimStoreGate.h`)
  for each loop pass; a background sync takes it per store step, so never
  call a long blocking wait inside a loop pass, and never take the gate on
  the render task (order: gate, then RenderLock, then StorageLock).
  Foreground syncs (Sync now, Pair, Wait for computer) keep the older hold
  and skip the gate. Any screen that uses Wi-Fi or lends the card must
  call `pim_sync_job::radioTaken(true)` in `onEnter` and `(false)` in
  `onExit`. Background sync runs only for a pairing that has synced once.
  The desktop sends Go about 5 s after its own saved edits (never after
  merges). The emulator counts as plugged in and has no serial input, so
  test modes there through Settings > Sync. The wait-cycle hook is named
  `reach()`, not `connect()`: the emulator `#define`s `connect`. Sizes:
  x4pro 6,280,902 B (about 76 KB under the 97% limit), default 5,454,925 B.
- **Wait for computer (2026-12-26):** while the device waits, its Sync
  screen stays in front and other apps are blocked; the store is held only
  during each session (the Sync screen grants it when no popup is open, then
  reloads `PimService`). Background sync (group 11) runs behind other
  screens through the store gate instead; moving Wait for computer onto the
  gate too is a recorded follow-up (design D15). The hub sends Go one device at a time, holds it while
  any session runs, and drops a waiting device that doesn't send Hello
  within 30 s of Go. Sizes after group 10: x4pro 6,266,762 B (about 90 KB
  under the 97% limit at the time), default 5,454,925 B (unchanged).
- **Desktop UI tests and the first draw:** a value published during the
  window's first composition used to be lost; `Republish.kt` /
  `windowShown()` republishes every value once after the first frame. New
  screens must publish through it.

- **Testing sync on the PC with the emulator** (2026-12-25): the emulator
  builder (`crosspoint-builder-test/emulator-freeink/cmake/sync.cmake`, the
  owner's tool, not in this repo) compiles the real `PimSyncJob.cpp` with
  `CROSSPDA_EMULATOR_SYNC=1` on Winsock, wolfSSL 5.7.2 and mbedTLS 3.6.6
  (both pinned by SHA-256); Wi-Fi counts as joined. UDP discovery doesn't
  cross WSL's NAT, so pair with Enter address... `127.0.0.1` while
  `hub/run-desktop.sh` runs in WSL; later syncs use the remembered address.
  `./gradlew :shared:headlessHub -PhubDir=<dir>` (hub test source set) is a
  windowless hub that confirms every pairing code by itself, for scripted
  checks only.
- **Bouncy Castle and RFC 5746** (2026-12-25): the device's wolfSSL sends no
  `renegotiation_info`, which Bouncy Castle refuses by default
  (handshake_failure 40). `HubTlsServer.notifySecureRenegotiation` accepts it;
  `WolfsslHelloTest` replays the device's real ClientHello.

- **Device restore runs on the loop task** (hub-sync 7.3, 2026-12-25):
  `RestoreScreen::restore()` calls `PimStore::restoreBackup()` directly with
  only "Restoring..." on screen; the task watchdog and input wait meanwhile.
  It logs `Restore <name> (<mode>): status <n> in <ms> ms`. Measure that on
  the X4 Pro with a large store before moving it to a worker.
- **The sync hold lasts until `pim_sync_job::finish()`** (2026-12-25): the
  worker leaves `PimService::holdForSync` set; `finish()` reloads PimService
  and then releases it. Every path that ends a job must call `finish()` (the
  Sync screen's result, its `onEnterScreen` when a job is Done, and
  `enterDeepSleep` after `stop()` returns true). While held, the alarm check,
  learned-word saves, pending backups and `CMD:PIMSAMPLE` skip the store;
  `nextWake` asks for a 60 s recheck wake instead of reading it (the edge
  when `stop()` times out: the worker may still be writing, deep sleep ends
  it, and the recheck works the alarms out again).

- **Copy-ID ties compare as bytes:** `Log::indexEntry` now breaks equal
  versions by origin as unsigned bytes in stored order (`originAbove()` in
  `PimIds.h`, record format rule), not as a little-endian number. It only
  matters once entries from two copies meet (sync).
- **Fixture logs:** `FixtureTest` writes a new log fixture's files on the first
  run when they are missing (`stamps`); the older logs stay as written before
  stamps, so don't regenerate them all unless the format changed.

- **News keeping may delete a book opened during a refresh** (2026-12-24):
  a refresh spares only the book that was open when it started (a copy of
  `APP_STATE.openEpubPath` taken on the loop task; sharing the live string
  with the worker would be a data race). A News article opened from the
  Library while a refresh runs can lose its file to keeping. The News app
  itself won't open articles during a refresh.
- **Share from a book opens the note at the shared quote** (2026-12-24): the
  editor's text area is only ~3 rows with the keyboard up, so
  `StyledTextArea::showFrom()` holds the quote at the top (set from
  `ShareScreen::editNote` via `lastHighlightStart()`) until the first edit,
  caret move or selection; the caret, after the entry, starts off screen.

- **Record format contract: `docs/pim-record-format.md`.** Tag numbers are never
  reused; change the doc before the code. Largest entry 1 MiB.
- **Sanitizer build for the store tests** (catches memory bugs the normal
  run passes by luck; it found none after a use-after-free fix in group 6):
  `cmake -S test -B build/test-asan -DCMAKE_BUILD_TYPE=Debug
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"`, then build and run
  `PimStoreTest` and `PimRecurrenceTest` from `build/test-asan/`.
- **Edit items via `PimStore::getItem()`.** The store keeps only an
  `ItemSummary` per item in memory; `saveItem()` writes every field, so an item
  built by hand would wipe the fields it leaves empty.
- **Small allocations land in internal RAM, not PSRAM.** On the X4 Pro, `malloc`
  of under 4 KB goes to internal DRAM (`SPIRAM_MALLOC_ALWAYSINTERNAL=4096`), and
  the firmware has no exceptions, so a failed `std::vector` allocation aborts.
  Store code that touches many records uses the no-copy `pim::checkEntry` /
  `pim::FieldReader` over a PSRAM buffer, not `pim::Entry`.
- **Store files: never rename, and deletes aren't safe either.** On the SD card
  (SdFat, FAT32) a power cut mid-rename leaves two names on one data chain, and
  a torn delete leaves a name pointing at freed space. So `pim::FileSystem` has
  no rename, compaction writes numbered `records-<N>.log` generations, numbers
  are never reused, and deletes run at open (design D2/D10). exFAT cards (over
  32 GB) take a different SdFat path, still to be checked on hardware.
- **Renamed twice on 2026-12-06: InkPIM -> CrossPalm -> CrossPDA** (folder,
  GitHub repo, branch). GitHub redirects the old repo URLs. SESSIONS.md entries
  from before each rename keep the old name, by design.
- **Over-the-air updates are off unless the build sets `CROSSPDA_RELEASES_URL`**
  (task 2.3, `src/network/OtaUpdater.cpp`). With no value, Settings -> Check for
  Updates says "Updates are not available for this build" and never turns on
  Wi-Fi. Builds made before task 2.3 still point at stock CrossPoint: don't
  accept an update on those. To enable, set it in `platformio.local.ini` or
  `build_flags` as a **quoted C string** pointing at the GitHub **API** JSON
  endpoint (not the releases web page):
  `-DCROSSPDA_RELEASES_URL=\"https://api.github.com/repos/zeroesandonesdev/CrossPDA/releases/latest\"`.
  Since 2026-12-24 only `x4pro-gh_release` and `x4pro-gh_release_rc` set it.
  Tags and versions are read by `lib/JsonParser/ReleaseVersion.h`: a
  `crosspda-vX.Y.Z` tag is compared by its X.Y.Z with `CROSSPOINT_VERSION`
  (`${crosspda.release_version}` in those envs; a version or tag without three
  numbers is never newer) and downloads `crosspda-X.Y.Z-x4pro.bin`; other tags
  keep the inherited `crosspoint-<tag>-<board>.bin`.
- **Deferred from task 2.3's reviews:** README.md still describes stock
  CrossPoint's GitHub-release updates (inherited text, for a later README
  pass); `OtaUpdateActivity::skipLoopDelay()` returns true in every state, so
  the result screens spin the main loop without idle delays until Back or
  auto-sleep (inherited behaviour, small power cost).
- **Flashing `firmware.factory.bin` wipes the NVS area** (0x9000-0xE000 is all
  0xFF in that image; checked 2026-12-06). That regenerates CrossPoint's device
  secret (`lib/DeviceSecret`), so DRM book passphrases may be needed again. To
  update a device, use `pio run -e x4pro -t upload` or `firmware.bin` at
  0x10000. The SD card (all CrossPDA data and settings, CrossPoint's
  `/.crosspoint/` settings and Wi-Fi) is never touched by flashing.
- **CrossPDA settings go in the store (`/CrossPDA/`)**, never in NVS or
  `/.crosspoint/`, which CrossPoint documents as safe to delete.
- **`gh` defaults to the `upstream` remote** (CrossPoint) in this clone. Always
  pass `--repo zeroesandonesdev/CrossPDA` to `gh` commands that change a repo.
- **`grep` here is ugrep**, which prints paths without a leading `./`.

- **Flash space is the tight resource, not RAM.** `partitions.csv` gives each of
  the two OTA app slots (`app0`, `app1`) 0x640000 = 6.4 MB, and stock CrossPoint
  already fills 81.8%, leaving ~1.2 MB. If the PIM outgrows that, options are:
  drop unused CrossPoint features (OPDS, LCP DRM, extra fonts or languages),
  shrink the 3.4 MB `spiffs` partition, or give up OTA (one big app slot).

- Don't build under `/mnt/c/...`; WSL builds there are very slow.
- First build downloads the whole ESP32 toolchain (several hundred MB).
- Flashing replaces the device firmware. CrossPoint can be reflashed from
  crosspointreader.com if needed.
