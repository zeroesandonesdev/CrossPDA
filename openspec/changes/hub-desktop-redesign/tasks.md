# Tasks: hub-desktop-redesign

Starts after `hub-sync` milestone 1 (11.1-11.3) is done. Every desktop task
keeps the hub-sync editing, conflict, privacy, backup and sync tests passing
(`PIM_SYNC_E2E_REQUIRED=1 ./gradlew --no-daemon :shared:jvmTest
:desktop:check`). Every firmware task measures and reports `x4pro` and
default-env flash and RAM, and runs the C++ tests (`ctest --test-dir
build/test`).

## 1. Skin and component foundation (design D4, D5, D16)

- [x] 1.1 Packages `ui/skin`, `ui/components`, `ui/panels`, `ui/layouts`; a `Skin` (colour roles for light and dark, fonts, text sizes, spacing, corners, row height, icon set) provided through composition; move `LocalPalette` users onto it; a source test that fails on colour or text-size literals outside `ui/skin` and `ui/components`; verify the test fails on a planted literal and the existing desktop tests pass unchanged
  - As built (2026-12-26): `hub/desktop/.../ui/skin` (`Skin`: colour and text roles, metrics, `LocalSkin`, `HubTheme`), `ui/components`, `ui/layouts`, `ui/panels`; every screen moved off `LocalPalette`; `SourceRulesTest` (comment-stripping lexer) fails on colour and text-size literals outside skin and components, proven with a planted literal. Spacing `dp` in the old screens stays until groups 3-8 rebuild them.
- [x] 1.2 Built-in skins Light, Dark and System, styled after the approved mock-up; CrossPDA's own SVG icons for every icon (apps, toolbar, kinds); verify screenshot tests of a sample screen in Light and Dark, and that System follows the OS setting
  - As built: Light, Dark and System from the mock-up's colours; 18 original line icons (`Icons.kt`). The screenshot test renders a sample screen in Light and Dark and checks pixel colours instead of stored PNGs (font rendering differs between machines).
- [x] 1.3 User skin files: `<skins>/<name>/skin.json` (base, overrides only, icon and font files beside it), per-key fallback, unreadable file falls back with a status-bar notice, Options > Skin lists built-in and found skins; the format and a sample skin in `hub/README.md`; verify unit tests (partial override, bad value, broken JSON, missing icon file) and the hub-app scenarios "User skin changes colours" and "Broken skin file"
  - As built: `SkinFile.kt`, `SkinStore.kt`, `SvgIcons.kt`, `Options.kt` (single writer of `options.json`, keeps every key, refuses to overwrite a broken file). Icons override by file name; each SVG is checked (no DOCTYPE, `<style>`, scripts, images, filters, external links or non-local `url()`, element / depth / `<use>` limits, size and a 0.5 s draw limit) and drawn once into a bitmap on the skin worker. Links and junctions out of a skin folder are refused. A `skin-starting` marker, written before a user skin loads and cleared only by a frame drawn with that skin, makes the next start use the built-in skin if one crashed. The Options > Skin list moves to 2.2 (controller API ready). Format and sample in `hub/README.md`.
- [x] 1.4 Shared components: table (selection, multi-select, header sort with arrow, right-click menu, type to jump), timeline row, small month, tabs, edit window shell (OK, Cancel, Save or Discard on close), alphabet strip (letters, #, greyed letters, groups when short), details pane shell; verify headless UI tests for each component
  - As built: Table (Ctrl/Shift selection pruned to shown rows, double-click and Enter, right-click menu, header sort, type to jump with repeated letters cycling, Home/End/Page keys), timeline row, small month, tabs, alphabet strip, details pane, edit window (an overlay in the main window, not an OS window, so it is testable headless and keeps the app's focus and click blocking). Also fixed a first-draw race in the existing app (`Republish.kt`, `windowShown()`): a read, error or sync state published while the window was first composed could stay unshown; this was the cause of the intermittent `EditingTest` failures.

## 2. Frame (design D1, D3, D11)

- [x] 2.1 Icon bar (Agenda, Calendar, Contacts, Tasks, Notes, Sync with badge), menus, toolbar (Sync now greyed with hint when none waits), status bar (state, selection details, position, sync state, date), layouts in one place per screen; current screens hosted in the new frame until replaced; verify UI tests that every menu item and toolbar button reaches its action, and the hub-app scenarios "Switching apps" and "Sync badge"
  - As built (2026-12-26): `ui/components/Frame.kt`, `ui/layouts/Screens.kt` (every screen's panels in one place), `HubApp` as the frame. Menu items for later groups are shown disabled with their reason (Week/Year, Find, Sync now until group 9). The old Calendar/Contacts/Tasks/Notes screens are hosted in the frame until groups 4-7 replace them.
- [x] 2.2 Options window (General: Start in, Skin, details panes; Agenda: reach, categories; Sync: Sync automatically) stored in `options.json`; start screen honoured; keyboard shortcuts (Ctrl+1-6, Ctrl+N, Enter, Ctrl+E, Delete, Ctrl+F, Ctrl+T, Alt+Left/Right, Ctrl+D, F9); verify UI tests for each shortcut and the scenarios "Default start" and "Chosen start screen" (includes the Skin list moved from 1.3)
  - As built: `AppOptions.kt` (Start in, Skin, details panes, Agenda reach and categories, Sync automatically) through the single `options.json` writer; Start in leaves out Sync and defaults to Agenda. Frame keys don't act while a text box has focus except Ctrl+1-6, Ctrl+N, Ctrl+T, Ctrl+F and F9; Delete, Enter, Ctrl+E and Ctrl+C act on the current selection. The details-pane setting is stored now and read by the panes of groups 5-6. The midnight date timer has no automated test.

## 3. Agenda (design D2, D3)

- [x] 3.1 Agenda day builder from the store (events, birthdays and anniversaries, timed tasks, today's undated tasks at now, notes and contacts at create or edit time, private filtering, reach and category settings), matching the device's `PimAgenda` ordering; verify Kotlin tests mirroring the device's agenda tests for the shared entry kinds
  - As built: `AgendaData.kt`, a port of `PimAgenda` for the shared kinds (order at one minute, undated tasks by priority then title, category = first tag by name, repeats = any non-empty rule as `kRepeats`); Kotlin mirrors of the device tests, `DayBoundsInTheDevicesZone` and `CaseDuplicateCategoriesAreOne` included. Days are built lazily on the model worker (today ±2, then the days in view, capped by the reach).
- [x] 3.2 Agenda panel: scrolling timeline opening on now, date lines, muted past, [<] / Now / [>], selection, double-click opens, checkbox ticks off; verify UI tests and the scenarios "Now in view", "Moving a day", "Private entry hidden", "Selecting without opening" and "Ticking off from the Agenda"
  - As built: `ui/panels/AgendaPanel.kt`, pinned day headings, now line moved by a one-minute timer while shown, focus on open so arrow keys work. Ticking a repeating task ticks the missed date, otherwise the next, as the device's `tickTask`; Delete refuses repeating events and tasks and birthday lines; opening goes to the item's current screen until the edit windows of groups 4-6.

## 4. Calendar (design D6, D10)

- [x] 4.1 Day view: Go to..., Today, previous and next, all-day row and hour grid with event boxes, two small months with item days marked, Tasks | Contacts side list with category filter and Look up, New event and Edit event, Events / Tasks switch; verify UI tests and the scenario "Picking a day"
  - As built (2026-12-26): `ui/panels/CalendarPanel.kt`, `CalendarSidePanel.kt`, `CalendarSide.kt`; Day is the default view; the old left column left the Calendar (its actions are in the menus). Tasks mode lists tasks untimed (the record format gives tasks no time; items that are both an event and a task stay in that list). Look up text is kept in the model.
- [x] 4.2 Week, Month and Year views with click to pick and double-click to open in Day; verify UI tests and the scenario "Year view"
  - As built: Week (7-day hour grid), Month (titles, "+N more"), Year (12 small months, desktop-only). A refresh on 4,950 items plus 50 daily repeats measured about 30 ms in Year view and 5-10 ms in Day after warm-up.
- [x] 4.3 Event edit window (fields as D10, repeat with Only this date / All dates, per-field baselines through the existing save calls); verify the existing event editing and repeat tests through the window, and "Cancel keeps the item unchanged" for an event
  - As built: `ui/panels/EventWindow.kt`, `EventEdit.kt`. OK is one edit under the store lock: checks first (deleted event or date, stale series date) write nothing and keep the window open with the reason; a later refusal stops the rest and the error stays. A typed start date keeps the length until the end date is typed; the end date is editable (multi-day events, which the device shows and keeps); time zone shown only. Links are part of the draft (D10): saved on OK, dropped on Cancel, a link change greys out Only this date; removing what a sync already removed counts as done. Opening a linked item with changes asks Save / Discard / Keep editing. Cancel and close are disabled while a save waits for a sync. New linked items are made from the item screens, not from inside the window. The old Tasks/Notes editor shows "Edit event..." instead of event fields.

## 5. Tasks (design D7, D10)

- [x] 5.1 Tasks table panel: columns, subtasks indented and collapsible, Category and Show filters, Sort by and header sort, right-click menu with multi-select, done checkbox; verify UI tests and the scenario "Changing the category of several tasks"
  - As built (2026-12-26): `TasksData.kt` (rows, Show filters, notebook root and sort as the device's `taskRows`), `ui/panels/TasksPanel.kt`. Several-row Mark done ticks each row's own date and skips rows the device can't tick; Change category follows the device (the item keeps only the new tag; subtasks follow, hidden private ones included); several-row actions skip hidden private items. Delete trashes whole tasks, repeating ones included, like the hub's Delete; Paste makes one task per line. Manual order is creation order (the record format has no task order).
- [x] 5.2 Task details pane (on by default, Hide details, View > Details pane, remembered) and the task edit window; verify UI tests and the scenario "Hiding the details pane", and the existing task editing tests through the window
  - As built: `DetailsPanes.kt`, `ui/panels/TaskWindow.kt`, shared window machinery in `ui/panels/WindowParts.kt`. Notebook field and Remove from parent are part of the draft; Link, New note/task/event in the Links tab (asks first if anything is typed). New task and subtask open a draft window: nothing is written until OK. The Private / PIN / Backup left column stays on Tasks and Contacts until group 8.

## 6. Contacts (design D8, D10)

- [x] 6.1 Contacts table with header sort both ways, Look up, category filter, alphabet strip and type to jump, details pane; verify UI tests and the scenarios "Jumping with the alphabet strip" and "Strip while sorted by category"
  - As built: `ContactsData.kt`, `ui/panels/ContactsPanel.kt`; Copy gives "name - primary" per contact.
- [x] 6.2 Contact edit window (Name, Contact info with primary radio moving the row to the top, Address / Dates / Custom / Note tabs, Category, Tags, Private, Links, OK / Cancel / New / Delete); verify UI tests and the scenarios "Making a phone primary", "Cancel keeps the item unchanged" and "A sync changes the contact while its window is open"
  - As built: `ui/panels/ContactWindow.kt`. Phones and emails are matched label and text first, then text, place first (as the device's `sameEntry`), so a duplicate number is changed only in its own row; a sync change to the same entry keeps both with a notice. New contact opens a draft window. A window whose item becomes hidden-private closes without saving (also for events). New events are still created at once (their occurrence handling would need its own draft path).

## 7. Notes (design D9)

- [x] 7.1 Notebook tree (All notes, nested notebooks, expand and collapse, right-click New / New inside / Rename / Move / Delete, drag notes onto a notebook) and the note list (header sort, Look up in the selected notebook, custom order); verify UI tests, and that moves and renames sync to the device in the end-to-end test
  - As built (2026-12-26): `NotesData.kt`, `NotesScreen.kt`, `ui/panels/NotebookTreePanel.kt`, `NoteListPanel.kt`, `ui/components/Drag.kt`. All notes lists notes in tree order (each notebook's own order), so Move up/down and drag reorder work there too. Delete follows the device (only an empty, non-default notebook; hidden private notes count). Collapse state in `options.json`. `PimSyncE2eTest.desktopNotebookAndNoteMovesReachTheDevice` checks a rename, a notebook move, a note move and a reorder reach the C++ device. Private / PIN / Backup rows stay at the foot of the tree until group 8; New note is still written at once.
- [x] 7.2 Note pane with View | Edit (opens in Edit; Ctrl+E), the Markdown renderer for the device's Markdown (bold, italic, headings, lists, checkboxes, links, attachment links; unknown Markdown as text), checkboxes ticked in View saved through the per-field save; verify renderer unit tests over the shared note fixtures, the scenarios "Rendered view", "Ticking a checkbox in View" and "Opens in Edit", and that the hub-sync 9.2 editor tests still pass
  - As built: `ui/components/NoteMarkdown.kt` (line-for-line port of `PimMarkdown.cpp`), `MarkdownView.kt`, `LinkOpener.kt`. Shared fixture `test/pim_fixtures/markdown/cases.json` (49 cases with checkbox byte offsets) is checked by C++ `PimMarkdown.SharedFixtures` and Kotlin `NoteMarkdownTest`. View is part of the note editor's draft; a ticked checkbox changes one character and saves at once through the per-field body save (conflict note if a sync changed the body). Attachments and images show their name only (the files are on the device card); web links (http, https, mailto) open in the browser off the UI thread, which the device doesn't do.

## 8. Sync page and sync log (design D12)

- [ ] 8.1 Sync page on the new frame: devices with state, last result, Sync now each, Remove, Pair a device, progress, Backup and Restore section; verify UI tests and that the hub-sync 9.6 and 10.1 tests still pass
- [ ] 8.2 Sync log (`sync-log.json`, last 100, how started, sent, received, conflicts, plain-words error, conflict note IDs recorded when the merge makes them); verify unit tests and the scenarios "Log entry after a sync" and "Log keeps 100 entries"

## 9. Wait and Go: protocol and hub (design D13)

- [ ] 9.1 `docs/pim-sync-protocol.md`: Wait `0x09`, Go `0x0A`, the waiting flow, device Hello while waiting, Go after Hello ignored, timeouts, Abort 8 from an old hub; Kotlin and C++ codecs; shared fixtures for the new frames; verify both codec tests read the shared fixtures
- [ ] 9.2 Hub waiting state per pairing (no lock, replaced by a newer Wait, Keepalive every 10 s, closed after 30 s), events for waiting started and ended, Sync now sending Go (several devices in turn), toolbar and status bar; verify Kotlin tests (waiting holds no lock and queues no edit, another device syncs meanwhile, Go then Hello runs a normal session, replacement, timeouts) and the hub-app scenarios "Desktop-started sync" and "No device waiting" with the fake device

## 10. Device: Wait for computer (design D13)

- [ ] 10.1 Sync screen Wait for computer: the waiting loop in the sync job (Wait, Keepalive, Go, Hello, wait again, Abort 7 on Back / Cancel / sleep, "Desktop not reachable" with 30 s retry, "Update the desktop app" on Abort 8), screen redrawn only on state changes, strings translated, under `CROSSPDA_PIM`; verify C++ tests, a C++ device against the Kotlin hub end-to-end test of wait, two Go-started syncs and Abort 7, the emulator with the hub in WSL at `127.0.0.1`, and the pim-sync scenarios "Several syncs from the desktop", "Leaving waiting", "Waiting is not a sync" and "Desktop app too old"; report flash

## 11. Automatic sync (design D14, D15)

- [ ] 11.1 Spike: a store lock shared by the loop task and the sync worker (every loop-task store call site, per-step locking in the session), measuring the longest wait on the card for a 64 KB batch and a 1 MiB entry; stop and report to the owner if a step blocks the screen noticeably; verify C++ tests with a concurrent reader during a session and the measured times in the report
- [ ] 11.2 Background sync on the device: live connection (background Wait), Hello a few seconds after the last device edit, interval syncs on battery, a sync after waking, USB plug and unplug from `HalGPIO`, no deep sleep on the sleep timer while plugged in with a live mode, pauses for an open book and for News or weather refreshes, heap guard after the handshake; edits during a background sync allowed; verify C++ tests of the mode logic and triggers, the emulator end-to-end with the WSL hub, and the pim-sync scenarios "Live while plugged in", "Unplugged", "Interval on battery", "Reading pauses the connection", "Editing during a background sync" and "Manual sync still blocks"; report flash, RAM and internal heap while live
- [ ] 11.3 Settings > Sync > Automatic sync with the four options, the interval choice, a warning with OK / Cancel for each option other than Off, the mode shown on the Sync screen, strings translated; verify C++ tests and the emulator for the scenario "Warning before Always live"; report flash
- [ ] 11.4 Desktop Sync automatically: Go to every live device about 5 s after the last saved change, on by default, off in Options; status bar and sync log show automatic syncs; verify Kotlin tests with the fake device (debounce, several devices, off) and the hub-app scenario "Edit reaches a live device"

## 12. Battery figures (owner, X4 Pro)

- [ ] 12.1 **(device, owner)** Measure battery use on the X4 Pro for Plugged in and on battery at 15, 30 and 60 minutes and for Always live over a day of normal use; put the measured figure in the warning text; verify the measurements are recorded in HANDOVER and the warning shows them

## 13. Owner checks

- [ ] 13.1 **(owner)** Review the built-in skins and screens against the mock-up on Windows (MSI) and decide the defaults marked "owner to review" in the design; verify the decisions are recorded in the design and SESSIONS
- [ ] 13.2 **(device, owner)** On Windows with the X4 Pro: Wait for computer and Sync now, each automatic sync mode including plug and unplug, editing during a background sync, reading with a live connection, and the sync log; record results in HANDOVER and SESSIONS

## Workflow follow-up

- Archive after `hub-sync` is archived (its `hub-app` and `pim-sync` specs are the base these deltas add to).
