# Tasks: pim-apps-ui

Groups follow the build order in design D24: each one after the first adds a
usable piece. Logic goes in `lib/PimUi/` with PC tests (D2); screens go in
`src/activities/pim/` behind `CROSSPDA_PIM`. "Emulator check" means a check in
the Windows emulator (`HANDOVER.md`, Emulator), which builds from the pushed
`crosspda` branch; the owner runs it. Tasks marked **(device)** need the X4 Pro
or a `core-data-model` hardware check.

## 1. Foundation: store service, settings, frame and navigation

- [x] 1.1 Create `lib/PimUi/` (host-safe, no Arduino) with a `test/pim_ui/` GoogleTest target, and add it to the `[crosspda]` env; verify `ctest -R PimUiTest` runs and `pio run -e x4pro` builds
- [x] 1.2 Add the flash budget check (D21): a build step that reads PlatformIO's size report and fails above 95% of the app slot; verify it passes on the current build and fails when the limit is set below the current size
- [x] 1.3 Add a device `PimService` in `src/activities/pim/` that owns the one `PimStore` (SD file system, clock, random), opens it at boot, calls `ensureDefaultNotebook(tr(STR_PIM_INBOX))` and `backupIfDue()` from the local clock, and logs open and compaction times over serial; verify in the emulator that `/CrossPDA/records-1.log` and a backup appear on first boot, and that serial shows the open time
- [x] 1.4 Make the OTA updater (and the SD-card updater) write a store backup before installing and stop with a message if it fails (spec `firmware-updates` in `core-data-model`); verify by code review and an emulator check that the update path calls `backupNow()` first (OTA itself isn't emulated)
- [x] 1.5 Add `PimSettings` (D13): one settings record per area, read at boot and written on change, with the defaults from the specs (Medium density, refresh on app switch, 24-hour, Monday, day-month-year, Home = Today); verify PC tests for encode, decode, defaults and unknown fields kept
- [x] 1.6 Add date and time formatting in `lib/PimUi` that follows the settings (24/12-hour, first weekday, date order; "Sat 6 Dec", "14:32"); verify PC tests for every combination in `pim-appearance` "Date and time formats"
- [x] 1.7 Build `PimScreen` (D1) on `UiAppHost`: 32 px status strip, 56 px title row (title tab, notebook picker slot), 584 px content, 64 px action bar (up to four actions, 48 px minimum touch areas), 64 px app strip; verify the `pim-appearance` frame scenarios in the emulator with a test screen
- [x] 1.8 Draw the status strip (D8): date, time, battery icon and percentage (setting to hide the percentage), and marks from a small status registry; redraw on every screen change and each minute while awake, pushing only the strip band through `displayWindow` with the fast-refresh fallback flag (D7); verify in the emulator that the minute changes without a full refresh, and with the flag set
- [x] 1.9 Add the refresh policy (D7): fast refresh for changes, cleaning refresh by the ghosting setting (on app switch, every N changes, only when asked); verify the `pim-appearance` "Ghosting refresh" scenario in the emulator
- [x] 1.10 Shrink the control-centre tap band on PIM screens to the 32 px strip (D6): `ActivityManager` asks the top activity for its band height, default 44; verify in the emulator that the strip opens the control centre and the title row doesn't, and that CrossPoint screens are unchanged
- [x] 1.11 Add screen history (D4): the app strip replaces history with Home then the app, links push, Back pops, a 16-screen cap, entries keep an item ID and scroll anchor; verify PC tests of the history rules in `lib/PimUi`
- [x] 1.12 Add the button action layer (D5) in `lib/PimUi` (tap and hold of Home, Left and Right to the `pim-navigation` action list, with the defaults) and wire it on `MappedInputManager` for PIM screens only; verify PC tests for the table and defaults, and in the emulator that Home tap/hold and Left/Right reach the actions while the reader's remapping is unchanged
- [x] 1.13 Wire `ScreenHistory` into `PimService` (PIM screens move with `replaceActivity`, Back pops the history). Add the home hook (D3) in `ActivityManager::goHome()` and a Launcher screen listing every app, with CrossPoint's home as Books; Continue reading and Library actions; verify in the emulator that every path home reaches the chosen home screen, and the `pim-home` launcher and `pim-navigation` book-action scenarios
- [x] 1.14 Build the notebook picker (All, recent, pinned, then the tree one level at a time; choosing a parent includes its subtree) and new-item notebook choice (current, or the default notebook under All); verify the `pim-navigation` picker scenarios in the emulator and PC tests for the recent and pinned lists
- [x] 1.15 (The Launcher's Settings tile opens CrossPoint's settings until then: point it at these.) Add the "Settings > CrossPDA" screens for the settings so far (home, density, refresh, formats, buttons; 12/24-hour time stays in CrossPoint's clock settings); add every new string through the translation workflow; verify in the emulator that changes persist across a restart
- [x] 1.16 List CrossPoint files edited by this change in `HANDOVER.md` (merge-conflict watch list), with what each hook does; verify the list matches `git diff develop --stat` for files outside `src/activities/pim/` and `lib/Pim*`

## 2. Notes

- [x] 2.1 Write the Markdown run parser (D10) in `lib/PimUi`: bold, italic, `<u>` underline, headings, bulleted and numbered lists, checkboxes, attachment placeholders, each run with its source range; verify PC tests for every construct, nesting, unclosed markers and plain text
- [x] 2.2 Build `PimListScreen` (D1 list protocol: selection, viewport, rows by density) and the Notes list in Memo style (manual order, move up/down, link marks); verify the `pim-item-screens` Notes list scenarios in the emulator at all three densities
- [x] 2.3 Build the note view: formatted body (Noto Sans styles, underline line), source header for shared notes, paging with Left/Right, ticking a checkbox saves a new version; verify the `pim-text-entry` "lightly formatted" and checkbox scenarios in the emulator, and PC tests for the checkbox rewrite
- [x] 2.4 Add plain-text editing for notes (title and body; body changes are added lines, or the whole of a short one-line body) with the existing keyboard until group 7 replaces it, and Quick note (`pim-navigation`); verify in the emulator that a quick note lands in the default notebook
- [x] 2.5 Add delete with confirmation naming the effect, and the Trash screen (restore, delete, empty); verify the `pim-item-screens` delete and Trash scenarios in the emulator

## 3. Tasks

- [x] 3.1 Build the Tasks list: priority, due date, subtask progress, a tick area across the left of the row, two levels of subtasks, repeating tasks with latest missed and next (`repeatingTasksDue()`); verify the `pim-item-screens` Tasks scenarios in the emulator
- [x] 3.2 Build the task view and editing (title, due date, priority, done, repeat rule with a simple rule picker); verify in the emulator that a repeating task's complete and skip move it to the next date
- [x] 3.3 Add Back as the first action of every PIM screen's action bar (D28), greyed when the history has nothing behind; move the other actions along; verify the `pim-navigation` "Back on every screen" scenarios in the emulator on lists, views, Trash, Settings and the Launcher
- [x] 3.4 Change the record bar to Back / New / Delete / Details (Delete with its confirmation, Link moved into Details); edit a note's title and body by tapping them, with faint ruled lines under the body; edit a task's title by tapping it; New on a task opened from Tasks makes a subtask; verify the `pim-item-screens` "Record action bar" and "Notes are edited where they are shown" scenarios in the emulator
- [x] 3.5 Build the plain-text note editor, the first part of `PimEditorActivity` (D11), brought forward from 7.2 at the owner's request: the note text on ruled lines at the top, edited in place with a cursor placed by tapping, the keyboard under it with an Enter key, word wrap and scrolling to the cursor; tapping a note's body opens it; take the 3.4 line-break mode back out of CrossPoint's keyboard; verify PC tests for wrapping and cursor placement and the "Notes are edited where they are shown" scenario in the emulator
- [x] 3.6 Extend the task view's Details popup into the Details menu (Title, Due date, Priority, Repeat, Add note new or existing; Category waits for 3.7 and Link for 6.1, design D27); list linked items on note and task views, each opening with one tap and Back returning; verify "Attaching an existing note" and "Linked items are on the view" in the emulator
- [x] 3.7 Add task categories as store tags (one per task) with Details, Category (existing, New category..., No category) and the Tasks title-bar filter (All, each category, No category) showing every notebook; new tasks get the shown category; verify PC tests for the filter and the "Task categories" scenarios in the emulator

## 4. Calendar

- [x] 4.1 Add the `CalendarView` interface, registry and `CalendarDataSource` (D22) in `lib/PimUi`: one build of each day's entries for the range (occurrences, birthdays and anniversaries, due and floating tasks); verify PC tests for the data source and registry stepping
- [x] 4.2 Add the Day view layout (hours setting, untimed and multi-day rows); verify PC layout tests (the Day view emulator scenarios move to 4.5, since nothing draws the view before the Calendar screen)
- [x] 4.3 Add the Week grid and Week boxes layouts, with landscape; verify PC layout tests (the emulator scenarios move to 4.5 with the Day view ones, since nothing draws the views before the Calendar screen)
- [x] 4.4 Add the Month view layout, with landscape; verify PC layout tests (the emulator scenarios move to 4.5 with the Day and week ones)
- [x] 4.5 Build the Calendar screen: view row from the registry with Today first, action bar (Back / New / Go to / Show...), Left/Right by the view's step, Jump to today, Go to, paging and tap routing; verify the `pim-item-screens` Calendar view-row and action-bar scenarios and the Day view scenarios (Weekday strip, Multi-day event, Floating task at the top, Early event, Birthday in the day view), the week scenarios (Week number, Busy Saturday, Tapping a box; each in portrait and landscape) and the Month scenarios (One tap to month, Landscape month) in the emulator (landscape checked by forcing it in the emulator, as the organiser is portrait-only; opening a birthday's contact waits for group 5)
- [x] 4.6 Add Show... to the Calendar: Day view hours, Month titles or marks, which views and in what order (private records moved to 11.1 with the PIN, owner 2026-12-09); verify the Titles in cells scenario and that the choices survive a restart in the emulator
- [x] 4.7 Add New in the Calendar (Appointment, To-do, Floating to-do; an event at the tapped hour) and the event view and editing; verify the New in the Calendar scenarios (Tap an empty hour, Floating to-do) in the emulator
- [x] 4.8 Ask "Only <date>" or "All dates" when changing or deleting a repeating event, using `changeOccurrence()` and `deleteOccurrence()` (the owner dropped "this and later" on 2026-12-09: the spec lists two choices and the store has no such operation); verify the Move one training scenario in the emulator

## 5. Contacts

The owner split the old 5.1 into 5.1-5.3 on 2026-12-09.

- [x] 5.1 Build the Contacts list (sorted by last name, then first name, with company; letter jump; New with a name); verify the `pim-item-screens` "Contacts list" scenarios in the emulator, and PC tests for the sort and display-name rule (core D4: title = display name). Done 2026-12-09: 3 UI tests and 1 store test; emulator checked (design D29)
- [x] 5.2 Build the contact view (every field with a value, custom fields under their shared labels, linked items) and make birthday and anniversary taps in the Calendar open the contact; verify in the emulator. Done 2026-12-10: 2 UI tests and the date-format test extended; emulator checked (design D30)
- [x] 5.3 Add contact editing with Palm's fields and custom labels in Details; verify in the emulator. Done 2026-12-10: 1 UI test (`parseContactDate`); emulator checked (design D31)

## 6. Links, Details, search and templates

- [x] 6.1 Show linked items on the remaining record views (notes and tasks in 3.6, events in 4.7) and add the Link picker in Details suited to the open record; following a link pushes, Back returns to the same position; verify the `pim-item-screens` link scenarios and `pim-navigation` "Following a link" in the emulator
- [x] 6.2 Complete the Details menu (notebook, "Also a" roles, and the settings of event and contact roles; Private moved to 11.1, owner 2026-12-10); verify the `pim-item-screens` Details scenarios in the emulator
- [x] 6.3 Add global search (results grouped by role, title matches first) from the Launcher and a button action, and as Search in the Link picker (left from 6.1, design D32); verify the `pim-navigation` search scenarios in the emulator
- [x] 6.4 Add New from a template; verify the `pim-item-screens` template scenario in the emulator

## 7. Styled editor and word suggestions

- [x] 7.1 Add the caret map between visible text and Markdown source (D10) in `lib/PimUi`: typing inside runs, toggling styles on a selection or word, pending styles, deleting across runs; verify PC tests for each case named in the design's editor risk
- [x] 7.2 Build `StyledTextArea` into the 3.5 `PimEditorActivity` (D11) with the formatting row, selection by long press, per-line rewrap and band redraws; replace keyboard typing for new notes and note titles (2.4); verify the `pim-text-entry` editing, formatting row, selecting and long-body scenarios in the emulator
- [x] 7.3 Add `tools/words/` to generate `en-GB.txt`, `en-US.txt` and `LICENSES.txt` from SCOWL and wordfreq (D12); verify the script's output format and that the licence notice names both sources
- [x] 7.4 Add the suggester (user's words learned from non-private saves, common-words file by prefix block, StarDict headwords, merged and de-duplicated, capitalisation copied) with the suggestion bar, auto-capitalise and double-space full stop; verify PC tests for every `pim-text-entry` suggestion scenario and that private items teach nothing
- [ ] 7.5 **(device)** Bluetooth keyboard typing (hidden on-screen keyboard, landscape, Tab, Shift+arrows, Ctrl+B/I/U), after `core-data-model` hardware check 1.2; verify the `pim-text-entry` Bluetooth scenarios on the device

## 16. Owner review of 2026-12-11 (before group 8)

- [x] 16.1 Give the Calendar data source an Events / Tasks mode (D36): Events without tasks; Tasks without events, birthdays and anniversaries, with every undone task due earlier also on today, first and marked; no notebook filter; verify PC tests for both modes and the `pim-item-screens` "Calendar shows events or tasks" scenarios
- [x] 16.2 Put the Events / Tasks switch in the Calendar's title row (saved with the last view), show the Tasks Day view and Week grid without hours, make New follow the mode and put new items in the default notebook; verify the Calendar scenarios in the emulator in both modes
- [x] 16.3 Lay out Week boxes with the week number in the title and the shown day twice the size of the others in its column (portrait) or row (landscape); verify PC tests for both orientations and every weekday, and the "Today is largest" scenario in the emulator
- [x] 16.4 Build the link search screen (search row, role tabs, linkable items recent first, narrowed by typing) for every choice of an existing item, and remove the recent items from the Link picker and Add note; verify the `pim-item-screens` link scenarios in the emulator

- [x] 16.5 Build the one Settings screen (D37) in the organiser's look: the section list, and each section as an organiser-style list from CrossPoint's shared settings table, section rule and action rows, with CrossPoint's own sub-screens opening as before; point the Launcher tile and the reader's Settings at it; verify every reader setting can still be changed and is saved, in the emulator, and that a build without the organiser is unchanged
- [x] 16.6 Move the organiser's settings by what they affect (D37: Home screen, Date order, First weekday and Typing to General; Organiser buttons to Controls; drop the "Reader settings" row); update `HANDOVER.md`'s merge watch list; verify the `pim-navigation` "One Settings screen" scenarios in the emulator

## 8. Today and the timeline

- [x] 8.1 Write the timeline page builder (D9) in `lib/PimUi`: anchor and direction in, one page and the next/previous anchors out, merging the time index, occurrences and due/birthday sources, day headers, settings filters; verify PC tests for every `pim-timeline` scenario and that building a page touches only nearby entries
- [x] 8.2 Build Today: the timeline around the Now block with user-chosen widgets (reading widget on by default), paging, returning to Now, entries opening their record; verify the `pim-home` and `pim-timeline` scenarios in the emulator

## 9. Weather

- [x] 9.1 Add Open-Meteo parsing with quick answers, nearest-hour "now", day summaries and rain warnings in `lib/PimUi`, and the binary cache format; verify PC tests against saved example responses
- [x] 9.2 Add fetching (D14: rounded coordinates, 20-second limit, Wi-Fi only for a saved network, only when stale, on the way into sleep (owner, 2026-12-12), plus Update on request) and place search; verify by code review that requests carry only rounded coordinates, and the offline scenarios in the emulator (Wi-Fi isn't emulated)
- [x] 9.3 Build the weather screens (Now, hourly, seven-day, details, saved places, units) and weather on calendar days, event locations and Today; verify the `pim-weather` scenarios in the emulator from a cached forecast
- [ ] 9.4 **(device)** Check a real fetch on Wi-Fi with 40 KB of free internal heap kept for TLS; record the heap figures in `HANDOVER.md`

## 10. Clock and alarms

- [x] 10.1 Add the POSIX time zone evaluator (D19) in `lib/PimUi`; verify PC tests against known daylight-saving dates for several zones in `src/util/Timezones.cpp`
- [x] 10.2 Build the Clock app: world clock, stopwatch (start time stored), countdown timer, alarm clock; verify the `pim-clock` scenarios in the emulator that don't need waking
- [x] 10.3 Add the wake scheduler (D15) in `lib/PimUi` (event alarms, alarm clock, timers, snoozes; hop plan for the ESP32 timer); verify PC tests for the next-due time and the hop sequence
- [ ] 10.4 **(device)** Arm the wake before deep sleep by the method `core-data-model` check 1.1 chose, show due notices at boot with the optional frontlight flash, keep undismissed ones for the Now block, and make hop wakes silent; verify the `pim-clock` and `pim-item-screens` alarm scenarios on the device
  - As built (2026-12-23): firmware side done, timer hops (owner chose them over the BM8563 alarm, which no GPIO is documented to reach); see design D15 "As built (10.4)". Awaits the owner's device check, which also answers `core-data-model` 1.1. Not built: the one-minute early sleep and keeping undismissed notices for the Now block.

- [x] 10.5 Show events that have a time zone in this device's time on the calendar, Today, the timeline and the event view (D19, owner 2026-12-12), using the 10.3 IANA map; verify PC tests and in the emulator with a New York event on a London device

## 11. Lock, PIN and Private

- [x] 11.1 Add the PIN (salted PBKDF2-SHA256 in the security settings), the PIN pad, Private records shown only after the PIN (flag in RAM), the Private choice in Details (moved from 6.2), with the Calendar's Show... choice for them (moved from 4.6), and the private status mark; verify PC tests for the hash check and the `pim-item-screens` Private scenarios in the emulator
- [x] 11.2 Add lock on wake and owner information on every sleep screen mode (hooks in the boot path and `SleepActivity`); state in the security screen that the SD card isn't encrypted; verify the `pim-security` scenarios in the emulator

## 12. Import and export

- [x] 12.1 Write the vCard, iCalendar and Joplin Markdown importers (D17) in `lib/PimUi`, with matching by source reference so re-imports update; verify PC tests for every `pim-import` scenario using sample files under `test/pim_ui/`
- [x] 12.2 Build the import screen (choose files on the SD card, progress screen in front); verify in the emulator with the sample files
- [x] 12.3 Write export (D23): `.md` (title plus stored body) and `.txt` (from the parsed runs), notebook folders, FAT-safe names with " (2)" on clashes, private notes only when shown; verify PC tests for every `pim-export` scenario and an emulator export of a notebook

## 13. Reader

- [x] 13.1 Add "Send to Notes" to the reader's highlight menu (D18), one note per book or per highlight, without leaving the page; verify the `reader-to-notes` scenarios in the emulator
- [x] 13.2 Add the date in CrossPoint's own headers, and one reading status bar at the Bottom or Top with the clock updating every minute (D8; owner 2026-12-12, replacing a separate reading strip); verify the `pim-appearance` reading scenario in the emulator

## 14. Calculator

- [x] 14.1 Write the calculator engine in `lib/PimUi` and the Calculator screen with memory and copy into a note; verify PC tests for the `pim-calculator` arithmetic and memory scenarios and an emulator check of copying into a note

## 17. Copy and paste (owner, 2026-12-12; D38)

- [x] 17.1 Add the clipboard (`PimService`, PSRAM, 64 KB, cleared on sleep), Copy and Cut in the styled note editor, Paste at the caret there, and "Copy text" in Details for notes, tasks, events and contacts; verify PC tests for the clipboard and text extraction and an emulator copy from one note into another
- [x] 17.2 Add Copy to the reader's selection buttons and Paste (and Copy) in single-line fields; verify the `pim-text-entry` "Copy and paste" scenarios in the emulator, including a book sentence pasted into a note and a title

## 18. Selection popup, Look Up and Share (owner, 2026-12-13; D39) - superseded by group 22 (owner, 2026-12-14; D40)

Not to be built; kept for the record.

- (superseded) 18.1 Replace the word-strip Copy/Cut with a selection popup in the note editor (Cut, Copy) and make Paste a clipboard icon at the end of the suggestion strip, in the editor and one-line fields; verify PC tests for the popup placement and an emulator copy, cut and paste
- (superseded) 18.2 Add Look Up to the popup using the organiser's open dictionary and CrossPoint's definition screen, hidden without a dictionary; verify the "Looking up a word in a note" scenario in the emulator
- (superseded) 18.3 Add Share (Note, Task, Event, Contact, then New or Add to through the link search); verify PC tests for the new-item and add-to text rules and the "Adding to a contact" scenario in the emulator
- (superseded) 18.4 Add a long press on a word in note, task, event and contact views, with the popup (Copy, Look Up, Share); verify in the emulator
- (superseded) 18.5 Make the book's selection bar Look Up, Clip, Bookmark, Copy, Share (organiser builds), with Notes moving into Share; verify the "A task from a book" scenario and the clipping selection test

## 19. Owner UI review 2026-12-14: quick fixes (D40; planned, not approved to build)

Before any group from 19 on: news-reader task 1.1 (the label build gate), as these groups need about 40-60 new labels that X4/X3 cannot carry otherwise.

- [x] 19.1 Dummy weather for testing: `CROSSPDA_DEV_WEATHER` (emulator/dev only) loads `/CrossPDA/dev/forecast.json` through `parseForecast` into each saved place's cache, days shifted to start today, plus a sample file; verify the Weather app and the Agenda show it in the emulator and that release builds don't change
- [x] 19.2 Remove templates (code, `templatesFor`, the Organiser row, labels; area 9 tag reserved); verify PC tests and that New in Notes, Tasks and Contacts acts at once
- [x] 19.3 Calculator: Copy puts the result on the clipboard (Copy to note goes) and keys get outlines; verify the `pim-calculator` "Copy the result" scenario in the emulator
- [x] 19.4 Clock screens titled World clock, Timer, Alarm, Stopwatch; verify in the emulator
- [x] 19.5 Every screen whose content runs over gets Previous and Next; list the screens that need it and verify each in the emulator. Audit 2026-12-14: lists, the note and contact views, Calendar, Clock, Weather, link search, the notebook picker, Settings sections and Today already page; Weather places and the Organiser settings pages fit. Remaining: the event and task views' notes (cut at 3 lines) and the task view's subtasks (paged by the side buttons only) are deferred to group 21 (21.4-21.5), which rebuilds those views

## 20. Fields and the date picker (D40; planned, not approved to build)

- [x] 20.1 Phone fields use a number pad (digits, +, space, OK); verify the "Mobile number" scenario in the emulator
- [x] 20.2 Typed dates use a number pad and the date-order pattern; verify PC tests for the pattern filling and the "Birthday" scenario in the emulator
- [x] 20.3 Email suggester in the word strip; verify PC tests for the "Typing an address" scenario
- [x] 20.4 Date picker screen (years, months, days, Other... years popup); verify PC tests for its layout and the "Picking a date next year" scenario in the emulator (screen built and PC-tested 2026-12-14; its emulator scenario runs once 21.4-21.5 wire it in)

## 21. Categories, Details, links and views (D40; planned, not approved to build)

- [x] 21.1 Categories for notes, tasks, events and contacts (store tags), filters with All, None and paging, new items take the filter's category, subtasks take the parent's, and the Category screen with search; verify PC tests and the `pim-item-screens` "Categories in every app" scenarios in the emulator
- [x] 21.2 Notes: Notebooks button and category filter in the title bar; Details Move (Move to notebook, New notebook), Link, Private; verify the "Moving a note to a new notebook" and "Notes by category" scenarios
- [x] 21.3 Link New (note, task, event) and Existing, replacing the Link picker; long press on a linked item for Modify link (Remove, Edit); verify the "Link offers New and Existing" and linked-item scenarios
- [x] 21.4 Tasks: New opens a task at once; Details per D40 (Week today, Priority 1-5, Every X day, date picker for Other date); labelled task view with Priority 1-5 and no Done/Skip; tapping a field edits it; verify PC tests for the due-date and repeat choices and the task scenarios in the emulator; the view pages with Previous and Next when its content runs over (from 19.5)
- [x] 21.5 Events: Details per D40, Event time popup (date through the date picker, start and end), labelled view, tapping an event edits it; verify the "Event view layout" scenarios, including moving an event to another day; the view pages with Previous and Next when its content runs over (from 19.5)
- [x] 21.6 Contacts: Details field list, labelled view, the letter-group index with #0; verify PC tests for grouping and the "Choosing a group" scenario
- [x] 21.7 Modify link offers Edit linked item, Edit link and Remove link; Edit link opens the link search on the old item's tab and links the chosen item in its place (owner 2026-12-18); verify the "Editing a linked item" and "Changing a link" scenarios in the emulator
- [x] 21.8 Tasks Show: status Open / Completed / All and due dates Any / Last 30 days / Next 30 days, chosen separately; undated tasks always kept (owner 2026-12-18); verify PC tests and the "Completed in the last 30 days" scenario in the emulator

## 22. Selection, word-strip actions, Share and Look Up (D40; replaces group 18; approved 2026-12-15)

- [x] 22.1 Tapping places the caret, in the editor and when opening it from a note's view, including empty ruled lines; verify the "Tapping text places the caret" scenarios in the emulator
- [x] 22.2 Selection with handles; Cut, Copy, Paste, Share and Look Up in the word strip; the Paste icon; long press on a space for Paste (Details Copy stays); verify the `pim-text-entry` "Copy and paste" and "Selection actions" scenarios
- [x] 22.3 Look Up with the organiser's dictionary and CrossPoint's definition screen, hidden without one; verify "Looking up a word in a note"
- [x] 22.4 Share (Note, Task, Event, Contact, then New or Add to; a new event or contact opens its editor and Back returns to the same place or book page); verify PC tests for the new-item and add-to text rules and the `Share` scenarios
- [x] 22.5 Long press on a word in note, task, event and contact views, with Copy, Share and Look Up in the action bar; verify in the emulator

## 23. Calendar (D40; approved 2026-12-15)

- [x] 23.1 Action bar Back, Previous, New, Next; Go to from the title's date through the date picker; Show... options (day hours, Month marks or titles) moved to Settings, private records following the global setting; verify the "Calendar action bar" scenarios
- [x] 23.2 Week grid in Tasks mode as a list by date; dotted hour lines in the Day view and the Week grid; verify the "Tasks by day" scenario and the look in the emulator

## 24. Agenda (D40; replaces the Today timeline; approved 2026-12-15)

- [x] 24.1 Reading log (`/CrossPDA/reading.log`) written when a book opens, behind `CROSSPDA_PIM`; verify PC tests for merging and trimming and that the X4/X3 build doesn't change
- [x] 24.2 Agenda day builder in `lib/PimUi` (entry kinds, floating tasks at the current time, events made for later days only on their day, reach 1-7); verify PC tests for every `pim-timeline` scenario
- [x] 24.3 Agenda screen (date, weather, entries with a vertical line, Earlier/Later, no battery) and the strip slot renamed Agenda; verify the "Today at 11:30", "Later" and "Earlier" scenarios in the emulator with the dummy weather
- [x] 24.4 Agenda by category (D41; owner, 2026-12-16): Settings, Agenda view, Categories, with All or ticked categories (None included) for Tasks, Events, Notes and Contacts, birthdays following Contacts; verify PC tests for the "Tasks by Home and Work", "Contacts by Work only", "Birthday of a filtered-out contact" and "None shows uncategorised" and "Ticked category deleted" scenarios and the settings round trip, then the emulator
- [x] 24.5 Agenda as one timeline (owner 2026-12-18): the reach's days run on as pages cut around the current time (no Earlier or More lines; each day starts with its date, repeated at the top of a page that starts inside it), action bar Back / left arrow / Now / right arrow, and a weather line at the top of the now and later pages for Weather ahead (Settings, Agenda view; default 3 hours, area 3 tag 20); verify PC tests for the pager and the settings round trip, and the "Today at 11:30", "Before now" and "Busy day" scenarios in the emulator

## 25. Settings and button gestures (D40; approved 2026-12-15)

- [x] 25.1 The Settings tree of D40 (System, Device Display, Reader, Controls, Library, Organiser, Weather, Security, Connectivity), with Agenda view as a fixed list; verify every row is in its place in the emulator
- [x] 25.2 CrossPoint-drawn settings screens with the organiser font and a Back row; verify the "Settings screens look the same" scenario
- [x] 25.3 Button gestures: the D40 action lists (Agenda in Home, New note in Left/Right - Quick note removed by the owner 2026-12-17, Open reader renamed, Jump to today dropped), Home double tap (after an SDK input check), Power button and Screen gestures; dropped actions read as defaults; verify PC tests for the mapping and the "Remapping" and "Double tap" scenarios

## 26. Launcher (D40; approved 2026-12-17)

- [x] 26.1 Pages, Previous, Resume, Search and Next, the user's choice and order of apps, new apps appended; verify the `pim-home` "The Launcher's pages of apps" scenarios

## 27. Books, Library, Bookmarks and Highlights (X4 Pro only; D40; approved 2026-12-17)

- [x] 27.1 Books screen; verify the "Resuming" scenario and that the X4 build is unchanged
- [x] 27.2 Library in the organiser layout (view row, Back, Sync, Search); verify the "By author" scenario
- [x] 27.3 Bookmarks screen (grouped, newest first, long press Delete); verify the "Deleting a bookmark" scenario
- [x] 27.4 Highlights replacing clippings (list by book, own screen with Back and Delete, books still in the library), Highlights to Notebook setting, existing clippings converted once; replace or rename the clipping selection test along with the clippings; verify the `pim-books` and `reader-to-notes` highlight scenarios and that test
- [x] 27.5 The book's selection popup: Copy, Share, Highlight, Look Up; verify the "Selecting in a book" and "A task from a book" scenarios

## 28. Reading bar and menu (X4 Pro only; D40; approved 2026-12-18)

- [x] 28.1 Middle tap shows the slider with Back, Bookmark, Font, Menu and the app strip; Font in the organiser layout; verify the "Quick bookmark" scenario
- [x] 28.2 Menu popup (Index first, then Bookmarks, Highlights, Night mode, Front light, Display, Pages); verify the "Chapter list" and "Auto turn" scenarios

## 29. Files (D40; approved 2026-12-18)

- [x] 29.1 Move a file to another folder in the file manager (X4 Pro, `CROSSPDA_PIM`; `pim-navigation` "Moving files"); verify the "Into a folder" scenario in the emulator and that the X4 build doesn't change

## 30. Books, selection, Back and the note screen (owner 2026-12-18; D42)

- [x] 30.1 Action bar: Back always in the left quarter, the other actions sharing the other three quarters equally (also when Back is alone); verify PC tests for the slot layout and the "Back on the left" scenario in the emulator
- [x] 30.2 Books screen (X4 Pro): no book box at the top, the rows moved up, the last book's title under Continue reading in a smaller regular font; verify the "Resuming" scenario
- [x] 30.3 The book's selection (X4 Pro): handles kept, no floating popup, action bar Back, Copy, Share (Look Up when one word is selected), Highlight; verify the "Selecting in a book" scenario and that the X4 build doesn't change
- [x] 30.4 The book's handle look and selection marking in the note editor and the item views; verify in the emulator
- [x] 30.5 Library List / Covers chip at the top right (setting kept); Covers is a grid made for the books shown, a box with the title while a cover is made, covers cached; verify the "Covers view" scenario in the emulator
- [x] 30.6 One note screen with a Title line and a Body area for new and existing notes, grey "Title" and "Body" guides when empty, tapping a field types in it; the first-line-is-the-title rule is dropped; verify PC tests and the "New note" scenario in the emulator
- [x] 30.7 Files from the launcher (X4 Pro) in the organiser look: the Back row (Back in the left quarter) and the app strip at the bottom, no "<" in the header; verify in the emulator and that the X4 build doesn't change
- [x] 30.8 Copy in the file's long-press menu: choose a folder as Move does and copy the file there, a " (2)" name if it clashes; verify the "Copying a file" scenario in the emulator

## 15. Offline and integration

- [x] 15.1 Show an offline state on every network feature (weather, place search, sync, update checks, clock correction) and the offline status mark; verify the `pim-offline` scenarios in the emulator, which is always offline. As built (2026-12-21): weather, place search and the Offline mark; update checks and clock sync already say so through CrossPoint's Wi-Fi screens (left unchanged, shared with the X4 build); the Sync scenario waits for hub sync, which isn't built
- [x] 15.2 Run every PIM screen at all three densities and both orientations where offered, looking for clipped or overlapping text; verify in the emulator and record the results in `HANDOVER.md`
- [x] 15.4 App strip labels equally spaced on every screen (owner, 2026-12-19): each slot is its label plus equal padding (`pim::ui::appStripSlots`), shared by `PimScreen`, the reading bar and the Files/Font strip, which now also sits at the same height; verify PC tests and the emulator on the Agenda, Files, Books, Library and the reading bar
- [x] 15.5 Share from a book opens the item (owner, 2026-12-19): every New and Add to opens it for editing instead of "Done" (a note in the note screen, the caret after a blank line below the text; a task, event or contact in its view), and leaving it returns to the book; verify PC tests and the emulator (Note New, OK and Back; Task New and Back)
- [ ] 15.3 **(device)** Check refresh quality (`displayWindow` against the fallback), wake-to-Today time, and PSRAM and internal heap with 10,000 items; record the figures in `HANDOVER.md`
  - **Prepared (2026-12-23):** the `x4pro` build's serial test hooks gain `CMD:PIMSAMPLE <items> [notebooks] [textKB]`, `JOPLIN`, `CLEAR`, `COMPACT` and `CMD:PIMSTATS` (`src/activities/pim/PimDebugSample.*`, generator `lib/PimUi` `PimSampleData.*` with PC tests); sample items carry source reference `crosspda-debug-sample` under a top-level "Sample data" notebook, and CLEAR deletes only those. Boot logs `First screen drawn N ms after boot`. Steps in HANDOVER's device checklist, item 11.

## Workflow follow-up

- Update HANDOVER.md and SESSIONS.md with the results and commit and push them, per the owner's global instructions.
- Archive the change once all tasks are done and reviewed.
