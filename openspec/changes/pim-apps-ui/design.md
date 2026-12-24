# Design: pim-apps-ui

## Context

See `proposal.md` for why this change exists and what it adds; the specs under
`specs/` hold the requirements. This document covers how to build it on top of
CrossPoint and the `core-data-model` store. The facts below were checked in the
code on 2026-12-06.

- **UI toolkit.** New CrossPoint screens are built with FreeInkUI through the
  firmware hosts in `src/`. `UiListActivity` is used for lists and `UiAppHost`
  for custom layouts; the rules are in `docs/contributing/touch-and-ui.md`.
  FreeInkUI provides these parts:
  - virtualised lists with a `rowProvider`, popups, option dialogs and toasts;
  - a status bar and a battery indicator;
  - a multi-line `text-area`, which takes an external buffer and a caret;
  - a Latin `keyboard`.

  It has no word suggestions.
- **Global gestures are already taken** (`ActivityManager::loop()`):
  - an up-swipe from the bottom 14% (112 px) goes Home;
  - a down-swipe from the top 14% is Menu;
  - a right-swipe from the left 25% is Back;
  - a tap in the top 44 px opens the control centre.

  Screens must not reimplement these.
- **Display.** The panel has full, half and fast refresh modes, plus an
  experimental `displayWindow(x, y, w, h)` that updates only a rectangle
  (`FreeInkDisplay.h`).
- **Home.** `HomeActivity` (620 lines) is CrossPoint's theme-drawn home screen
  and one of its two remaining hand-built screens. All roads home go through
  `ActivityManager::goHome()`.
- **Sleep is deep sleep.** Waking restarts the firmware through `main.cpp`'s
  boot path (`BootResume`), so nothing in RAM survives sleep. Timer wake is
  already used: `esp_sleep_enable_timer_wakeup` in `HalPowerManager.cpp`.
- **Already in the firmware:**
  - `HttpDownloader` (HTTPS checked against the CA bundle; it needs 40 KB of free
    heap for TLS) and ArduinoJson 7;
  - `src/util/Timezones.cpp`, an append-only table of POSIX time zone rules;
  - StarDict lookup for the reader;
  - `ClippingStore`, which saves highlights;
  - `HalFrontlight`;
  - the Noto Sans (12-18 px) and Ubuntu (8-12 px) fonts, both openly licensed.
- **Program space.** The stock x4pro build uses 81.8% of the 6.4 MB app slot,
  leaving about 1.19 MB for the store and all of this change.
- **The store** (`core-data-model`) keeps its index in PSRAM. It offers:
  - occurrence expansion for a date range (task 6.2);
  - a time-range index (task 7.2);
  - notebook subtree queries (D5);
  - settings kept as store records (task 4.7).

## Goals / Non-Goals

**Goals:**
- One shared screen frame and navigation model, so each app only supplies its
  content.
- Keep logic that can be tested on the PC out of the screens: timeline building,
  Markdown, word suggestions, weather parsing, the calculator, importers and time
  zones.
- Keep edits to CrossPoint's own files few and small, so merging from upstream
  stays manageable.
- Fit in program space with headroom, and keep enough internal heap for TLS.

**Non-Goals:**
- Changing CrossPoint's reader or library screens beyond the status strip
  date, the reader's top strip and the highlight menu entry. (Its settings
  screens were a non-goal too until the owner asked for one Settings, D37.)
- Encrypting the SD card. The lock screen and Private hide data on the device
  but do not encrypt it (see Risks).
- A WYSIWYG editor. Bodies are edited as Markdown text.
- Landscape layouts other than the week and month views and Bluetooth keyboard
  typing.

## Decisions

### D1. One PIM frame, drawn by a shared base class

A `PimScreen` base (on `UiAppHost`) draws the fixed frame from `pim-appearance`:
- the 32 px status strip;
- the 56 px title row (title tab, notebook picker);
- the 584 px content area;
- the 64 px action bar (up to four actions, Back first on every screen, D28);
- the 64 px app strip.

Subclasses fill the content area and declare their actions. `PimListScreen`
adds the list protocol: the subclass keeps its rows and answers `listCount`,
`fillRow` (one SDK `ListItem`), `onRow` and `rowId`; the base sizes rows by
the density setting, shows one page at a time (Previous and Next turn
pages), and saves the page's first record in the history so Back returns to
that page. Selection, where a screen has one (moving notes), stays in the
subclass. A list whose row shows several values plus a tick box (Tasks)
will need its own row drawing and a separate tap area for the box, as an SDK
`ListItem` has one value slot and a row tap carries only the row.
Choice popups (Show..., settings) are CrossPoint's `OptionPopup`, owned by
`PimScreen` and opened with `showOptions()`.

- **Why:** every PIM screen has the same frame, so drawing it once keeps the
  apps consistent and small.
- **Alternative rejected:** subclassing `UiListActivity` per app. Its header
  chrome is CrossPoint's, not the Palm layout, and the action bar and app strip
  would be repeated in every screen.

### D2. Testable logic in `lib/PimUi/`, screens in `src/activities/pim/`

Pure C++ with no display or Arduino dependencies lives in `lib/PimUi/`, tested
on the PC with GoogleTest like `lib/PimStore/`:
- the timeline builder and Markdown parser (shared by viewer, editor and export);
- the word suggester and weather parsing with quick answers;
- the calculator engine;
- the vCard, iCalendar and Joplin importers;
- the POSIX time zone evaluator;
- the button action table.

Screens in `src/activities/pim/` only lay out and route input. Calendar view layouts are part of this (D22).

- **Why:** screens can only be checked on the device. Keeping logic out of them
  means most behaviour in the specs' scenarios can be tested automatically.

### D3. Home routing is one hook in `ActivityManager::goHome()`

> **Superseded in part by D40 (owner, 2026-12-14):** Books in the Launcher opens the organiser's Books screen, not CrossPoint's home.

`goHome()` opens the organiser's Launcher (since 2026-12-12 always; before, a
home setting chose Today or the Launcher).
CrossPoint's `HomeActivity` stays as the **Books** entry in the Launcher.

- **Why:** every path home already runs through `goHome()`, so one small edit
  reroutes them all and keeps the conflict surface with upstream to a few lines.
- **Details:** a caller that names a CrossPoint home item (`goHome(item)`)
  still gets CrossPoint's home; `goToBooks()` opens it from the Launcher.
  On CrossPDA builds `HomeActivity` is not "the home activity", so the Home
  gesture (key or swipe) leaves Books for the organiser's home. Since 2026-12-12 (owner)
  there is no home setting: Home is the Launcher, Today is the first strip
  slot (opened over the Launcher, so Back returns to it), Home tap opens the
  Launcher and Home hold Today. Today, the Launcher and the screens opened
  from it share the Today slot, so moving between them is not an app switch
  for the refresh policy (accepted; it was the same before).
- **Alternative rejected:** rewriting `HomeActivity`. It is large, theme-driven
  and actively changed upstream.

### D4. Navigation: the app strip resets, links push

- **App strip:** tapping an app replaces the screen history with Home and then
  that app, so the history never grows.
- **Links:** opening a linked item pushes it, and Back pops it.
- **Depth limit:** history is capped at 16 screens, dropping the oldest above
  Home.
- **Saved state:** each history entry keeps only what it needs to rebuild: the
  screen kind and app, an item ID and a scroll anchor (the first visible item's ID, or a timeline anchor
  from D9). Screens rebuild from the store when returned to.

- **Screens and the activity stack:** PIM screens move with
  `replaceActivity()`, so `ActivityManager`'s stack holds only one PIM screen
  and the history is the only record of where Back goes. CrossPoint screens
  opened over a PIM screen still push and pop as before. Home (D3) resets
  the history.
- **Pickers are the exception:** the notebook picker is pushed over the
  app's screen with `startActivityForResult()` and is not in the history. It
  is modal and returns a choice, so a pick, or Back at its top level, pops it and the caller
  updates on the loop task. Home or a strip tap from it still replaces the
  whole stack.
- **Notebook choice:** each app's notebook is kept in RAM only (All after a
  restart). The picker keeps the 3 most recent picks (settings area 4,
  device only) and up to 8 pinned notebooks (area 3, because Today's
  pinned-notebooks widget shows them). A long press on a notebook row pins
  or unpins it, so leaf notebooks can be pinned too. The caps are this
  design's choice, not the spec's.
- **Why:** the store is in memory, so rebuilding is fast. Keeping whole screens
  alive would cost RAM for every level of history.

### D5. Buttons map to actions, not to screens

> **Superseded in part by D40 (owner, 2026-12-14):** the gesture lists (Home double tap, Power button, Screen gestures) and their actions are the owner's lists in D40.

An action layer on top of `MappedInputManager` turns each physical button's tap
or hold into an action from the `pim-navigation` list. Hold is 700 ms, the SDK's
Home-key hold time (`kButtonHoldMs`).
- PIM screens react to actions, never to raw buttons (Back, a touch
  gesture on the X4 Pro, excepted).
- The mapping table is a settings record (D13).
- The reader keeps CrossPoint's own button remapping (`ButtonRemapActivity`)
  unchanged.

- **Why:** this keeps "what the buttons do" in one table that the user can edit,
  and leaves the reader's established remapping alone.

### D6. Living with the global gestures

**Swipes:**
- Timeline and list paging swipes are recognised only when they start inside
  the content area (y 88-672), so they never collide with the edge gestures.
- The bottom-edge up-swipe going Home matches the Home button, so it is kept.

**The top band:**
- The top-edge down-swipe opens the control centre on PIM screens, like tapping
  the strip.
- On PIM screens the control-centre tap band shrinks from 44 px to the 32 px
  strip. `ActivityManager` asks the top activity
  (`Activity::controlCentreTapBand()`, -1 by default). -1 keeps CrossPoint's
  rule (44 px, and only on its listed top-level screens), so CrossPoint
  screens are unchanged. PIM screens aren't on that list, so they set their
  own band. Taps on the title row then
  reach the title tab and the notebook picker (`pim-appearance`).

### D7. Refresh policy

**Normal redraws:**
- Navigation and list changes use fast refresh.
- `PimScreen` decides with `pim::ui::RefreshPolicy` (`lib/PimUi`, PC
  tests), one instance in `PimService` so it sees app switches across
  screens. The cleaning refresh is CrossPoint's half refresh, as its manual
  refresh uses (FreeInkUI would map Full and Clean to a full refresh; here
  a screen asking for either gets the half refresh). On app switch: a newly
  opened screen of another app cleans, and so does a newly opened organiser
  screen after any other screen (a book, CrossPoint's Home); returning to a
  screen, such as closing the control centre, doesn't. Every N: N screen
  changes, counting every push, pop and replace (closing the control
  centre counts). CrossPoint's own cleans don't reset these counts. Only when asked: never on its own; CrossPoint's refresh button
  and the control centre's refresh tile still clean.
- A screen can ask by invalidating with a Full or Clean hint (not on its
  first draw, where FreeInkApp always reports Full).
- Strip pushes don't clean by themselves (no flash while idle), but after 60
  of them (an hour) the next whole-screen redraw cleans, except with "only
  when asked".

**Small updates:**
- These are the status strip's minute tick, the suggestion bar and the line
  being typed.
- Each is redrawn into the framebuffer and pushed with `displayWindow` for just
  that band.
- `displayWindow` is marked experimental, so a build flag falls back to a fast
  refresh of the whole buffer. Unchanged pixels don't visibly flicker under fast
  refresh, so the fallback looks the same, only slower.

The minute tick runs only while the device is awake.

### D8. Status strip

`PimScreen` draws the strip with plain text and FreeInkUI's
`battery-indicator`, always left to right: the date on the left, the time
centred, the battery on the right and the marks to its left (the owner's
choice, 2026-12-07). Marks sit on the right so they rarely reach the centred
time: only four or more marks with 12-hour time can touch it. It shows:
- the date and time from the trusted system clock
  (`PimService::localNow()`), in the user's formats;
- the battery level;
- the marks from `pim-appearance`, read from a small status registry that the
  timer, sync, network and private features update.

Decided by the owner (2026-12-07):
- Day and month names stay English for now, so the strip adds no strings.
  Translating them later changes no stored data.
- 12/24-hour time follows CrossPoint's clock format setting, and hiding the
  percentage follows its battery-percentage setting ("always"). The organiser
  adds no second switch for either, so they can't disagree.

The strip is checked once a second from the loop. When the minute or a mark
changes, the whole screen is rebuilt but only the strip band goes to the panel
with `displayWindow`. `CROSSPDA_NO_DISPLAY_WINDOW=1` refreshes the whole
buffer instead (D7).

**On CrossPoint's own screens** (Settings, Files), the existing header's clock
text gains the date. This is one change in `BaseTheme.cpp`'s header status
text.

**In the reader** there is one status bar, CrossPoint's own (battery, title,
page numbers, progress, clock), set in Customise Status Bar. The organiser
adds a "Status Bar Position" choice, Bottom (default) or Top, in Settings >
Reader (owner, 2026-12-12, replacing a separate reading strip built first in
13.2).

**As built (13.2 rework, 2026-12-12):** the position is area 2 tag 7 (0
bottom, 1 top). At Top the bar's lane moves from the bottom margin to the top
margin, so the page height and the section cache are unchanged and switching
needs no relayout; `statusBarTopShift()` is added at every top-margin use so
taps map to the right words. The bar is drawn at the top the way the XTC
reader does. The Top layout assumes `statusBarOffsetY == 0` and the reader
bar height equal to the status bar height (true on the X4 Pro). Before the
store opens the bar is drawn at the bottom; a page is redrawn once if the
setting says Top. When the bar shows the clock, the time updates every minute
(owner): a page with grey text, grey images or night mode is redrawn
normally (a visible refresh once a minute); a plain page pushes only the
bar's band, counted toward the reader's clean refresh. No date and no marks
in the reading bar (owner). The header date on CrossPoint's own screens
stays, from the same clock as the time, only when the header clock is on.
EPUB only; XTC has its own Top/Bottom bar.

### D9. The timeline is built a page at a time

> **Superseded in part by D40 (owner, 2026-12-14):** the timeline becomes the Agenda, one day per page in time order, with no Now block; the builder's page anchors become days.

The `lib/PimUi` timeline builder takes an anchor (a time plus an item ID to
break ties) and a direction, and returns one page of entries and the anchors for
the next and previous pages.

**Building a page:**
- It pulls candidates in time order from three sources and merges them:
  - the store's time index (task 7.2), for edited notes, completed tasks and
    shared items;
  - occurrence expansion (task 6.2), for events, over a window that slides a week
    at a time;
  - the due-date and birthday indexes.
- It inserts day headers and skips empty days.
- It stops when the measured rows fill the content area at the current density.
- It applies the entry-type and notebook settings while merging, so filtering
  needs no extra pass.

**Restoring position:** the anchor is what D4 stores, so Back returns to the
same page.

- **Why:** this keeps paging cost proportional to one page, whatever the reach
  (the `pim-timeline` speed requirement).
- **Alternative rejected:** building the whole reach into a list on open. A
  365-day reach with weekly repeats is thousands of rows.

- **As built (8.1, 2026-12-11):** `pim::ui::buildTimelinePage()` in
  `lib/PimUi` `PimTimeline.*` (20 PC tests). A page is filled from an
  exclusive `TimelineKey` anchor in one direction, a window of dates at a
  time: 7 days, doubling after an empty window up to 56, so a sparse reach
  takes few windows and a dense one stays small. Only the `maxRows` rows
  nearest the anchor are kept while building (a bulk import of 300 notes
  holds 12). The time index (notes, completed tasks) is read per window;
  events, due tasks and birthdays scan every item once per window, and
  repeating tasks' dates are read once per page. A page never holds both
  sides; `reachesNow` tells the screen to show the Now block. The key packs
  into the history's `ScrollAnchor` (49 bits; 0 is Now); a page is
  restored by rebuilding from the request anchor with the same today and
  minute. Ties at one time go by kind (the Calendar's order) then record
  ID, not title, so a kept anchor still works after a rename or delete.
  Owner choices (2026-12-11): overdue tasks and missed dates of repeating
  tasks show on today with their date, oldest first; multi-day events
  show on every day they cover (day n of m); an item that is a note and a
  done task shows once, at the later time, as a done task, and as a note
  when completed tasks are hidden (a note that is also an event shows as a
  note only when both event filters are off). The settings are stored in
  area 3 (tags 3-11, days capped at 365); a Today row on the Organiser
  page comes in 8.2. Birthdays use `yearlyDate()`, shared with the
  Calendar. Open: shared items (sync), weather on headers (group 9).

- **As built (8.2, 2026-12-11):** `TodayScreen` (`src/activities/pim/`)
  with the host-tested parts in `lib/PimUi` `PimToday.*` and the row text
  and icons in `PimRowText.*`. Owner choices: the Now block is a page of its
  own (Earlier / Today / Later in the action bar; Earlier and Later are
  greyed by a 2-row probe page when nothing is that way); widgets built now:
  Date (date and battery, no clock, so Today redraws only on a new day),
  Continue reading, Calendar (today or 7 days), Due tasks (today, today and
  overdue, all open), Notes, Pinned, Birthdays and anniversaries, Quick
  note; on by default in that order: Date, Continue reading, Calendar,
  Due tasks. Rows carry a 20 px Lucide icon for their kind (calendar,
  square, square-check, clock-alert, file-text, cake, heart) and only a time
  or date on the right. Widget order, on/off and options are stored in area
  3 tags 12-14; Settings > Organiser > Today has Widgets and Timeline pages.
  A page is restored from the history anchor (place bits above the 49-bit
  key) with the date and minute it was built for (kept in `PimService`); a
  stale date opens Now. Waking mid-book stays in the book (owner, reversing
  the earlier "wake always opens Today"). Emulator timing with the sample
  store: Now page 3 ms, timeline page under 1 ms; a 10,000-item device
  check stays with 15.3. Open: weather, rain, alarm and sync widgets (groups
  9-10, sync); a tapped pinned notebook also becomes Notes' current one and
  joins the picker's recent list.

### D10. Bodies: Markdown underneath, formatted on screen

**One parser for viewing and editing.** A small parser in `lib/PimUi` turns a
body into styled runs. Each run is visible text plus style flags (bold, italic,
underline, heading level, list or checkbox) and the source byte range it came
from. It handles:
- `**bold**`, `*italic*` or `_italic_`, and `<u>underline</u>`;
- headings, bulleted and numbered lists, and checkboxes;
- attachment placeholders.

Everything else stays plain text. The same runs drive the viewer, the editor
and the `.txt` export (D23).

**Parser rules** (`lib/PimUi` `PimMarkdown.h`):
- A marker counts only if it is closed on the same line, by the same marker
  with the same count; `***x***` is bold italic, and 4 or more markers stay
  text. `__x__` is also bold.
- `_` touching a letter or digit stays text, so `snake_case` is not italic.
- `![name](target)` is an image with any target; `[name](:/id)` is a Joplin
  attachment; other links stay text.
- A backslash before a Markdown character hides itself, as in Joplin.
- Fenced code (```` ``` ```` or `~~~`) is plain text, so the parser carries a
  "inside a fence" state from line to line.
- A Windows line ending's `\r` is not part of the line.
- Scanning is linear in the line length, however many markers are left
  unclosed, and nesting deeper than 8 is shown as text.

**Viewing:**
- Runs are laid out with the built-in Noto Sans regular, bold, italic and
  bold-italic, already in flash.
- Underline is drawn as a line under the run.
- Ticking a checkbox rewrites that one `[ ]` in the body and saves a new
  version. The whole first line of a checklist item is the tap area (easier
  to hit than the box); a page holds at most 12 items, within the screen's
  tap areas.
- `lib/PimUi` `PimNoteLayout.h` wraps the runs into lines and pages, page by
  page as they are shown, so a long note costs only the pages read. The note
  view keeps its page in the history as a source offset (the anchor's time),
  so Back finds the same text after an edit. The editor wraps with its own
  `PimStyledLayout.h` instead (7.2): the view collapses runs of spaces and
  the editor must show every typed space, so the caret can sit on each one.
  Both use the same fonts, list indents and placeholder widths.
- Images and attachments show as "[image: name]" or "[file: name]".

**Editing with markers hidden** (`pim-text-entry`):
- The Markdown source stays the single source of truth.
- The editor shows only the visible text of each run, and keeps a map between
  visible caret positions and source offsets.
- Typing inserts into the source at the mapped offset, so new text takes the
  run's style; see the rules below.
- Bold, Italic and Underline add or remove the markers around the selection, or
  around the word at the caret. With nothing to act on, they set a pending style
  that wraps the next text typed.
- The caret map and edits are `lib/PimUi` `PimStyledEdit.h` (7.1). Each
  edit builds the line it wants, parses it back, and keeps it only if it
  shows exactly the asked text and styles, in the same line kind. Otherwise
  the body is unchanged and the edit returns false; it also returns false
  if PSRAM is short, rather than abort. Rules (owner choices 2026-12-10):
  - typed Markdown characters show as typed: a backslash is stored before
    typed characters when they would otherwise format, so formatting comes
    only from the buttons;
  - plain typing changes only the typed bytes. When an edit must move or
    add markers (a new style, typing or deleting at a run's edge, joining
    lines, splitting a run), that one line's markers are written again as
    `**bold**`, `*italic*` and `<u>`, with `_` or `__` where `*` markers
    would touch. The visible text is unchanged, and links and existing
    backslashes are kept byte for byte; a backslash may be added before a
    Markdown character if the line can't be written otherwise;
  - at a run's edge, typed text goes into the run whose style it takes; a
    space can't end a bold or italic run, so it goes after the marker
    until more text of that style follows;
  - the word for Bold, Italic and Underline is the one the caret is inside;
    at a word's edge the button sets the style of the text typed next;
  - a selection that is partly bold becomes all bold; a selection that is
    all bold (spaces don't count) loses bold. The same goes for italic.
    Underline shows on spaces, so for underline spaces count;
  - code lines show their source and are typed into as is; styles can't be
    set there, and typing or Enter that would open or close a fence is
    refused;
  - deleting or joining may open or close a fence (the fence lines are
    visible text), and then the lines below show differently; the edit
    reports this so the editor reads them again;
  - a heading can't show spaces before its text: typing them there is
    refused, and an edit that leaves some drops them.
- FreeInkUI's `text-area` assumes one source byte per visible character, so it
  can't hide markers. The editor uses its own `StyledTextArea` in
  `src/activities/pim/`, which lays out and draws styled runs.
- `lib/PimUi` `PimStyledDoc.h` holds the body being edited (in PSRAM, up to
  `kStyledBodyMax`, 900 KiB, under the store's 1 MiB `kEntryMaxSize`), a table of
  line starts, the caret and the selection. It turns keys into the
  `PimStyledEdit.h` edits and the line buttons into marker changes.

**Keeping long bodies responsive:** each key press edits one line, re-reads
the line table from that line down (a `memchr` and a fence check per line;
lines are not parsed), and lays out only the lines on screen; lines above the edit
keep their layout. Only the band from the first changed row to the bottom of
the screen is pushed (D7), so the keyboard's key highlight goes with it. A
scroll, a selection or a new box pushes from the top of the text area down;
the first draw pushes the whole screen. Checked in the
emulator with a 100 KB note: typing at the end pushed only a band.

- **Why:** the owner wants bold, italic and underline to look formatted while
  editing, not only when viewing. Keeping Markdown underneath keeps files,
  export and Joplin sync unchanged. Underline uses `<u>` because standard
  Markdown has no underline and Joplin shows `<u>`.
- **Alternative rejected:** storing rich text and converting to Markdown on
  export. Every sync and import path would then need a converter.

### D11. The editor screen and keyboard

**Where the editor is used (7.2, owner choices 2026-12-10):**
- New and Quick note open `PimEditorActivity` in Body mode. On OK the first
  line that isn't blank gives the title: its visible text, trimmed, cut at a
  word if over 60 bytes. The body is the text after that line, or the whole
  text if the title was cut (`lib/PimUi` `PimNoteEdit.h` `noteFromEditor`).
  An empty title creates nothing; cancelling creates nothing.
- Tapping a note's body, or Details > Note text, opens Body mode on the whole
  body. Tapping the title, or Details > Title, opens Title mode: one line of
  plain text, with no Enter key and no formatting row (`kTitleEditMax`; an
  emptied title keeps the old one). The 3.5 plain-text editing and Add a line
  are gone.
- Lists work as in a word processor: Enter in a list item starts the next
  item (same bullet, next number, an unticked box); Enter in an empty item
  ends the list; Backspace at the start of an item removes its marker first.
- Why not FreeInkUI's `text-area`: it can't hide markers (above), it measures
  a line's prefix once per character, it has no tap-to-position mapping, and
  it shows the cursor at a soft wrap at the end of the earlier line.
- Known limits: caret placement is left-to-right only, so right-to-left text
  (Hebrew and Arabic layouts) gets wrong caret positions, as in the note
  view. Dragging a selection's ends could not be checked in the emulator (its
  driver has no drag); it needs a device check.

`PimEditorActivity` is modelled on `KeyboardEntryActivity`. It drives the
keyboard with its own `fui::Frame` and `TouchHoldRouter`, because the keyboard
needs the same tap and long-press routing (alternate characters on a long
press; key repeat on hold is not built yet); the contributor guide names this as the one allowed
exception.

**Layout, top to bottom (Body mode; Title mode has only the text and keys):**
- the text area, on dotted rules;
- a 48 px formatting row (Bold, Italic, Underline, Bulleted list, Checkbox,
  Heading; six equal buttons, 80 px at 480 px wide). A button is drawn filled when its style or line
  kind applies at the caret or to the selection, or is pending. Heading cycles
  H1, H2, H3, plain;
- a 64 px suggestion bar (three 160 px cells; D12); a long word shrinks to 12 pt, then the 10 pt UI font, and only then loses its start, as in "…ponsibilities", because the end tells similar words apart (owner, 2026-12-11, after "Challeng…" hid challenging and challenged). Its space was kept from
  7.2, before suggestions existed, so the layout didn't move (owner's choice);
- the keyboard.

**Selecting:** a long press (500 ms, within 16 px) selects a word, shown in
white on black with a small handle under each end; the lift after it is not a
tap. A touch that starts on a handle drags that end, 24 px above the finger
so the text stays visible. `MappedInputManager::wasScreenLongPress` isn't
used: it suppresses the rest of the contact, which the drag needs.

**Typing aids:**
- auto-capitalise and double-space full stop run in the editor's key handler
  (D12). Auto-capitalise turns Shift on where the next letter starts the
  field, a line or a sentence, and turns off only a shift it turned on.
  Double space replaces the first space with ". ". Both follow the Typing
  settings;
- Title mode (one line) has the suggestion bar too. Every organiser text
  field uses it except search and the typed dates, which keep CrossPoint's
  keyboard (owner's choice, 2026-12-11: all organiser fields get the aids).
  Phone numbers, email addresses and postcodes turn the aids off;
- with a Bluetooth keyboard (SDK `BleKeyboardHost`, if hardware check 1.2
  passes), the on-screen keyboard is hidden, landscape is offered, Tab
  accepts the first suggestion, Shift with the arrows selects, and Ctrl+B,
  Ctrl+I and Ctrl+U apply styles. The formatting row stays visible.

### D12. Word suggestions from three sources

The `lib/PimUi` suggester takes the word being typed and returns up to three
words. It starts from the second letter.

**Sources, in order:**

1. **The user's words.** These are a sorted list of words with use counts, held
   in PSRAM and kept as a store record (settings area 10), so they are backed
   up and synced. On each save of a non-private item, words that are new in
   that version add 1 to their count. Words are not counted again just because
   they appear in a saved body. A notebook name counts when it is made or
   renamed. A copy (a changed occurrence of a repeating event, New from a
   template) counts only the words it adds to its source.
   - **A word** is 2–40 bytes of letters, inner apostrophes and non-ASCII
     bytes, with at least one letter and no digits. Link targets and
     `<autolinks>` are skipped (`<u>` and `</u>` are not autolinks).
   - **Spelling:** a word seen in lower case is kept in lower case; one only
     ever seen capitalised ("Kieran") keeps its capital.
   - **Size:** at most 3000 words. When full, a new word replaces the least
     used one only if that was used once, so words in use stay.
   - **Saving:** each write is the whole record, typically about 40 KB and
     at most about 150 KB (3000 words of 40 bytes), and the log grows by that
     much until a later boot compacts it. So the list changes in memory and
     is written at most every 5 minutes, and always before sleep, before the
     firmware restarts itself, before USB drive mode gives the card to a
     computer, and before a firmware install's backup (owner's choice,
     2026-12-11). A crash or a flat battery can lose the last few minutes'
     words. Forgetting a word writes at once.
   - **Removing:** Organiser Settings > Typing (since D37: Settings > System > Typing) > Learned words lists the words
     with their counts; tapping one asks, then forgets it (owner's choice,
     2026-12-11: a list in Settings rather than holding a suggestion).
   - **Words already on the card** before 7.4 are not learned: a save counts
     only the words it adds, and nothing scans the store.
2. **The common-words list.** This is a file on the SD card, one per language
   (`/CrossPDA/words/en-GB.txt`, `en-US.txt`), sorted, with `word<TAB>frequency`
   lines.
   - **Source:** the files are generated on the PC by
     `tools/words/make_word_lists.py` (7.3; its README has the commands). They
     are not kept in the repository (owner's choice, 2026-12-11): about 1.2 MB
     each, and share-alike.
   - **Contents (7.3):** SCOWLv2 size 60 (owner's choice: SCOWL's checked
     default; about 90,200 British and 90,300 American words), variant level
     1, without most possessives, SCOWL's special categories (Roman
     numerals, programmers' slang) and words SCOWL marks as vulgar or
     offensive. Contractions and names stay.
   - **Format:** UTF-8, LF, no header; the frequency is wordfreq's Zipf value
     times 100, rounded (0-800; 0 = no count, and 0 for a capitalised word
     whose lowercase form is listed, as wordfreq ignores case). Lines are
     sorted by the word
     with only `A`-`Z` folded to `a`-`z`, then by its bytes, so the
     firmware's search folds ASCII only.
   - **SCOWL** decides which words are valid British or American spellings.
   - **wordfreq** supplies how common each word is, and its English frequencies
     are shared by both files.
   - A `/CrossPDA/words/LICENSES.txt` notice ships with the files: SCOWL's
     permissive licence, and wordfreq's CC BY-SA 4.0 with attribution. The
     share-alike term covers only the generated list files, not the firmware.
   - Other languages need only another generated file.
   - A query binary-searches the sorted file with 128-byte reads (about 20
     for a 1.2 MB file), then reads the prefix's lines (at most 4000 lines,
     about 40 KB for a common two-letter prefix) and keeps the three most
     frequent words. (7.4 changed this from a two-letter prefix table built at
     load: the search needs no memory between queries and no rebuild when a
     file is replaced.)
   - The Typing settings choose the list (area 7); the choice offers up to 8
     `.txt` files in `/CrossPDA/words/` with valid names (area 7 tag 1),
     except `LICENSES.txt`.
   - The file, and the dictionary below, are looked for again each time an
     editor opens, so a list copied or an index built meanwhile is used.
3. **StarDict headwords.** The reader's chosen dictionary's sorted `.idx` is
   searched with its `.qidx` samples (`Dictionary::forEachHeadwordWithPrefix`):
   up to one sample interval (256 entries) to reach the prefix, then at most
   48 matching headwords. A dictionary whose index isn't built yet is
   skipped, so typing never waits for indexing. Phrases and headwords with
   digits or symbols are skipped. These have no frequency, so shorter words
   come first. The dictionary is read only when the other two sources give
   fewer than three different words.

**Merging results:**
- The sources are merged in that order and de-duplicated ignoring case.
- A suggestion copies the typed capitalisation ("Gr" suggests "Gravel").

**When:** the words are looked up once typing pauses for 250 ms, so the card
reads never delay a key; a bar tap before then is ignored, as the bar shows
words for older text. With the caret inside a word the bar is empty (owner's
choice, 2026-12-11), since a suggestion would leave the word's end behind it.

**Settings:** the Typing page in Organiser Settings (owner's choice,
2026-12-11; since D37 opened from Settings > System) holds Word list (default English (UK)), Auto-capitalise and
Double-space full stop (both on by default), and Learned words. They are kept
in settings area 7.

- **Why:** word lists stay on the SD card, so they cost no program space, and
  adding a language means copying a file. Reading only the prefix's lines keeps
  memory use flat.

### D13. Settings are store records

All CrossPDA settings live in a few settings records, one per area: home and
timeline, navigation and buttons, appearance and formats, calendar views, new items
(the templates notebook, D35 (superseded by D40, owner 2026-12-14: templates removed; area 9 tag 1 reserved)), weather, clock, security and typing. They are read into a `PimSettings` struct at boot and
written back on change (core task 4.7).

- **Why:** settings survive flashing and clearing `/.crosspoint/`, and are
  included in backups and sync (`firmware-updates`, `pim-store`).
- **Where they are changed:** an organiser Settings screen, opened from the
  Launcher's Settings tile, with a Buttons page; its Templates row opens
  the notebook picker (D35; the row is superseded by D40, owner
  2026-12-14: templates removed). Its last row opened
  CrossPoint's settings, which keep 12/24-hour time and everything for the
  reader. CrossPoint's settings screens are not changed (a non-goal), so
  they don't link back, and Back there goes Home. Replaced by one Settings
  in the organiser's look (D37, group 16). Choices are shown in
  CrossPoint's option popup. "Full refresh after" offers 5, 10, 15, 20, 30
  or 50 changes; another stored value shows as the nearest choice.

### D14. Weather

**Fetching:**
- `HttpDownloader` makes the requests. Each place gets one Open-Meteo
  `/v1/forecast` request with these parameters:
  - `latitude` and `longitude`, rounded to 2 decimal places;
  - the hourly and daily fields listed below;
  - `forecast_days=7`;
  - `timezone=auto` and `timeformat=unixtime` (text times would be an hour
    out after a daylight-saving change).
- `HttpDownloader` hands the body over in chunks, which ArduinoJson cannot
  take one at a time, so the body (about 15 KB for 7 days, capped) is kept in
  PSRAM and then parsed with an ArduinoJson filter, so only the needed arrays
  are kept.
- The fields requested are:
  - **hourly:** `temperature_2m`, `apparent_temperature`, `weather_code`, `is_day`,
    `precipitation_probability`, `precipitation`, `wind_speed_10m`,
    `wind_direction_10m`, `wind_gusts_10m`, `uv_index`, `pressure_msl`,
    `relative_humidity_2m`, `dew_point_2m`, `visibility` and `cloud_cover`;
  - **daily:** `weather_code`, `temperature_2m_max`, `temperature_2m_min`,
    `precipitation_probability_max`, `precipitation_sum`, `wind_speed_10m_max`,
    `wind_gusts_10m_max`, `wind_direction_10m_dominant`, `uv_index_max`,
    `sunrise` and `sunset`.

  These field names match the requests in the owner's BigWeather, which already
  work, plus the extras the spec asks for. All "now" values come from the hourly
  arrays (nearest hour), so no `current` block is requested.
- Place search uses Open-Meteo's geocoding API.
- With the Device source, the fetch happens on the way into sleep (owner,
  2026-12-12), after CrossPoint's own sleep-time sync, on the same task, so
  nothing else uses Wi-Fi at the same time. It uses CrossPoint's sleep join
  (a saved network in range, 20% battery or more), is limited to 20
  seconds, join included, and Wi-Fi is turned off with the rest of sleep.
- **As built (9.2, 2026-12-12):** `src/activities/pim/PimWeatherFetch.*`
  and `WeatherPlacesScreen.*` (search, saved places, Update; since 9.3
  reached from the Weather settings page and the Weather app's place chip). Settings in area 5 (source, stale hours, places,
  default place, the two thresholds, units; all synced). Update and place
  search run on a worker task (16 KB stack) only while that screen is open;
  leaving it cancels the job and waits 2 s, and sleep cancels it and waits
  5 s, making no requests if it is still running. A job still running when
  a wait ends leaves Wi-Fi on for sleep or the next Wi-Fi screen. The join
  loop is shared as `savedwifi::join(expired)` (defined in `main.cpp`,
  where it costs X4/X3 less), and `HttpDownloader::fetchUrl`'s
  `FetchOptions` gained `shouldAbort` and `timeoutMs`; together +68 B on
  X4/X3. A Wi-Fi scan, a DNS lookup and a TCP connect are not cancellable,
  so one request can pass the 20 s limit; the device check (9.4) measures
  it. With the clock unset the join syncs it; a forecast fetched before
  then has an unknown age and counts as stale.

**Caching:**
- Forecasts are cached per place in a compact binary file under
  `/CrossPDA/cache/weather/`.
- The cache is **not** in the store, so it is not synced or backed up and is
  safe to delete. Hub-delivered forecasts later land in the same cache.

**Using the forecast:** quick answers, the nearest-hour reading, day headers and
rain warnings are all worked out in `lib/PimUi` from the cached arrays.

- **As built (9.1, 2026-12-11):** `lib/PimUi` `PimWeather.*` (17 PC tests on
  hand-made responses in `test/pim_ui/weather/`; no network here).
  `parseForecast(json, length, …)` keeps metric values in fixed point
  (24 B an hour), with ArduinoJson's memory in PSRAM: 51 KB peak for a
  15 KB, 7-day reply on the PC (device figure: 9.4). Daily dates are
  rounded to the nearest day so a daylight-saving change cannot repeat one.
  Rain amounts and chances cover the hour before each reading, so rain
  times are moved an hour earlier. Today's high is the daily maximum. The
  cache (`w_<lat>_<lon>.bin`, by rounded position, so Current and renamed
  places work) has a 36 B header and fixed records, and any layout change
  takes a new version (docs/pim-record-format.md). Owner choices
  (2026-12-11): outdoor means the event has a location; the warning
  threshold and the quick answers' wet-hour threshold are separate
  settings; 7 days; hours in the device's zone for every place, so a
  far-away place's day summary may be a day off. `PimWeather.cpp` is built
  only with `CROSSPDA_PIM` (or on the PC): unguarded, the linker kept its
  ArduinoJson copies and X4/X3 grew 752 B.

- **As built (9.3, 2026-12-12):** the Weather app (`WeatherScreen`,
  Launcher > Weather): Today (now and quick answers), Day (48 hours), Week
  (7 days; a day opens its hours), Details (an hour opens them); the title
  chip switches place and starts on the default each time. Rows are laid
  out in fixed columns measured from the widest values (all weekday names,
  "-12°/-15°", three-digit °F); the rain amount goes first if they don't
  fit. Weather symbols and detail marks are 26 Lucide icons
  (`PimWeatherIcons.h`, defined once in `PimWeatherShared.cpp`). Weather
  also shows on Calendar day headers (the day's number is kept when the
  weekday doesn't fit), Week boxes, the event view (when the location
  matches a saved place's name, ignoring case; rain % from the hour before
  the start, as the warnings use) and Today: a Weather widget (place,
  temperature, age, the rain answer, then the rain warnings, which the
  spec lists as a separate widget; owner kept them together) and weather
  on timeline day headers (Today > Timeline > Weather). Settings >
  Organiser > Weather: default place, Weather On/Off (a Hub or Both value
  is kept), Refresh Frequency, the two thresholds, units. Rain wording
  (owner): "Dry", "Rain from 10:00", "Rain from 15:00 until 19:00", on the
  hour. Six labels reach X4/X3 (+512 B); the owner raised the small-device
  budget to 4 KB. `test/pim_ui/weather/make_cache.py` writes a saved place
  and a made-up forecast into an emulator card (Wi-Fi isn't emulated).

### D15. Waking for alarms and timers

A scheduler works out the next due time from:
- event alarms;
- the alarm clock;
- running timers;
- snoozes.

It arms a wake before every deep sleep.

**Choosing a wake method:** hardware check 1.1 chooses between two methods:
- **BM8563 alarm interrupt**, if its INT pin reaches a GPIO that can wake the
  chip. This is exact and is preferred.
- **The ESP32-S3's own sleep timer, in hops**, otherwise. Its internal clock can
  drift by a few percent, so the device:
  - sleeps for 90% of the time remaining;
  - wakes and re-reads the BM8563;
  - repeats until less than a minute remains, then sleeps the rest.

  Wakes grow fewer as the due time nears; an 8-hour wait takes 4 hops (7.2 h,
  43 min, 4.3 min, 29 s), about one more for each tenfold longer wait.

**Hop wakes stay invisible:** the boot path in `main.cpp` reads the wake cause.
A hop wake that is not yet due re-arms and sleeps again without drawing or
turning on the light.

**When something is due:** the notice screen is pushed at boot. The frontlight
flashes through `HalFrontlight` if the user has enabled flashing. Undismissed
notices are kept in a state record for the Now block.

**Stopwatch:** stores its start time and needs no wakes.

- **Alternative rejected:** staying awake in light sleep while a timer runs. It
  is simpler, but drains the battery during long timers.

- **As built (10.2, 2026-12-12):** the Clock app (`ClockScreen`, Launcher >
  Clock): World, Stopwatch, Timer and Alarms views behind icon tabs.
  Settings area 6 holds world places, alarms and recent timer lengths; area
  11 holds the running state (stopwatch, laps, timer, snooze) and is kept on
  this device. Owner choices: a Custom timer length (hours, then minutes)
  after the presets; snooze 5 minutes; alarm times in 5-minute steps; due
  notices (Done, +5 min or Snooze) shown on any organiser screen while
  awake, by `PimScreen::checkClockDue()` once a second, never over an open
  popup; the large digit font (D20). The status strip's alarm mark shows
  while an alarm is on or a timer is running. Running numbers push only
  their area each second, with their own counter (a whole-screen clean
  after 120). Waking from sleep is 10.3/10.4.

- **As built (10.3, 2026-12-12):** `lib/PimUi` `PimWake.*`: `nextWake()`
  takes the earliest of event alarms, the alarm clock, the timer and the
  snooze; `planSleep()`/`nextHop()` give the hop plan (90% of the time left,
  the rest under a minute; ±5% drift overshoots at most 3 s). With nothing
  due within 7 days it plans a silent recheck. Event alarms search only
  events that have alarms (`ItemSummary::kAlarms`, derived at load), honour
  the event's zone, count all-day alarms from 00:00, and ring at most 28
  days early (owner). Notified cursors live in `PimService`; while awake
  they follow the clock, so an alarm time already past when an event is
  saved never rings. For 10.4: `PimService::seedCursors(sleepStartMs)`
  after a timed wake rings alarms missed while asleep, once (a repeating
  alarm only its latest time; at most 5 event alarms). Keep the sleep start
  and the `WakeTarget` in RTC memory with a magic number; a hop wake runs
  `planSleep` before the SD card or store, and only a due recheck opens the
  store. Late notices still need "N minutes late" (pim-clock spec). The
  notice is a popup with Done and Snooze (specs amended); one snooze slot
  serves events and alarms.

- **As built (10.4, 2026-12-23, firmware side; device check pending):** the
  wake method is the ESP32-S3 sleep timer in hops (owner, 2026-12-23). The
  SDK documents no GPIO wired to the BM8563's INT pin, so the RTC alarm
  isn't used, and no separate `spike/wake-timer` firmware was made: the
  owner's 10.4 device test also answers `core-data-model` check 1.1.
  `PimWake.*` gains `WakeRtc` (magic, FNV check, sleep start, seed, target,
  RTC offset, timer flag, hop count), `sleepSeedMs()`, `timerSleepMs()`,
  `timerWakeStep()` and `formatLate()`; `src/activities/pim/PimWakeBoot.*`
  keeps the record in `RTC_DATA_ATTR` memory (zeroed at power-on and after
  a crash) and is called from `main.cpp`:
  - `enterDeepSleep()`: `pim_wake::noteSleep()` next to the lock's
    `noteSleep()` saves the sleep start, `PimService::nextWake()`, the seed
    and the RTC offset; `armTimer()` arms `esp_sleep_enable_timer_wakeup`
    just before `startDeepSleep()`, alongside the power button (the SDK
    arms ext1 and clears no other wake source). A closed store, or a
    BM8563 that can't be read, arms no timer: the power button alone wakes.
  - The seed is the earliest of the sleep start and the shown-alarm
    cursors. Those only move on organiser screens, so an alarm that fell
    due while a book was open rings at once after sleeping, not never.
  - Two clocks: the plan uses the trusted system clock, which SNTP
    (`trustedtime::startSync`/`syncNow`) can move without writing the
    BM8563; only `HalClock::syncFromNTP` (Clock sync, Wi-Fi selection)
    writes it, and there is no hand-set clock screen. So the record keeps
    trusted minus BM8563 at sleep and hops add it to a fresh BM8563 read
    (`HalClock::utcNow`, PIM-only). A hop clock up to 5 s behind the sleep
    start is accepted; further behind, or unread, boots and still rings
    late alarms from the record.
  - Boot, right after `halClock.begin()`: a timer wake (deep-sleep reset,
    timer cause) runs `timerWakeStep()`. A hop not yet due arms the next
    timer and sleeps before the SD card, display or light start. A due
    recheck (not in recovery or after a panic) opens the store after
    `trustedtime::init()`, seeds the cursors, plans again and sleeps unseen
    unless something is due; its lock check then runs as an early open. A
    due wake boots like a sleep wake (no splash, lock on wake applies) and
    opens Home, not the book (also after the PIN), since notices show on
    organiser screens.
  - Every store open at boot (early for the lock, or after the first
    frame) calls `seedFromSleep()`, so alarms that fell due while asleep
    ring late, once, also after a power-button wake (spec "Late notices").
    Power-button wakes rejected by the hold check re-arm the timer.
  - Guards: no timer under 1 s; at most 32 silent hops in a row, then a
    visible boot; a record failing its check gives a normal boot.
  - `LockRtc.savedAtMs` and `WakeRtc.sleepStart` both hold the sleep start:
    the lock record is `RTC_NOINIT_ATTR` so a restart can't skip the lock
    or end a PIN wait, while the wake record must not survive a restart.
  - The ESP calls stay in `PimWakeBoot`, not a `HalGPIO` timer wake reason
    or a `HalPowerManager` arming call, so CrossPoint's shared code and the
    X4 build are unchanged.
  - Notices shown a minute or more late add " · 20 min late"
    (`STR_PIM_LATE_FORMAT`, cut between characters). "Flash light for
    alarms" (Settings, Organiser, shown only with a frontlight; area 6 tag
    4, default Off) gives three short flashes once the notice is on the
    panel, then the light as it was.
  - Non-goals: the Picco's USB-hold sleep uses the timer itself, and the
    Xteink C3 boards' sleep is a battery power-off, so timer wakes don't
    apply there (the organiser is built only for the X4 Pro today).
  - Not built: after a minute untouched the device doesn't sleep early,
    and an undismissed notice isn't kept for the Agenda's Now block (no
    store of undismissed notices exists yet); the user's sleep timeout
    applies and the notice is gone after the next sleep.

### D16. Lock, PIN and private items

- **The PIN** is stored as a salted PBKDF2-SHA256 hash (mbedTLS) in the security
  settings record.
- **Lock on wake:** before deep sleep, the device stores the sleep time. On wake,
  the boot path compares it with the clock and shows the PIN pad before any PIM
  screen when the lock rule applies. Alarm notices draw over the lock screen and
  show only their label.
- **Owner information** is drawn over every sleep screen mode by
  `SleepActivity`.
- **Private visibility** is a flag in RAM, so deep sleep clears it by itself.

- **As built (11.1, 2026-12-12):** `lib/PimUi` `PimPin.*`: PBKDF2-HMAC-SHA256,
  10,000 iterations (capped at 100,000 on read), 16-byte salt, stored with
  its count in area 7 tag 4 (52 bytes); mbedTLS on the device, a portable
  SHA-256 for the PC tests and the emulator (whose mbedTLS stand-in has no
  PBKDF2). The hash time is logged, not yet measured on the S3. An
  unreadable PIN field is kept and counts as a PIN (fails closed), and can
  be replaced without the old PIN. PIN 4-8 digits; after 5 wrong tries a
  wait of 30 s doubling to 5 min (`pinWaitMs`; owner: to survive sleep with
  11.2's lock). Hiding is one filter in `PimStore` (`Hidden::Skip` for what
  the UI shows, `Hidden::Include` for writes and maintenance); a changed
  occurrence follows its series. Owner choices: with no PIN, private items
  show; new subtasks of a private task are private; clear PIN pad titles
  (Current PIN, New PIN, Confirm, "PINs don't match"). No Quick Resume
  sleep frame is saved while a private record may be on screen.

- **As built (11.2, 2026-12-12):** lock on wake (Off, Always, or after 1 min
  to 4 h asleep; area 7 tags 5-6) covers the whole device and only applies
  with a readable PIN. `LockRtc` (20 bytes, `RTC_NOINIT_ATTR`, magic and
  range checked) keeps the sleep start, the locked and armed flags and the
  wrong-PIN wait across sleep and restarts; the rules are pure functions in
  `lib/PimUi` `PimWakeLock.*`. An invalid record on a cold boot locks (fails
  closed); an unknown clock locks. The PIN pad is the first screen, with no
  Back, app strip, control centre or Home, and shows the owner information;
  status marks are hidden. Notices show over it: alarm-clock labels and
  timers as usual, event alarms by time only, and a snooze from an event
  saves no title. Unlocking opens the book or Home and leaves private items
  hidden. With a lock armed no Quick Resume frame is kept. Owner
  information (area 7 tag 7, 64 bytes) is drawn in a small box at the
  bottom centre of every sleep screen (owner). A store that will not open
  (no card, panic) cannot be locked; the flag stays for the next boot.
  Power loss clears the wrong-PIN wait. For 10.4: hop wakes must not call
  `noteSleep()` (it resets the sleep start) or show the lock, and a timer
  wake counts as a sleep wake.

### D17. Imports run in a progress screen

Importers in `lib/PimUi` parse line by line (vCard 3 and 4, the iCalendar subset
of `pim-recurrence`, Joplin front matter) and write to the store in batches.

**Matching items already imported:**
- At the start of an import, the importer builds a map in PSRAM from source
  reference to item ID, taken from the store's in-memory index.
- Re-imports then update matched items instead of duplicating them.

The progress screen stays in front while it runs, so nothing else changes the
store during an import.

- **As built (12.1, 2026-12-21):** `lib/PimUi` `PimImport.h` (`Importer`:
  `beginFile`, `feed` chunks or `line`, `endFile`, `counts`), with one parser
  per format. Source kind Import; the reference is the UID, else the full SD
  path plus the name (`#2` only for a repeated name in one file), or the
  export-relative path for Joplin. A 64-bit hash of the file-side item is kept
  in source field tag 36 (`docs/pim-record-format.md`), so a re-import of an
  unchanged item writes nothing and device edits stay; a changed item is
  updated from the file. The store's in-memory index has no source fields, so
  the reference map is built by reading each candidate item once at the start,
  and items are saved one at a time (the store has no batch API). Lines are
  capped at 64 KB and Joplin bodies at 256 KB; over a cap the item is skipped
  (pictures excepted). UTC UNTIL/EXDATE are converted to the event's zone.
  Not imported: RECURRENCE-ID overrides (skipped), to-do alarms, original
  created/changed times; Windows zone names stay floating.
- **As built (12.2, 2026-12-21):** Settings, Organiser, Import opens the Files
  browser in an import mode (folders plus `.vcf`/`.vcard`/`.ics`; hidden
  folders and `/CrossPDA` left out). A file imports at once; "Import this
  folder" imports the folder as a Joplin export (`.md` below it, `_resources`
  skipped, 16 levels at most; deeper folders report unread files).
  `src/activities/pim/PimTransfer` runs it on the loop task under the render
  lock with a GUI popup ("Importing: N", redrawn at most once a second;
  the task watchdog is reset on each step), streaming 4 KB pieces through one
  PSRAM buffer (`lib/PimUi` `PimImportFiles`). The summary popup lists added,
  updated, unchanged and skipped, plus failed saves and unread files. Word
  learning stays on during imports (each save is learnt as usual).

### D18. Highlights to Notes

> **Superseded in part by D40 (owner, 2026-12-14):** "Send to Notes" becomes Share, Note in the book's selection popup; the one-note-per-book mode returns as the Organiser setting "Highlights to Notebook" (undoing D39's removal); clippings are replaced by Highlights.

`EpubReaderActivity`'s highlight menu, next to the existing `ClippingStore`
save, gains "Send to Notes".
- It calls the store directly.
- In one-note-per-book mode, the book's note is found by its source reference
  (the book path) and the highlight is appended.
- The reader stays on the same page, because nothing is pushed.

This is the only edit to the reader apart from the status strip.

- **As built (13.1, 2026-12-12):** a 4th selection button, "Notes", after
  Lookup, Clip and Bookmark (touch only; the button Confirm still means Clip),
  under `CROSSPDA_PIM`. It does not also save a clipping. One note per book
  (default): titled with the book (the file name if the book has none), a
  first line `*Book* — Author`, then each highlight as `> quote` lines, a
  blank line and `*Chapter*`, every time (owner). Entries are added in the
  order sent, not book order (positions would need storing). The book's note
  is found by its title and source reference (the book path), so renaming it,
  or moving the book, starts a new note. One note per highlight: titled with
  the quote's first line, with the book line after the quote. Book text is
  escaped; book, author and chapter are cleaned of extra spaces. The source
  is kind Book with "Title — Author"; such notes teach the keyboard no
  words. Hidden private notes are never written to. Settings: Organiser page,
  "Highlights to Notes" and "Notebook for highlights" (area 9 tags 2-3). The
  device viewer shows `>` as text; Joplin shows a quote.

### D19. Time zones without touching the global TZ

The world clock and event time zones use the `src/util/Timezones.cpp` table's
POSIX rules. A small evaluator in `lib/PimUi` applies those rules, tested on the
PC against known daylight-saving dates.

- **Why:** switching newlib's global `TZ` per row would race with other tasks
  that format times.
- **As built (10.1, 2026-12-12):** `lib/PimUi` `PimTimeZone.*`:
  `parsePosixZone`, `zoneOffsetAt` and `ZoneTime` (a `LocalTime`), with no
  heap. A local time that happens twice gives the first (summer) one; one
  that is skipped moves on by the gap. PC tests read every zone from
  `Timezones.cpp` and compare it with the C library every half hour of
  2026-2027 (no differences), plus known changes, Jerusalem's `/26` and
  negative rule times.
- **As built (10.2, 2026-12-12):** the device zone is a `ZoneTime` built
  from `timezones::activeRule()` (the rule `applyToClock()` sets, including
  forced DST), in `src/activities/pim/PimDeviceTime.*`. All organiser times
  (PimService, Today, Trash, notes, weather) use it instead of the global
  TZ. World clock places are stored as table indexes, like CrossPoint's own
  zone setting (the table is append-only).
- **As built (10.3, 2026-12-12):** `lib/PimUi` `PimIanaZones.*` maps 238
  IANA names (cities and common aliases) to table indexes, sorted, binary
  search; unknown names are floating. Regenerate with
  `test/pim_ui/clock/make_iana_map.py`. An opt-in test
  (`PIM_TZDATA_CHECK=1`) compares each name with the host's zoneinfo through
  2026-2027; it is off by default because CI tzdata updates would fail
  unrelated changes. Vancouver, Edmonton, Winnipeg, Almaty and Chisinau are
  left floating: tzdata 2026f has them leaving the table's rules (Vancouver
  stays at UTC-7 from November 2026), so CrossPoint's "Los Angeles /
  Vancouver", "Denver / Edmonton" and "Chicago / Winnipeg" entries are out
  of date upstream. The table is append-only and shared with CrossPoint's
  clock setting, so it is not changed here.
- **Owner (2026-12-12):** zoned events are shown in this device's time
  everywhere (calendar, Today, event view), as phones do: task 10.5.
- **As built (10.5, 2026-12-12):** `lib/PimUi` `PimEventTime.*`:
  `EventTimes` (device time plus up to 4 parsed zones, on the stack) and
  `deviceOccurrences()`, which reads 2 extra days either side, moves zoned
  occurrences to device dates and minutes, and is the one path for the
  calendar, timeline, Today, rain warnings and alarm start times. The store
  keeps each event's zone as a slot into an in-memory list of zone names
  (in the summary's padding, so `ItemSummary` stays 136 B; nothing new on
  the card). Occurrences carry their own-zone date, and views open events
  with it, so "only this date" edits hit the stored date even when two
  occurrences share a device day. An end at device midnight becomes 23:59.
  The zone line and zone-named menus show only when the device's time
  differs. Editing stays in the event's own zone (both reviews agreed): it
  stores what the user picks, keeps repeating series right across both
  zones' clock changes, and matches phone calendars; Today and Tomorrow
  count from today in the event's zone.

### D20. Fonts

- PIM screens use the built-in **Noto Sans**: regular and bold 14-18 px for text
  and titles, and Ubuntu 10-12 for small labels in the status strip and the
  calendar grid.
- A single extra large Noto Sans font of digits and a few symbols (`0-9 : . ° -
  %`), about 64 px, is generated for the clock, timer and weather temperature.
  It costs a few KB.
- **As built (10.2, 2026-12-12):** `notosans_digits_bold.h`, Noto Sans Bold
  31 pt (about 64 px), 14 glyphs (digits, `: . -`, space), 1.4 KB, organiser
  builds only (`CLOCK_DIGITS_FONT_ID`). `°` and `%` were left out until
  weather uses it.

- **Why:** both families are openly licensed and already in flash, so text costs
  no program space. This settles the font question left open earlier.

### D21. Program-space budget

The roughly 1.19 MB that is free is split three ways:
- **about 150 KB** for the store (`core-data-model`);
- **about 700 KB** for this change;
- **at least 300 KB** kept free for upstream growth and later steps.

A build check reads PlatformIO's size report and fails when the app slot passes
95%.

If the budget runs short, unused CrossPoint features are compiled out of the
x4pro build first. Changing partitions is limited by the `firmware-updates`
requirement that the NVS area and first app area stay in place.

### D22. Calendar views are modules behind one interface

Each calendar view is a class implementing one `CalendarView` interface, which
says:
- its name and its icon for the view row;
- the date range it shows around a given date;
- its step for Left and Right (a day, a week or a month);
- how to lay out a range's entries in the content area;
- what a tap hits: a date, a time, or an entry.

A shared `CalendarDataSource` builds each day's entries once for the visible
range and hands the same lists to whichever view is active. The entries are:
- event occurrences (task 6.2);
- birthdays and anniversaries;
- tasks due that day, and floating tasks carried forward (since D36: one
  mode at a time, and every undone task carried).

The views are listed in one registry table. The view row, the "which views and
in what order" setting, and Left/Right stepping are all built from that table.
Layout lives in `lib/PimUi` and is tested on the PC; the screen only draws the
boxes it returns.

**As built (4.1):** `lib/PimUi` `PimCalendar.*`. A view gives its id, the
range it shows around a date and its step. Layout, tap handling, and the
name for the view row were added later: the layout and taps in 4.2-4.4;
the Calendar screen (4.5) maps each id to its view-row name, and the
views have no icons.
The Week grid and Week boxes views share one class (see 4.3). The views are
constant objects (no virtual destructor, no static constructor), so builds
without the organiser don't keep them.

(Since D36 a build runs either the event query and the birthday pass, or
the task query, by mode, and takes no notebook.) The data source builds at
most six weeks, in three store queries: one
`eventOccurrences()` call, one `PimStore::tasksDueBetween()` call, and one
pass over the items for birthdays and anniversaries. It runs on the loop
task; the screen must hold RenderLock while it rebuilds, because the
render task reads the entries. Its entry list is kept between builds, so a
rebuild of the same size allocates nothing. Private records (Show..., 4.6)
are to be filtered here, once, not in each view.

- **Tasks.** Each dated task shows on its due date, done or not. A
  repeating task shows on each rule date after the last one handled, but
  before today only on the latest missed date, as the Tasks list does (spec
  pim-recurrence). Its dates are never shown done.
- **Floating tasks (owner, 2026-12-08; widened to every task in Tasks
  mode by D36).** An undone floating task due
  earlier shows on its own date and on today, marked with its date, and not
  on the days between. The owner chose this Palm Date Book rule over every
  day from the due date, to keep Week and Month views clear. The store's
  rule that the task "counts as due on every day" (core-data-model
  pim-items) still holds for `tasksDueOn()` and the Tasks list.
- **Birthdays and anniversaries** come from the item summary, which now
  keeps them as month and day, so no contact is read from the SD card. This
  grows each summary by 8 bytes (4 of them padding), about 40 KB of PSRAM
  for 5,000 items. They show every year, also before the year given; 29
  February shows on the 28th in other years.
- **Order.** A multi-day event is untimed on every day it covers but keeps
  its times. (Since D36 the modes don't mix; see D36.) Entries come untimed first (events, birthdays and
  anniversaries, carried tasks, other tasks), then timed events by start.
- **Marks.** A row is marked when the item has a body or attached items
  (`PimStore::hasAttached()`, which allocates nothing). Birthday rows are
  marked by the contact's card.
- **Week number:** the ISO number of the week holding the shown week's
  fourth day.
- **Timeline (8.1)** can use `tasksDueBetween()` and the summary dates; D9's
  "due-date and birthday indexes" are these scans until measured otherwise.

**As built (4.2), layout:** each view's `layout()` fills a `CalendarLayout`
with `CalendarBox`es in drawing order: day headers, untimed entry rows,
hour lines, then event blocks, each with its date, time or entry index.
`calendarHit()` gives the last box drawn under a tap, so a block wins over
the hour line under it; the screen needs one tap area for the whole
content (HANDOVER "tap areas"), however many boxes there are. The screen
draws boxes by kind, from `entries(date)[entry]` for entry rows and
blocks, and sets the row and hour heights (at least 48 px, from the
density) and the label width from its font.

Part of a view may be longer than the screen. It is shown by pages, as
the other organiser lists are: the layout shows only whole rows and hours
from `scroll` and gives `nextScroll`, where the first one that didn't fit
starts. The screen keeps the earlier page starts to go back. Only an event
block can be cut at a page edge (`cut`). Which input turns the page is
decided with the screen (4.5); Left and Right are the view's step.

The Day view (`PimCalendarDay.cpp`): the week strip (48 px), which stays
in place; below it, by pages, the untimed rows and the hours. The hours
run from the Day view setting (08:00-18:00 by default) but grow to take
in an event before the start or after the end, so an event at 06:30 adds
a 06:00 hour line above 08:00. A timed event is drawn from its start to
its end (one hour with no end, or an end not after the start), at least
48 px tall so it can be tapped, and never past midnight: a late short
event is drawn ending at midnight. Events that overlap share the width in
lanes at least 48 px wide (8 in portrait). If every lane is busy, a
further event is not drawn but counted on the last lane's block ("+n"),
which is rare enough to leave there. A tap on an hour line beside an event
starts a new event at that hour. The hours are stored in a new settings
area 8, calendar views (`CalendarSettings`, `docs/pim-record-format.md`),
which will also hold the Calendar's other options. They are changed in
Show... (4.6), which must keep the end after the start; the layout falls
back to the defaults if not.

**As built (4.3), weeks:** `PimCalendarWeek.cpp`; the hours grid and
pages are shared with the Day view (`PimCalendarGrid.*`). Week grid and
Week boxes share one view class: their range and step are the same, and
`layout()` picks the layout by id.

- **Week grid:** the week number above the hour labels and the seven day
  headers stay in place; below them, by pages, up to two rows of each
  day's untimed entries (the second says "N more" when there are more,
  and opens the day), then the hours with each day's events in its
  column. A column is about 59 px in portrait (480 px less the 64 px
  labels, over seven), so it has one lane: a second
  overlapping event is counted on the first ("+1"); landscape columns
  (105 px) have two. A tap on an hour in a column gives that day and hour;
  the hour labels belong to no day. The week number is drawn in the
  corner above the labels. Landscape keeps one untimed row, so its 168 px
  page shows two hours.
- **Week boxes (owner, 2026-12-09; replaced by D36 in 16.3):** seven day boxes and the week number
  in the eighth cell: two columns of four in portrait (down, then across),
  four columns of two in landscape (across, then down), which the owner
  chose because in landscape (216 px high) two columns of four would leave
  54 px boxes. Each box has
  its date line, then its entries as compact lines (28 px by default),
  then "N more" when they don't all fit: three lines in a 134 px portrait
  box. The lines are too small to tap, so the owner chose that a tap
  anywhere in a box opens the day (spec changed); the lines are drawn-only
  boxes that `calendarHit()` skips. A birthday line opens the day too,
  not the contact (spec changed). `CalendarBox` stays 24 bytes
  (`static_assert`): a Week grid page holds up to about 140 boxes.

**As built (4.4), month (owner, 2026-12-09):** `PimCalendarMonth.cpp`.
The weekday names (a 28 px line), then a row per week: its number in a
40 px column, then seven day boxes. Days of the neighbouring months are
`outside` (greyed), and the shown day and today are flagged. With marks,
a day with entries gets a drawn-only `Marks` box with their count. With
titles (Show..., settings area 8 tag 3), a portrait day (about 63 by 84
to 127 px) shows the day number and up to two title lines (fewer if they
don't fit), and the day box counts the rest ("+N" by the number), as the
owner chose. In
landscape the whole month is shown at once in short cells (about 108 by
31 to 38 px, under the 48 px touch rule, which the owner accepted for
this view and the spec now notes), and it always shows marks, even with
titles chosen. Both rules are checked directly, not from the font size. A tap anywhere in a day opens its Day view. Nothing
pages.

> **Superseded in part by D40 (owner, 2026-12-14):** the action bar becomes Back, Previous, New, Next; Show... goes, and its options move to Settings.

**As built (4.5), the Calendar screen (owner, 2026-12-09):**
`src/activities/pim/CalendarScreen.cpp`. The view fills the content area
above a 48 px view row (Today, then a button per registry view, the
current one inverted). The action bar is Back, New, Go to, Show... (New
and Show... were greyed until 4.7 and 4.6 built them). Left and Right move by the view's
`step()`; Jump to today and Today go to today. Go to takes a typed date
(as the task due date does). The view is one tap area: the handler reads
the tap's position again (`wasScreenTapped`, which reports the same frame)
and `calendarHit()` picks the box, as a month has more boxes than
UiAppHost has tap areas. Days, day boxes and "N more" open the Day view;
a task opens its view; events and empty hours work since 4.7; birthdays and
anniversaries open their contact (5.2).

*Pages.* When a Day view or Week grid doesn't fit, a 48 px Later bar
shows at the bottom and, on later pages, an Earlier bar at the top
(`PageUp`/`PageDown` boxes from `grid::begin()`; `grid::paged()` lays out
once, and again with the Later bar if the rest didn't fit). Holding Left
or Right also turns pages, and in the Calendar this replaces whatever the
holds are mapped to (`PimScreen::onSideHold()`). The owner chose both, as
the bars are visible and the holds save a reach. The screen keeps the
earlier pages' starts, so Earlier returns exactly. Landscape's Week grid
then shows one untimed row and one hour per page.

*State.* The data source is built on the loop task for the view's range
and the notebook picked (the notebook and those below it; since D36 the
mode, from every notebook), with each
entry's title copied, as the render task can't read the store; it is
swapped in under RenderLock. The layout is made on the render task, and
taps are ignored until the new layout is drawn. The last view used is
saved in settings area 8 tag 4 when it changes, so the Calendar reopens in
it. The shown day is kept in the screen history, so Back from a task
returns to it.

**As built (4.6), Show... (owner, 2026-12-09):** a popup with three
choices. *Day hours* picks the start hour (00:00-23:00), then an end hour
after it (to Midnight), so the end is always after the start. *Month*
picks marks or titles; titles show no time (Week boxes lines do).
*Views* lists every view, the row's first, each "shown" or "hidden";
choosing one offers Hide (or Show), Move left and Move right, then the
list shows again (the owner's choice over ticks with a fixed order). The
row always keeps one view, and only the actions that would change
something are offered. The row is settings area 8 tag 5 (the shown
ids in order); `lib/PimUi` `PimSettings.*` has `showView()`,
`moveView()` and `listViews()` with PC tests. Hiding the shown view, or
reopening in one that left the row, shows the row's first; other changes
keep the view (a Day view opened from a day stays even if Day isn't in
the row). Each choice is saved at once, as one record with the last view,
and the view is shown again with it. The view-row buttons carry view ids,
not places, so a tap can't pick a view the row just moved. Month titles
show no time; Week boxes lines do. Private records
moved to 11.1, which adds the PIN that makes hiding them meaningful.

**As built (4.7), New and the event view (owner, 2026-12-09):**
- (Since D36: Appointment and event templates in Events mode, To-do and
  Floating to-do in Tasks mode, in the default notebook. Superseded by
  D40, owner 2026-12-14: Events mode New opens a new appointment at once.)
- New is a menu: Appointment, To-do, Floating to-do, all on the shown day
  in the Calendar's notebook (`newItemNotebook`). A to-do stays on the
  Calendar (it is listed on its day); an appointment opens its view.
- New > Appointment asks the title, then the start time; cancelling the
  time makes nothing. Tapping an empty hour (an `HourLine` in the Day view
  or the Week grid) uses that hour and asks only the title.
- Times are picked as the hour, then 00 / 15 / 30 / 45
  (`PimScreen::pickTime()`); a minute set elsewhere (10:20) is listed in
  its place. Rejected: one list of 96 times, and typing.
- A new appointment is an hour long and ends by 23:59: no edited end is
  stored as midnight (24:00 is not a store time).
- `EventViewScreen` (history `kScreenEventView`, `anchor.time` = the
  occurrence opened) shows the title, the day, the time (an event over
  several days shows its first and last day), the repeat, the location,
  "Due ..." if it is a task too, 3 lines of notes, then linked items. The
  task view of an item that is also an event shows its day and time, so
  both apps show both roles.
- Details: Title, Date (Today, Tomorrow, In a week, or typed; moves the
  event and keeps its span), Time (All day; Start, which keeps the length;
  End, which must be after the start), Repeat, Location, Add note, each
  saved at once. Link waits for 6.1; notebook, Also a, Private and alarms
  for 6.2. New makes a note when opened from Notes, otherwise an
  appointment on the shown day.
- A repeating event's edits changed the whole series until 4.8 (below).
- Shared code: `lib/PimUi` `PimEventEdit.*` (PC tests), `repeatRuleText()`
  (tasks and events), `PimRecordScreen::saveChange()`, `editTitle()`,
  `pickRepeat()`, and `PimScreen::typeDate()` (due date, Go to, event date).

**As built (4.8), repeating events (owner, 2026-12-09):**
- Changing or deleting one date of a repeating event asks "Change which
  dates?" / "Delete which dates?": "Only Tue 8 Dec" or "All dates". No
  "this and later": the spec lists two choices and the store has no such
  operation (it would split the series in two). Repeat always changes the
  series. If the shown date isn't one the series gives (opened from a link
  after its first date changed), it doesn't ask and changes all dates.
- Only, changing: a copy for that date (`changeOccurrence()`, event role
  only, without the series' links) is saved and shown in place of the
  series view (`PimNavigation::replaceItem()`).
- Only, deleting: after a confirmation ("... can't be undone"), the date
  leaves the series (`deleteOccurrence()`); there is no item for Trash.
  Deleting every date this way leaves an empty series, kept (accepted).
  All dates goes to the usual Trash confirmation.
- All dates, Date: the series moves by the calendar step between the shown
  date and the new one (`pim::ui::seriesShift()`): days for daily, weekly
  and custom rules; months onto the new day for monthly; years onto the
  new month and day for yearly (clamped to the month's end). Excluded
  dates move the same way (`moveSeries()`), and so do changed occurrences'
  original dates (`PimStore::shiftOccurrences()`), so a changed date still
  replaces its moved occurrence. A simple rule naming a weekday or day (an
  import) is written again without it, so it follows the new start.
- Change callbacks run after the question, so `saveChange()` takes them by
  value and they capture nothing local.

**Adding a view** therefore means one new class, one line in the registry,
its view-row name in `CalendarScreen.cpp` (`viewLabel()`) and, since 4.6,
a larger `CalendarSettings::kViews` with the settings limits (tag 4's
highest id, tag 5's length; a `static_assert` ties the registry to
`kViews`). A view new to a saved row starts hidden, and the user adds it
in Show..., Views. Data loading and navigation don't change. A List (agenda) view
or a To-do view are the obvious next candidates, and the owner plans to try
other views once the first four run on the device.

- **Why:** the owner asked for views to be cheap to add, so new views can be
  tried while testing on the device.
- **Alternative rejected:** one Calendar screen with a switch per view. Every
  new view would touch shared code paths.

### D23. Export writes files from the same parsed runs

Export walks the chosen notes (one, a notebook subtree from D5, or all),
skipping private notes unless private records are shown. It writes into
`/CrossPDA/export/<YYYY-MM-DD HHMM>/`, with folders mirroring notebooks and
file names made safe for FAT (`/ \ : * ? " < > |` replaced, length capped,
" (2)" added on clashes).
- **`.md`:** the title as `# Title`, then the stored body byte for byte.
- **`.txt`:** produced from D10's runs with markers dropped; bullets keep
  `- `, numbered items their numbers, and checkboxes become `[ ]` or `[x]`.

Writing goes through `PimFile` (core D10), so a later encryption layer can
decide whether exports are allowed. A progress screen runs it, like imports
(D17).

- **Why plain Markdown:** the owner chose files that open cleanly in any editor
  over Joplin-style front matter. The trade-off is that re-importing an export
  creates new notes rather than updating the originals.
- **As built (12.3, 2026-12-21):** `lib/PimUi` `PimExport` (`Exporter`), run
  by `PimTransfer` like imports. Entry points: a note's Details, Export;
  Settings, Organiser, Export, then All notes or A notebook (the notebook
  picker in choice mode; its long press stays pin/unpin). Then `.md` or
  `.txt`. The clock must be set (the folder is named by it); a second export
  in the same minute gets "<date time> (2)". Names: forbidden and control
  characters become "_", trailing spaces and dots dropped, 80 bytes at a
  character boundary, a leading "." and Windows device names (CON, NUL,
  COM1...) prefixed with "_", " (2)" on clashes (case-insensitive on the
  card). Notebooks deeper than 16 levels are not written and count as
  failures. `.md` has no trailing line break added.

### D24. Build order

The frame needs to exist first; after that, each item below adds one usable
piece:

1. frame, navigation, buttons and settings;
2. Notes (viewer with formatting; the styled editor comes with step 7);
3. Tasks;
4. Calendar (the view framework, then Day, Week grid, Week boxes, Month);
5. Contacts;
6. the Link picker and Details;
7. the styled editor, formatting row and word suggestions;
8. the timeline;
9. weather;
10. Clock and alarms;
11. lock and Private;
12. import and export;
13. highlights to Notes;
14. Calculator.

**Calculator, as built (14.1, 2026-12-12):** it works out sums as typed
(2 + 3 × 4 = 20) and uses pocket-calculator percent (200 + 10% = 220,
200 × 10% = 20, a lone 10% = 0.1), both owner choices. The engine is pure
(`lib/PimUi` `PimCalculator.*`, doubles, 12-digit entry, 12 significant
digits shown, magnitude 1e100 and over is an error). Keys: MC MR M− M+ /
C < % ÷ / 7 8 9 × / 4 5 6 − / 1 2 3 + / ± 0 . =; side buttons keep their
organiser actions. Memory and the shown number are kept in settings area 12
(device-only). Copy to note makes a note titled with the number, or appends
it on a new line to a note picked in the link search (Notes tab only;
hidden private notes are not offered).
> **Superseded by D40 (owner, 2026-12-14):** Copy to note is gone; Copy
> puts the number on the clipboard, and the keys have outlines.

### D25. Delete and Trash screens

Delete was first placed inside Details; since the owner's review of 2026-12-08 it is its own action-bar button on record views (D28).

- **Confirmation:** `PimScreen::confirmAction` shows the screen's own `OptionPopup` in message mode (Cancel and a confirm label, up to six wrapped lines). CrossPoint's `ConfirmationActivity` was tried first, but it cuts its body at three lines, which loses the "removed from N notes" sentence the spec requires. Titles are shortened to 40 bytes, cut between characters, so the effect sentence always fits.
- **Effect wording:** one whole sentence per role and count (`STR_PIM_DELETE_LINKS_TASK`, `..._TASKS`, and the same for event, contact, note and linked item). CrossPoint has no plural system, and joining a separately translated noun into a sentence breaks gender, case and plural agreement in other languages.
- **After deleting:** the item goes to Trash and Back returns to the previous screen (or the app's main screen if there is none).
- **Trash:** a list screen of the Home app, opened from the Launcher tile, newest deletion first with the deleted date. It has its own action bar, Restore / Delete now / Empty Trash, instead of the list bar. A row tap selects the row; Restore and Delete now act on the selection. Empty Trash shows "Emptying Trash..." first, because each item writes its own markers to the card and many items take seconds.
- **Shared code:** `lib/PimUi` `PimTrash.*` holds `deleteEffect`, `shortTitle` and `trashNewestFirst`, tested on the PC. The trash rules themselves are core-data-model design D13.

### D26. Tasks list

- **Rows drawn here:** each row has a tick box, priority, title, link mark, done/total subtasks and due date, so `TasksListScreen` draws them itself (D1) and registers two tap areas per row: the row, then the tick box over its left part. The newest tap area wins where they overlap. At Small density that is 24 areas plus the frame's 10, so organiser builds raise `UiAppHost`'s capacity from 24 to 36 (32 B a slot, 384 B more per open screen; other builds unchanged). Rejected: one area per row reading the tap's x from `InputDrag` (it also fires on every frame while the finger is held), and fewer rows than the density setting gives.
- **Which tasks are listed:** top-level tasks in the shown notebooks, each followed by its subtasks in their order, two levels deep (a third level is reached by opening its parent, from 3.2). A subtask shows under its parent whatever its own notebook. A subtask whose parent is not listed (another notebook, or done under Open) is listed at the top level, so nothing open is lost. Tasks in a loop of parents (synced copies can make one) are listed at the top level.
- **Repeating tasks:** a row for the latest missed date, marked "Missed", and one for the next date, kept together when sorting. Ticking completes the missed date first (the store's `handleTaskOccurrence`), so the next row's box is greyed while a missed one waits. A rule that has ended gives one ticked row under All. With no trusted clock the dates can't be worked out: one row, no date, not tickable. ~~Skip is in the task view (3.2).~~ *Superseded by D40 (21.4): the task view has no Skip; a repeating task is done with its tick box, and Skip missed date is in Details (owner 2026-12-15).*
- **Last subtask:** ticking the last open subtask of an open, non-repeating parent offers "Mark done" / "Leave open"; the parent is never ticked on its own. A repeating subtask is never done, so its parent is not offered.
- **Show...:** Open tasks / All tasks, and the sort not in use (priority or due date). Kept in RAM like the shown notebook, not in settings: it is a view choice, and open tasks sorted by priority is a sensible start after a restart.

### D27. Task view and editing

> **Superseded in part by D40 (owner, 2026-12-14):** Add note leaves Details: Link, New (New note, New task, New event) and Existing replace it; a subtask follows its parent's category.
>
> **Superseded by D40 "As built (21.4-21.6)":** the Layout bullet (no Done or Skip; labelled Due/Next, Repeat, Category and Priority lines; notes wrapped in full and paged, not cut at 3 lines; subtasks paged with the view, not at 8 rows), the Due date bullet (Week today; Other date... is the date picker, not typed) and the Repeat bullet's list (Every X day added). The "Category: House" line is now the labelled Category line.

- **Shared base:** `PimRecordScreen` sits between `PimScreen` and the note, task and event views. It owns the record action bar (Back / New / Delete / Details, D28) and `confirmDelete()`. Each view supplies `onNew()` and `onDetails()`; since 6.2 the base also holds the Details lines shared by every view and the task, event and contact settings (D33). `newNote()` stays in `PimScreen`, because list New and Quick note use it too. Rows and ticking are shared with the Tasks list: `TaskRows.*` fills and draws a row, and `PimScreen::tickTask()` holds the tick and the "Mark it done too?" offer.
- **Layout:** title (with a tick box unless it repeats), then the due date and priority. For a repeating task the repeat ("Every week") replaces the due date, followed by the missed date (if any) and the next date. Done and Skip sit on the first of these and act on the missed date first (the store's `handleTaskOccurrence`). Then up to 3 lines of the task's notes as plain text (7.x renders them), then the subtasks two levels deep, each tickable and openable, paged with Previous/Next at up to 8 rows. A third level is reached by opening its parent. Linked items (3.6) sit between the notes and the subtasks.
- **Details menu (3.6, 3.7):** Title, Due date, Priority, Repeat, Category, Add note and Link (D32; the title is also edited by tapping it). Existing note lists up to 40 notes not yet linked, most recently changed first, in the same chooser as the Link picker (D32). New note opens the keyboard, creates the note in the task's notebook, attaches it and opens it.
- **Linked items on the view (3.6):** `PimRecordScreen` lists them (`pim::ui::linkedItems()`: attached links either way, trashed items left out, grouped by main role (task, event, contact, note), then by title) under the note's title or above the task's subtasks: a link mark, the main role and the title, one tap opening the item's view in the current app (Back returns). Up to three rows; with more, the third row ("N more linked items") opens a list of them all (up to 40). This departs from the spec's "never in a menu" for the fourth link on: the screen has 36 tap areas, and the task view already uses up to 33 (awaiting the owner's comment). Contacts open their view (5.2, D30) and events theirs (4.7); a row opens the view of the role its label shows. The role column is 92 px (wide enough for "Contact"); longer translated role names are cut. A new note from Add note opens in the current app too. The Delete confirmation counts the same linked items.
- **Categories (3.7):** `pim::ui::setCategory()` tags the task with the chosen name (made if new) and removes any other tag; a task tagged twice by an import counts its first tag by name, and tags whose names differ only in case are one category. The view shows "Category: House" on the line after the due date (or the repeat). The Tasks filter goes by each task's topmost parent, so an open subtask of a done step still shows under its tree's category; so Details offers Category only on top-level tasks. Menus list at most 40 categories (an import can bring hundreds). Choosing a category removes the task's other tags, which an import may have brought. A category nobody uses stays offered: there is no way to delete one yet (tags are not edited anywhere else either). The filter is kept in RAM, like the notebook choice. The keyboard for a new category is headed "New category...", the menu label.
- **Due date:** Today, Tomorrow, In a week, Other date..., and No due date (not offered for a repeating task: a repeat needs a start). Other date... is typed on the keyboard, which starts with the due date (or today) in the user's date order so the order shows. Parsing is in `lib/PimUi` `PimTaskEdit.*`: day and month with an optional year, two-digit years are 20xx, no year means the next such date. Typing a date is `PimScreen::typeDate()`, shared with the Calendar's Go to and an event's Date; 6.2 may replace it with a date picker.
- **Repeat:** Does not repeat, every day, week, 2 weeks, month or year, all counted from the due date (a task with none gets today). The rules name no weekday or month day, so they follow the due date when it moves. The rule text comes from `repeatRuleText()`, which events share (counted from their start). Any other rule (from a sync) shows as "Custom repeat", is listed last in the picker, and is kept unless another choice is picked. A rule the firmware can't read counts as no repeat, so the task can still be ticked.
- **Changing a repeat:** a new rule or due date on a repeating task counts it from today (`lastHandled` = yesterday), so no old date shows as missed and no date after today stays hidden by an older handled date.

### D28. Owner review of 2026-12-08: Back, record bar, Details, categories

> **Superseded in part by D40 (owner, 2026-12-14):** categories are shared by all four apps (not tasks alone), the Details menus are the owner's lists in D40, and the Launcher has no Back.

Testing groups 1-3 in the emulator showed that the right-swipe Back (D6) is not discoverable (and not possible in the emulator), that Edit then a popup is slow for notes, and that tasks need grouping. The owner chose:
- **Back in the action bar** on every PIM screen, first, greyed when the history has nothing behind the current screen. An action bar still has at most four actions, so list bars are Back / New / Search / Show..., record bars Back / New / Delete / Details, Trash Back / Restore / Delete / Empty, and the Calendar's Today moves to the view row. The swipe and button actions still work. At about 120 px a button, longer labels are shortened: the Launcher's Continue reading is "Resume", Trash's Delete now and Empty Trash are "Delete" and "Empty" (their confirmations keep the full words), the picker's pages are "Previous" / "Next", and moving notes ends with Back instead of Done (shown to the owner 2026-12-08, awaiting comment). Rejected: a Back arrow in the title row (the owner preferred the bar) and a hardware button only.
- **Record bar Back / New / Delete / Details.** Edit goes: notes are edited by tapping the title or the body (both in `PimEditorActivity`, D11: Title and Body mode), and a task's title the same way, on CrossPoint's keyboard. Link moves into Details. New on a task opened from Tasks makes a subtask, so building "Fix fence" with its steps needs no menu.
- **Details is a menu that saves each choice** (not OK/Cancel): it nests (Category, then a new name; Add note, then new or existing), and a Cancel after a nested save would be confusing. A task's Details: Title, Due date, Priority, Repeat, Category, Add note, Link, then notebook and "Also a" (6.2, D33; Private in 11.1).
- **Ruled note body:** faint lines (a dotted line, as e-ink has no grey that refreshes cleanly) at the body's line pitch, under the title.
- **Task categories are store tags.** Tags already have user-typed, case-insensitive unique names, sync and trash rules (core-data-model D6, `PimStore::tagItem`), so no store format change is needed. A task has at most one; choosing another replaces it. The Category list and the Tasks filter list every tag, so tags from a Joplin import appear too (accepted). The Tasks title bar holds the category filter (All, each tag, No category) in place of the notebook picker, and Tasks shows every notebook; new tasks still go to the default notebook. Rejected: a new task field (store format, sync and migration changes) and notebooks as categories (the owner wants categories for tasks alone).
- **Links on the view move forward:** Add note can't be checked without seeing the link, so listing linked items on record views is done in 3.6 rather than 6.1. Linking events waits for the Calendar.

### D29. Contacts list (5.1)

Owner, 2026-12-09: the list shows "Smith, Bob"; the title (core D4) stays
"Bob Smith" everywhere else; letter jump is a strip of letter pairs at the
side, always shown; the old 5.1 is split into 5.1 list, 5.2 view, 5.3 editing.

- **Title:** `pim::ui::contactTitle()` (`lib/PimUi` `PimContacts.*`) gives
  "First Last", or whichever name exists, or else the company. New asks for
  the first name, then the last name; either may be empty, not both. Cancel
  on either keyboard creates nothing. Other fields are added from the
  contact view (D31).
- **Sort without reading cards:** `ItemSummary::lastNameAt` is where the last
  name starts in the title, set only when the title ends in " " + last name
  (0 otherwise: the whole title is the key). The order is that key, then the
  first name, ignoring ASCII case, then the id. The byte sits in the
  summary's padding (no growth) and summaries are rebuilt at open (no format
  change). Rejected: reading every card to sort (an SD read per contact per
  load), and storing "Smith, Bob" as the title (breaks D4 everywhere else).
- **Rows:** the company is on the right when it differs from the name. It is
  read from the card for the page about to be shown only
  (`PimListScreen::beforePage()`, so the page is drawn once), as it is not in
  the summary.
- **Letter strip:** 13 pairs (A-B ... Y-Z), 48 px wide down the right edge,
  one tap area each (cells about 46 px high in portrait; the organiser is
  portrait-only). A pair whose contacts' sort keys don't start with either
  letter is greyed; a first-name-only or company-only contact counts by its
  title. A tap shows that contact at the top of the page
  (`PimListScreen::showRow(index, atTop)`); Back restores that same top. Keys
  not starting with A-Z (digits, accented letters) sort last and have no
  pair. Tap budget: frame 10 + 12 rows + 13 pairs = 35 of 36, so rows can't
  gain their own tap areas.
- **Action bar:** Back / New / Search (global search, D34). A row tap opens the
  contact view (D30). `PimNavigation::appBuilt()` is gone: every app exists.

### D30. Contact view (5.2)

Owner, 2026-12-10: a Palm-style label column; a long contact turns pages
with small up/down arrows and an "n/m" indicator, not Earlier/Later bars;
dates show no age.

> **Superseded by D40 "As built (21.4-21.6)":** the Content and Pages
> bullets below. The subtitle is gone (Company and Job title are labelled
> lines, the postcode has its own line), notes are wrapped in full rather
> than 3 lines, the 64-line cap is gone, and pages come from the shared
> `PimRecordScreen` paging (`pageBlocks()`, which also counts tap areas)
> instead of `pageStarts()`, now removed.

- **Content** (`ContactViewScreen`, logic in `lib/PimUi` `PimContacts.*`):
  the name, then "Company · Job" (`contactSubtitle()`; the company is left
  out when it is the title). Then one line per field with a value
  (`contactLines()`), in Palm's order: phones by label; emails (Email, Work
  email, Home email); the address (street lines, "City, Region", postcode,
  country); birthday and anniversary; custom 1-4 under the store's shared
  labels, or "Custom N". Then up to 3 lines of notes and the linked items.
  Labels sit in a 136 px column. At most 64 field lines are shown.
- **Dates:** `DateStyle::Date`, the date without a weekday (a weekday means
  nothing for a birth date): "14 Mar 1980", "Mar 14, 1980" or "1980-03-14"
  by the date order; "1 Dec" with no year.
- **Pages:** the render task splits the blocks (`pageStarts()`: a block goes
  whole to the next page; one taller than a page gets its own; a first block
  too tall for the first page runs past it, which today's sizes can't reach)
  and feeds the count back; the loop task turns pages from the arrows or the
  side buttons, starting from the page shown, as a reload may leave fewer.
  Room for the arrows (48 px) is kept only when there is more than one page.
  An arrow with nowhere to go is greyed. Tap budget: frame + 3 linked rows +
  2 arrows.
- **New** depends on the app the view was opened from, in the contact's
  notebook: Notes a note, Tasks a task, Calendar an appointment today (none
  without a clock), Contacts a contact, which then opens. `newTask()` and
  `newContact()` moved to `PimScreen` for this; the Tasks list and Calendar
  keep their own new-task code, as they set the category, due date or
  floating and don't open the task.
- **Details:** every field, Add note, then the shared lines (D31, D33).
  The title is "Contacts" from any app, as each view is titled by its kind.
- **Entry points:** Contacts list rows, Calendar birthday and anniversary
  taps, and linked rows in any view (history kind `kScreenContactView`, 12).

### D31. Contact editing (5.3)

Owner, 2026-12-10: tapping a line edits it, and Details lists every field,
empty ones too; a new phone or email asks for the label first, then the
text; first and last name are separate entries.

- **Details order:** First name, Last name, Company, Job title, Phones,
  Emails, Address, Birthday, Anniversary, Custom fields, Custom labels, Add
  note, then the shared lines (D33). Tapping the name block offers the first four.
- **Saving:** each change is saved at once (D28); empty typing clears a
  field. Name and company edits rebuild the title (`contactTitle()`, core
  D4) and are refused with a message if no name or company would be left;
  other edits leave the title alone. Each edit reads the contact when it
  starts (D33); the view keeps no copy.
- **Phones and emails:** Add asks for the label (Mobile first; Email for
  emails), then the text. An existing entry offers Change, Change label or
  Delete; clearing the text deletes it. Saves check the entry at that index
  is still the one shown. Up to 15 are listed before Add; all are reachable
  by tapping their line.
- **Address:** Street, City, Region, Postcode, Country. An imported street
  with several lines is shown joined by ", " and, if changed, saved as one
  line; OK on it unchanged keeps the lines.
- **Dates:** Change or Delete. `pim::ui::parseContactDate()`: typed without
  a year it keeps none (stored as 0000MMDD); a two-digit year is the latest
  year not after this one ("80" is 1980), and is refused without a clock.
- **Custom labels** renames the four shared labels for the whole store (spec
  "Custom contact field labels are shared"); no contact's values change, and
  an empty label goes back to "Custom N". Custom fields edits the values.
- **Taps and memory:** 4 of 6 handlers (frame, page, field, linked); field
  lines use what the frame, name, arrows and linked rows leave (about 18 of
  36, more than a portrait page). Menu labels are built as `PString`, so a
  long value is not cut mid-character. `load()` reads the four labels from
  the store's in-memory settings on each reload (small; a one-read
  `customLabels()` could replace it).

### D32. The Link picker (6.1)

> **Superseded in part by D40 (owner, 2026-12-14):** Link offers New (note, task, event) and Existing only; the role-suited actions (Make it a task, Attach to...) and Add note go.

- **Where:** Link is the first of the shared Details lines (D33) on the note, task, event and contact views. It opens one popup (owner 2026-12-10, "One menu"): the actions for the view, then "New linked item...". The 5 recent items it listed were removed by the owner on 2026-12-11 as clutter (D36). "Search..." (6.3, D34) sits just above "New linked item...".
- **Actions:** `pim::ui::linkActions(view, roles)` in lib/PimUi returns them, so they are tested on the PC. A note: Make it a task, Schedule it, Attach to a task, Attach to an event, Link a contact. A task: Schedule it, Add a subtask, Attach a note, Add a contact, New note for it. An event mirrors the task (owner): Make it a task, Attach a note, Add a contact, New note for it. A contact: New note about / New task for / New meeting with (the first name), Link existing. A role the record already has is not offered, and a repeating record is offered no new role (owner 2026-12-10): the task and event roles share one repeat rule, but a task repeats from its due date and an event from its start, so adding the other role would move the repeats.
- **What they do:** Make it a task and Schedule it add the role to the open record itself (spec "Make it a task keeps one item"); Schedule it asks for the date, then the start time, like a new appointment. Attach to a task/event puts the open record on the chosen item; Link a contact, Add a contact and Link existing put the chosen item on the open record. New items are made in the record's notebook (or the default one, if it is gone) and attached to the record: `newTask` and `newAppointment` gained an `attachTo` argument. New meeting with asks for the day when the clock is not set. Attached links read the same both ways; the direction only follows the words.
- **Choosing an item:** was a popup of "Role: Title" lines, most recently changed first, up to 40 (owner, "Popup, recent first"); replaced by the link search screen in D36. `pim::ui::linkableItems(store, id, roles, limit)` replaces `attachableNotes`: it leaves out the record itself, trashed items, items already linked to it and done tasks (unless another of their roles is wanted). With nothing to choose, the screen says so.
- **New linked item...:** a short list (Note, Task, Event, Contact, owner 2026-12-10); the new item is made in the usual way, linked to the record and opened.
- **Back to the same place:** the contact view keeps its page, and the task view its first shown subtask, in the history anchor (as the note view keeps its page), so Back from a followed link returns there.

### D33. The complete Details menu (6.2)

> **Superseded in part by D40 (owner, 2026-12-14 and 2026-12-15):** the Details menus are the owner's lists in D40; "Also a" and the Notebook line leave Details, Move (Move to notebook, New notebook) is in every app, and Copy stays last.

- **Order:** each view's own lines (the note view: Title, Note text; the task and event views: Title, their role's settings, Add note; the contact view: its fields, Add note), then the shared lines from `PimRecordScreen::showDetails()`: Link, "Notebook: <name>" (the default notebook when its own is gone), "Also a...", then "Task settings...", "Event settings..." or "Contact settings..." for each other role the item has. A note has no settings line: its text is edited on its view. Each choice saves at once (D28).
- **Also a... (owner 2026-12-10, "One line, then ticks"):** a popup of Note, Task, Event and Contact marked "[x]" or "[  ]" (the UI font has no tick glyph). Adding Task or Event goes through Make it a task and Schedule it (D32), so an event asks for its date and time, and a repeating item gains neither. Adding Note or Contact just adds the role; a new contact keeps its title until a name is typed. Removing asks first ("Remove Event?" and every field that goes, spec "Unticking asks first"); the last role can't be removed. A repeating task losing its event role gets the event's start as its due date, so it can still be saved and counted. Removing the role of the open view replaces it with the view of the main role left.
- **Other roles' settings (owner, "A line per role"):** the task, event and contact settings moved from their views into `PimRecordScreen` (`PimRecordSettings.cpp`, `PimRecordContact.cpp`), so every view offers the same choices. `addRoleSettings()` lists a role's settings once, for the view's own lines and for the "... settings" popup, and the base runs them. Each edit reads the item when it starts, so the contact view no longer keeps a copy (`card`). The event view keeps its own date handling through two virtual functions: `eventDate()` (the occurrence shown) and `moveEventTo()` (asks Only/All dates for a series); the other views move the whole event.
- **Two ways to save:** `saveItem()` changes the whole item at once: task and contact fields, roles, notebook, repeat. `saveShown()` is for what the event view shows of one date (title, time, location): there a series first asks "Only <date>" or "All dates". Task or contact fields are never saved to one date only: an occurrence copy keeps only the event role. A failed save now shows "Not saved".
- **Notebook (owner, "The notebook picker screen"):** the notebook picker screen opens in a mode for one record: All is left out, the record's notebook is marked, and the choice is passed back through a small shared `RecordId` (one heap allocation while the picker is open) instead of setting the app's notebook.
- **Private:** left to 11.1 with the PIN (owner 2026-12-10), as the Calendar's private choice was; until then a Private tick would change nothing that can be seen.
- **Fixed on the way:** a one-off event view kept the date it was opened on; when the event was then made to repeat, that date was not one of the series', so the next date change moved the series without asking. A one-off event now shows its start.

## Risks / Trade-offs

- **[Lock and Private do not encrypt]** Anyone who removes the SD card can read
  `/CrossPDA/`. → State this in the security settings screen. Encryption can be
  added later behind `PimFile` (core D10) without changing these screens.
- **[`displayWindow` is experimental]** Partial updates may misbehave on the X4
  Pro panel. → A build flag falls back to fast full-buffer refresh (D7). Test
  both early, with the frame.
- **[Hop wakes cost battery]** Each hop is a short boot. → Hops get fewer as the
  due time nears, 4 for an 8-hour wait. Prefer the BM8563 interrupt if
  hardware check 1.1 finds it wired.
- **[Wi-Fi on wake slows the first screen]** → Today is drawn from the cache
  first, the fetch runs after it with a 20-second limit, and only the weather
  band is redrawn.
- **[Merge conflicts with upstream]** CrossPDA edits these CrossPoint files:
  - `ActivityManager` (D3, D6);
  - `BaseTheme.cpp` (D8);
  - `main.cpp`'s boot path (D15, D16);
  - `SleepActivity` (D16);
  - `EpubReaderActivity` (D18).

  → Keep each edit to a small hook that calls into `src/activities/pim/`, and list
  them in HANDOVER.md.
- **[Program space]** → The budget and build check in D21.
- **[Internal heap for TLS]** Weather needs 40 KB of free internal heap. → Keep
  PIM data and caches in PSRAM, and fetch only from Today, never during an edit.
- **[The styled editor is the hardest screen]** Hiding markers means mapping
  caret positions to source offsets, which is easy to get wrong at run edges.
  → Keep the mapping in `lib/PimUi` with PC tests for typing at run edges,
  toggling styles and deleting across runs. Build the viewer first (D24 step
  2), so formatted notes are readable before the editor exists.
- **[The editor uses the guide's exception]** `PimEditorActivity` drives
  FreeInkUI directly, like `KeyboardEntryActivity`. → Keep it the only such
  screen. It copies the keyboard's sizes, rectangle, key handling and
  `KeyboardProps` set-up (about 100 lines) rather than sharing them, because
  sharing means editing CrossPoint's file; the copied constants name their
  source, so an upstream keyboard change can be mirrored.

## Migration Plan

There is no user data to migrate: the store's format belongs to
`core-data-model`, and this change only reads and writes through it. Each build
in D24's order is flashed with `pio run -e x4pro -t upload`, which keeps data
and settings (`firmware-updates`). Rollback is flashing the previous build;
settings it doesn't know are kept, because unknown fields are preserved (core
D3).

### D34. Global search (6.3)

> **Superseded in part by D40 (owner, 2026-12-14; built in 26.1):** the Launcher's bar is Previous / Resume / Search / Next, with no Back or Library.

- **Where (owner 2026-12-10):** Search is the fourth action of the Launcher's bar (Back / Resume / Library / Search; the 12 tiles stay). The Search button of the Notes, Tasks and Contacts lists, and the Search button action, open the same global search, with the group of the app it came from listed first ("Everything, this app first"; from Home no group is moved). In the Link picker, "Search..." sits just above "New linked item...".
- **Flow:** `PimScreen::askSearchText()` opens the keyboard (64 bytes; blank text does nothing) for both global search and the Link picker. `startSearch()` keeps the query and the role listed first in `PimService` (`searchQuery()`, `searchFirstRole()`) and opens `SearchResultsScreen` (history kind `kScreenSearch`). They are not kept in the history entry, because a page turn replaces its anchor. Search again opens the keyboard holding the last query, and its results replace the current ones in the history, so Back goes to where the search started. There is one last search in RAM, not one per history entry: Back to an older results screen after a newer search shows the newer search, and after a restart the screen says "Nothing found.".
- **Results:** `pim::ui::searchRows()` (PC-tested) groups the store's hits by main role under a heading for each role (Notes, Tasks, Events, Contacts; `ListItem::isHeader` rows) and keeps the store's order inside each group: title matches first, then the newest change. Each item is listed once, under its main role. Trashed items are left out, and at most 200 items are listed. A tap opens the item's view in the current app; Back returns to the results, on the same page: a page starting with a heading saves the item under it, and the results restore the page holding that item (`PimListScreen::pageAnchor()`, `alignedPages()`).
- **Link picker:** `pim::ui::linkableMatches()` (PC-tested) keeps the matches that can be linked (not the item itself, not already linked, not trashed; done tasks stay, because the user named them). Up to 40 were shown in a popup; since 16.4 the link search screen shows them (D36).
- **Cost:** the search runs on the loop task, again each time Back returns to the results. Bodies in the store's cache are searched in place. Bodies only on the card are read one at a time, which may be slow with thousands of them: the 8.1 measurements cover it (HANDOVER carry-overs). Rows hold a copy of each title (at most 200); the store's search itself is not capped, so a one-letter query briefly holds every hit (about 30 bytes each, PSRAM).

### D35. New from a template (6.4)

> **Superseded in part by D40 (owner, 2026-12-14):** templates are removed entirely: code, setting (area 9 tag kept reserved) and spec.

- **Choosing the notebook (owner 2026-12-10):** a "Templates" row in Organiser Settings (after Date order; since D37 on the Organiser page) opens the notebook picker. In this mode its All row reads "None" and picks no notebook (`NotebookPickerScreen` `offersNone`). The choice is kept in settings area 9 (new items, `ItemSettings::templatesNotebook`, docs/pim-record-format.md). The default is none, so nothing changes until it is set. Only items directly in that notebook are templates: an "All in X" row picks X alone. Area 9 is separate from area 4 because a templates notebook belongs with the data and may sync, while area 4 may stay on the device; which areas sync is decided with sync.
- **New (owner):** with templates for the role New makes, New asks first: one popup with the usual new item ("New note", "New task", "New subtask", "New appointment", "New contact"), then the templates by title (`PimScreen::offerTemplates()`). There is no separate "From template" line, so the spec's wording was changed to match. With no templates, New acts at once, as before. The role follows what New makes on each screen: the Notes, Tasks and Contacts lists, and every record view's New (by its app, as before). A task view's New in Tasks adds the copy as a subtask. The Calendar's New already asks, so its event templates follow its lines; since D36 only in Events mode.
- **Which items:** `pim::ui::templatesFor()` (PC-tested) lists the templates notebook's items with the role, not trashed and not subtasks (a subtask comes with its template), by title, at most 20. Templates stay ordinary items, shown in the lists as usual (owner).
- **The copy:** `pim::ui::newFromTemplate()` (PC-tested) copies what the spec lists: title, body, roles, priority and tags. A private template's copy stays private (owner, 2026-12-11), so its words are not learned (D12). It makes new copies of the subtasks (the whole tree, breadth first without recursion, at most 100 items) and links the same attached items.
  - Dates are not copied, so a task has no due date and is not done. The repeat rule is not copied either, because it needs a date to start from.
  - Every field the spec does not list is left at its default: floating (a floating to-do needs a due date), location, alarms, time zone, contact fields and source fields. So a contact template gives only its name.
  - The copy goes in the notebook a plain New would use, and opens in its view.
- **Categories (owner 2026-12-10):** in the Tasks list with a category shown, a copy keeps the template's category; a template without one gets the shown category, as a typed task does. That way the copy stays in the list being looked at.
- **Events (owner):** an event template asks its date and then its start, as "Schedule it" does.
  - The date question starts at the shown day (the Calendar, an event view) or today. The start question starts at the template's start.
  - A one-day copy keeps the template's length, ending by 23:59. One over several days keeps the number of days and its end time. An all-day template asks only the date.
  - A task template asks no date, so an event among its subtasks is skipped.
- **Failures:** if the first item can't be made, the screen shows the usual "The change could not be saved." under "New". A subtask, tag or link that fails later is skipped, and the copy made so far is kept.

### D36. Owner review of 2026-12-11: Calendar modes, Week boxes, link search

The owner found floating tasks at the top of the Calendar cluttered, the
notebook chip meaningless there ("Why does a calendar have a notebook?"),
the week-number box wasted space, and the link popups too long to use.

- **Events / Tasks instead of notebooks.** The Calendar shows every notebook.
  The title row's right slot, the notebook picker elsewhere, is a switch:
  one tap toggles Events and Tasks. The mode is saved with the last view
  (settings area 8, a new tag), so the Calendar reopens in it. New items go
  to the default notebook (`newItemNotebook` with no notebook chosen).
- **What each mode shows.** `CalendarDataSource` builds only the entries of
  the mode, so every view stays unchanged in how it lays out entries:
  Events gets event occurrences, birthdays and anniversaries; Tasks gets
  dated tasks and, on today, every undone task due earlier (not only
  floating ones, owner), first and marked with its due date, in every view
  (owner: "all views agree"). An item with both roles is an event in Events
  mode and a task in Tasks mode. The D22 floating rule (own date and
  today, not the days between) now applies to every task in Tasks mode;
  repeating tasks keep their rule.
- **Tasks mode without hours.** Tasks have no times, so the Day view is a
  list of the day's tasks and the Week grid seven columns of task lines;
  both page with the Earlier/Later bars like now. Week boxes and Month work
  as in Events mode. New offers To-do and Floating to-do; in Events mode,
  Appointment (and an empty hour still starts one). Templates only in
  Events mode: a task template's copy has no due date (D35), so it would
  not appear on the shown day. (Templates superseded by D40, owner
  2026-12-14.)
- **As built (16.1-16.2):** `CalendarMode` on `CalendarDataSource::build()`
  (the notebook parameter is gone); `PimStore::tasksDueBetween()` carries
  every undone non-repeating task (only the Calendar calls it;
  `tasksDueOn()` keeps the core floating rule, unused for now). Carried
  tasks come first, the oldest first, marked with their due date: the
  short date in the Day view and Week boxes, the day number in a Week grid
  column or a Month title. `CalendarLayoutInput::hours` false gives the
  Day view and Week grid without hours, label column or week-number box
  (the number is in the title). `CalendarSettings::showTasks` is area 8
  tag 6. The switch reuses the title row's picker slot (`pickerLabel()`,
  `onNotebookPicker()`), as Tasks does for categories; the mode switches
  in RAM and its save is best effort, like the last view. Search from the
  Calendar and a contact's New in the Calendar still assume events.
- **Week boxes (owner: "Day double, 2 columns").** The week number moves to
  the title and its cell goes. Portrait keeps two columns in date order
  (Monday to Thursday, then Friday to Sunday); the big day gets twice the
  height of the others in its column, so with it in the right-hand column
  all four rows line up, and in the left-hand column the left
  boxes are a fifth of the height and the right ones a third. Landscape
  has the same two groups as rows (four across, then three across the
  full width), the big day twice as wide in its row. The big day is today
  when today is in the week, otherwise the view's date.
  **As built (16.3):** `layoutWeekBoxes()`; a box next to the big day in
  its portrait column is 107 px, the date and two lines (or one and
  "N more"); landscape boxes are 108 px high as before.
  Rejected: the shown day across the top (reading order lost) and equal
  boxes (no emphasis).
- **Link search screen (owner: "Search row + role tabs").** One pushed
  screen replaces the link popups and the Link picker's recent items:
  a search row (tap to type, holding the query), then the tabs Notes,
  Tasks, Events and Contacts, then a list of "Title" rows that can be
  linked (`linkableItems` before typing, most recently changed first;
  `linkableMatches` after), paged like the other lists. A tap links the
  item and goes back to the record. An action needing one role shows only
  its tab (owner); Link existing and Search show all four, starting on
  Notes. Rejected: type-first with no list, and only Search.
  **As built (16.4):** `LinkSearchScreen`, pushed over the record view
  like the notebook picker (not in the screen history); it writes the
  tapped item to a shared `RecordId` and closes. A search keeps the tab's
  role from `linkableMatches()` (title and body, title matches first; done
  tasks kept; the role filter applies before the 200 limit; an empty
  entry is ignored, so only Back clears a search); before typing, `linkableItems()` (done tasks left out).
  Up to 200 items, ten rows a page with Previous / Next. Back first clears
  a search, then closes. `PimRecordScreen::chooseItem()` opens it for every
  existing-item choice; the recent items, `showItemChoice()` and
  `searchToLink()` are gone, and "No other notes to add." with them.

### D37. One Settings for books and the organiser (owner, 2026-12-11)

> **Superseded in part by D40 (owner, 2026-12-14):** the sections and their contents are the owner's tree in D40 (System, Device Display, Reader, Controls, Library, Organiser, Weather, Security, Connectivity); CrossPoint-drawn screens get the organiser font and a Back row.

The owner wants one Settings screen with the reader's and the organiser's
settings, each where it belongs, in the organiser's look ("Organiser look",
"Every section").

- **Top level:** a PIM screen (status strip, title, action bar, app strip)
  listing General, Display, Reader, Controls, Library, Network and
  Organiser. The Launcher's Settings tile and the reader's own Settings
  entry both open it in builds with the organiser; builds without it keep
  CrossPoint's screens unchanged.
- **Sections:** each is an organiser-style list built from the same sources
  CrossPoint's `SettingsActivity` uses (the shared settings table, its
  section rule `sectionFor()` and its action rows), so a setting added
  upstream appears without a CrossPDA change. Values are chosen in the same
  option popup as now and saved the way CrossPoint saves them. Rows that open
  their own CrossPoint screen (Wi-Fi, KOReader sync, OPDS, fonts, text
  settings, status bar, updates, About and so on) open that screen as
  before; Back returns to the section. To keep upstream merges small, the
  section rule and the action rows are shared from CrossPoint's files, not
  copied.
- **Placement by what a setting affects (owner):** General gains Home
  screen (Today, Launcher or Books: where the device starts; as built it
  still offers Today and Launcher only, Books is open), Date order
  and First weekday beside Clock, and Typing beside Keyboard layouts.
  Controls gains Organiser buttons (the Home, Left and Right tap and hold
  actions, which apply only on organiser screens) beside the reader's
  button remap. Organiser keeps Density, Full refresh and Templates
  (Templates superseded by D40, owner 2026-12-14: removed). The
  organiser's "Reader settings" row goes. Nothing is merged with a reader
  setting of a similar name: their stored values and meanings differ.
- **Storage is unchanged:** reader settings stay in CrossPoint's file,
  organiser settings in their store records (D13).
- **Risk:** CrossPoint's settings code changes upstream more often than
  most; the sections depend on its table and action list, so an upstream
  change there needs a look at this screen (listed in `HANDOVER.md`'s
  merge watch list).
- **As built (16.5):** the rows of a section and what a tap does moved,
  with their bodies almost unchanged, from `SettingsActivity` into
  `SettingsRows` (same files), which talks to its screen through
  `SettingsRows::Host`: start a child screen, open a Controls group, redraw,
  re-derive the theme. `SettingsActivity` is one host, so builds without
  the organiser behave as before (450 B more flash on the default env, from the virtual `Host`; the owner's call). The organiser's hosts
  are `SettingsScreen` (history kind 2: the six sections, then Organiser)
  and `SettingsSectionScreen` (kind 16; the section and Controls group in
  the history anchor), which pages ten-odd rows with Previous / Next, shows
  check rows as On / Off and other screens as ">", and uses the frame's
  popup. `SettingsRows` replaces its rows on the loop task while the render task
  may draw, so the section screen draws from its own copy, refreshed in
  `loop()` when a host call, `requestUpdate()` or a child screen's return
  marks it stale. The old organiser page is kind 17, titled Organiser.
  The sections keep CrossPoint's titles (General shows as "System",
  Network as "Connectivity"). `ActivityManager::goToSettings()` opens
  Settings from the reader and after the
  Wi-Fi restart, with the history reset to Home, Settings (and the
  section), so Back from there goes to the organiser's home, not the
  reader's (rejected: a Back that remembers where Settings was opened from,
  as the history has no entry for CrossPoint's screens).
- **As built (16.6):** `SettingsSectionScreen::copyRows()` adds the
  organiser rows to CrossPoint's: Typing after Keyboard Layouts, then Home
  screen, Date order and First weekday before the first update or About
  row (so after Clock when there is one) in General, and "Organiser
  buttons" after Home Button Gestures in Controls; with those rows missing
  they go at the end (Typing too). On a board without a Home key, Organiser
  buttons ends the Controls list. `PimSettingsScreen`'s static helpers (`rowLabel`,
  `currentChoice`, `showChoices`, `saveChoice`, `openPage`) serve both
  screens, so the choices and saving are written once
  (`PimScreen::showOptions()` is public for this). The Organiser page is
  Row size, Full refresh (and its count) and Templates (Templates
  superseded by D40, owner 2026-12-14: removed);
  `SettingRow::ReaderSettings` and its string are gone, and the Buttons
  page is titled "Organiser buttons".

## Open Questions

- **Which wake method in D15.** This is decided by hardware check 1.1 in
  `core-data-model`, as planned (the owner chose not to test it early); both
  paths are designed.

### D38. Copy and paste (owner, 2026-12-12)

> **Superseded in part by D40 (owner, 2026-12-14):** Copy stays last in every app's Details; the strip gains Share and Look Up and a Paste icon; a long press on a space shows Paste.

One clipboard, held in PSRAM by `PimService` (a `std::string` in the PSRAM
allocator, capped at 64 KB; a copy that would pass the cap keeps the first
64 KB, cut between characters). RAM only, so sleep or a restart clears it
(owner); nothing is written to the card.
- **Sources:** the reader's selection buttons gain Copy (organiser builds),
  using the same selected text as Notes; the styled note editor's selection
  gains Copy and Cut; Details on a note, task, event or contact gains Copy
  (the whole text: title, a blank line, then the body as plain text; contacts as their
  display name and fields one per line).
- **Paste:** in the note editor at the caret (plain text, inserted as typed
  text with the current styles off), and in single-line fields at the caret,
  cut to the field's limit and to one line (line breaks become spaces).
- **Single-line fields:** the organiser's keyboard screens get Paste (and Copy
  of the whole field) under `CROSSPDA_PIM`. CrossPoint's own fields (Wi-Fi,
  OPDS) get them only if the keyboard hook is shared cleanly; otherwise they
  are left out.
- **X4/X3:** organiser-only code; new labels reuse existing strings where
  they exist. 17.1 added "Copy", "Cut" and "Paste" (+160 B; Details reuses
  "Copy", the confirmation reuses "Done").
- **Why RAM only:** the owner chose phone-like behaviour; a card file would
  add a write per copy and a privacy question for private items.
- **Private items:** copying a private item's text is allowed only while
  private items are shown, as for any other use of them; hiding them or the
  PIN lock clears the clipboard.
- **As built (17.1):** Copy, Cut and Paste sit in the editor's suggestion
  bar (shown for a selection, or for a long press on an empty spot when the
  clipboard has text); that bar's space is now always kept in the editor so
  the text never jumps. Editor Copy and Details Copy share one plain-text
  path (`appendPlainLine`): list and checkbox marks are kept ("- ", "1. ",
  "[ ] "), headings become plain text, images and attachments their names.
  Pasted lines become plain paragraphs (Markdown characters escaped), lines
  that can't be plain text where they land (a fence inside code) are
  skipped, and heading-start spaces are trimmed. Paste splices once and
  reindexes once (a 65 KB, 2,467-line paste at the top of a 200 KB note took
  1.7 ms on the PC) and checks PSRAM for everything it allocates before
  changing anything. Cut is refused when the selection is over 64 KB, so no
  text is lost. The Details confirmation is the existing modal message.
- **As built (17.2):** the reader's selection bar gains a 5th button, Copy,
  after Notes (organiser builds; about 80 px wide each in portrait, labels
  wrap to two lines; four buttons when Lookup is absent); it copies the same
  text as Notes and shows the reader's short "Done" message. In single-line
  fields a long press shows the same bar: Copy (the whole field) and Paste
  (`pim::ui::pasteSingleLine`: at the caret, breaks and tabs to spaces, cut
  between characters to the field's byte limit). The organiser fields that
  used CrossPoint's keyboard (search, owner info, alarm label, place rename)
  moved to the organiser editor's title mode so they get Paste with no
  shared-code change; search keeps typing aids off, the other three now get
  them (capital at the start, suggestions). Left on CrossPoint's keyboard,
  without Paste: the date fields (short, numeric), the PIN pad, and
  CrossPoint's own fields (Wi-Fi, OPDS, passwords). The suggestion band is
  now kept in title mode too, so fields without typing aids (search, phone,
  email) have 64 px less text area.

### D39. Selection popup, Look Up and Share (owner, 2026-12-13; planned)

> **Superseded in part by D40 (owner, 2026-12-14):** the popup is for books only (Copy, Share, Highlight, Look Up); the editor and fields keep the actions in the word strip with a Paste icon; item views show them in the action bar; "Highlights to Notebook" stays; group 18 is replaced by group 20.

Replaces 17.1's Copy/Cut in the word strip with a popup at the selection,
and turns Paste into an icon (owner: Paste in the strip is quick, but it
should not take a word's space).
- **Popup:** a row of buttons drawn just above the selection (below it when
  the selection is near the top), in the look of the book's selection bar
  (`ClipSelectionActivity`). Editor: Cut, Copy, Look Up, Share. Views: Copy,
  Look Up, Share. A tap elsewhere or a key hides it. One partial refresh to
  show and one to hide.
- **Paste icon:** a clipboard icon (about 48-56 px) at the right end of the
  suggestion strip, only while the clipboard has text; one tap pastes at the
  caret. One-line fields get the same; fields without suggestions show the
  icon alone. 17.1/17.2's long press for a Paste-only bar goes away. The icon
  is drawn in the organiser's icon set (X4 Pro only).
- **Look Up:** the organiser already opens the user's dictionary for word
  suggestions (`PimService`); the lookup uses `Dictionary` and shows
  CrossPoint's `DictionaryDefinitionActivity` over the screen (about 32 KB
  while a compressed dictionary is unpacked, from PSRAM). Hidden when no
  dictionary is installed. The word is the selected text, trimmed of
  punctuation; a phrase is looked up as typed.
- **Share:** a popup of Note, Task, Event, Contact, then New or Add to.
  - New note: the text is the body, its first line the title. New task or
    event: the text (one line, cut to the title limit) is the title; an
    event gets today's date with no time, like New in Calendar's day view.
    New contact: the text is the name. A new note or task saves and stays
    on the screen with "Done"; a new event or contact opens in its editor
    to add a date or a number, and Back returns to where the user was
    (owner, 2026-12-13).
  - Add to: the link search (D36), limited to that kind; the text is added
    on a new line at the end of the note body, or of the task's, event's or
    contact's notes. From a book, note targets use 13.1's quote-and-chapter
    form.
- **Long press in views:** note, task, event and contact views need a word
  under the finger: the note view through the same wrapped lines as the
  editor's `StyledTextArea`; item views through their row text. A long press
  selects the word and shows the popup; dragging the ends as in the editor.
- **Books:** the bar becomes Look Up, Clip, Bookmark, Copy, Share; 13.1's
  Notes button goes. Share, Note offers New or Add to as everywhere else
  (owner, 2026-12-13); the text keeps 13.1's quote-and-chapter form, and
  13.1's "one note per book or per highlight" setting is removed in 18.5
  (its row and labels go, saving X4/X3 bytes if they are shared; the
  notebook setting stays). The reader-to-notes spec was amended to match.
- **X4/X3:** the book bar is shared code; everything new is under
  `CROSSPDA_PIM`. New labels: "Share" and "Add to" (about 168 B of the 250 B
  left); Look Up, New, Note, Task, Event and Contact already exist.

### D40. Owner UI review of 2026-12-14 (planned, not approved to build)

The owner reviewed the whole interface of the latest build and wrote the
review in `docs/owner-ui-review-2026-12-14.txt`. Answers given the same
day settle its open points (below, "owner"). This note records what changes,
by area; the specs carry the behaviour. Everything is organiser-only
(`CROSSPDA_PIM`, X4 Pro): X4/X3 code cost 0. **Labels are the exception:**
this review needs roughly 40-60 new labels (Agenda, Move, New notebook,
Existing, Modify link, Remove link, Edit link, Week today, Every X day, Event
time, Location, Job title, the phone and email labels, Bookmarks, Highlights,
Transfer, Highlight, Device Display, Connectivity, the new button actions...),
about 3.5-5 KB on X4/X3 at about 84 B each, against about 250 B left. So the
label build gate (news-reader D10, task 1.1) must come first; without it
none of these groups fits the X4/X3 flash rule. Removing templates and Copy
to note gives back a few labels.

**Text selection and the word strip (replaces D39 for the editor):**
- Editor and single-line fields: while text is selected the word strip shows
  Cut, Copy, Paste, Share and Look Up (owner: "as in the review"). A small
  clipboard icon shows in the strip whenever the clipboard has text (owner:
  "Review, plus Paste icon"); a long press on a space shows Paste.
- A long press on a word highlights it with drag handles (editor, item
  views, books). Tapping text puts the caret at the tapped place, in the
  editor and when opening it from a note's view; tapping an empty ruled line
  below the text adds empty lines up to it (assumption).
- Item views have no word strip: while text is selected, the record's action
  bar shows Copy, Share, Look Up (and Back to end the selection). Default,
  the owner can change it.
- Books: a popup at the selection with Copy, Share, Highlight, Look Up
  (owner); Clip and Bookmark leave the popup. Share from a book shows no
  keyboard for New note and New task, which save at once (as D39). New
  event and New contact open their editor, and Back returns to the same
  book page (owner, 2026-12-14).
- Look Up and Share are as D39 otherwise.
- **As built (22.1-22.3, 2026-12-15):**
  - Caret: tapping the editor's text already placed the caret (11.x);
    tapping an empty ruled line below the body now adds empty lines down
    to it (`StyledTextArea::emptyRowsBelow`), past a third of a line of
    slack under the last line; in an empty note, from the first line. A tap on the note view opens
    the editor at that place: `pim::ui::noteSourceAtX()` finds the source
    byte on the laid line, `StyledDoc::posAtSource()` turns it into the
    caret (`PimEditorActivity::startAt()`); below the last line of the last
    page (with the same slack, or anywhere in an empty note) it starts at
    the end with the empty lines added. A long press routed as a tap opens
    at the end, as before. A run the editor shows as written (a link)
    maps byte for byte; a placeholder goes to its start.
  - Actions bar: five slots, Cut, Copy, Paste, Share, Look Up, each shown
    only when it acts (Look Up needs a dictionary; Share and Look Up are
    left out on the number pads). Single-line fields have no selection: a
    long press puts the caret there and shows the bar, Cut and Copy take
    the whole field and Look Up the word at the caret (`pim::ui::wordAt`),
    hidden when the press was not on a word.
    A long press on a space shows Paste alone, as 17.1's bar did.
  - Paste icon: a clipboard drawn with rectangles (no icon generator on the
    build host) in a 64 px slot at the bar's right end while the clipboard
    has text; the three suggestions share the rest. Fields without typing
    aids show the icon alone.
  - Share: built in 22.4 (below); until then the slot was greyed.
  - Look Up: CrossPoint's `DictionaryWordSelectActivity` with no page
    behind it, given the query (`pim::ui::lookupQuery`: ends trimmed of
    punctuation, line breaks as spaces, at most 64 bytes). It opens the
    dictionary, builds a missing index with its "Indexing" popup, shows
    `DictionaryDefinitionActivity`, and frees everything when it finishes;
    the editor then redraws in full and checks the word sources again, so
    an index the lookup built turns on word suggestions. The selection is
    copied for it only up to 256 bytes. Nothing new is held while the
    editor is open. Lookups from a private item are not saved to CrossPoint's vocabulary
    history (owner, 2026-12-15): the record screens mark the editors they
    open for a private note, task, event or contact
    (`editsItem()`), and `DictionaryWordSelectActivity` has an
    organiser-only `skipVocabulary()`; other lookups are saved as before
    when the setting is on. "Look Up" reuses the ungated `STR_LOOKUP`; one new label,
    `STR_PIM_SHARE`.
- **As built (22.4-22.5, 2026-12-15):**
  - Share is a screen, `ShareScreen`, opened over the editor or an item
    view: the text's start on up to three lines, then Note, Task, Event and
    Contact; a tap offers New or Add to in a popup. Back closes it. It is a
    screen, not a popup, because the editor is not a `PimScreen` and has no
    popups, and Add to needs the link search over it. Screens opened over
    another activity (`PimScreen::openOver()`) close with Back and turn the
    app strip off, which would otherwise close the editor below unsaved.
  - The text rules are `lib/PimUi` `PimShare.*`, PC-tested: a new note as
    `noteFromEditor`; a task or event title as one line of plain text
    (markers hidden, lines joined) cut to 60 bytes at a word; a contact's
    last word is the last name, the rest the first name; Add to puts the
    text on a new line at the end of the body (the note, or the notes), CR
    LF if the body uses it.
  - New note or task: saved in the default notebook, private if the text
    came from a private item, then "Done" (`STR_DONE`), and Share closes.
    New event: today, all day (the date picker first when there is no
    clock). New event or contact: its view opens over Share and Back from
    it closes both; in that view New is greyed, Delete closes it, and page
    turns leave the history alone.
  - Nothing opened over the editor may leave it, or its unsaved text is
    lost: a `PimScreen` pushed from one opened over is opened over too
    (`PimScreen::startActivityForResult`, through an organiser-only
    `Activity::openOver()`), so the link search, date picker and the new
    item's view are covered. Opened over, the app strip is off, button
    actions other than Previous, Next and Jump to today do nothing, the
    Home gesture is taken, linked rows don't open, Link goes straight to
    Existing, and a change to one date of a repeating event changes the
    series (its copy could not be shown in place).
  - Auto-sleep: on the organiser build `ActivityManager::preventAutoSleep()`
    asks every activity on the stack, so the editor below Share or Look Up
    still keeps the device awake. The default build is unchanged.
  - Add to: `LinkSearchScreen` for that kind, leaving out only the item the
    text came from (the view's, or the editor's through
    `PimEditorActivity::editsItem()`); its linked items are offered; done
    tasks are left out as in Link. The editor offers Share only when the
    selection has plain text.
  - Item views (owner, 2026-12-15: "handles now"): a long press on a word
    of the title, a line's value or the notes selects it white on black,
    with the editor's handle under each end (`pim_text::drawSelectionHandle`
    and `onSelectionHandle`, shared with `StyledTextArea`). Dragging a handle
    moves that end across lines; the ends swap when they cross. A long press
    on another word of the same block extends to it, across lines and
    styles, so a selection can also be made without dragging. A selection
    stays in one block: the title, one labelled value, or the notes (in the
    note view, the body on the page shown). This is the simplest rule: the
    labelled values are separate fields, and copying across them would mix
    labels and values. Only what a line shows before a "..." can be picked,
    and the band stays inside each line's shown text. The range rules are
    `lib/PimUi` `PimViewSelection.*` (PC-tested): spans of text in one
    joined string, blocks, the word at a press, extending, moving an end,
    each span's part, and the text (lines joined with a space). The views
    note each line or piece they draw (`PimRecordScreen::addWordSpan`, a
    copy of the text, rebuilt each drawing), and the loop task measures as
    it was drawn.
  - While text is selected, the action bar is Back, Copy, Share, Look Up
    (Look Up only with a dictionary). A tap on the content only ends the
    selection, and does nothing else (owner, 2026-12-15); a long press off
    any word does the same. Back and a page turn end it too. The handles
    and these taps reach the view before its controls
    (`PimScreen::wantsTouchFirst()` and `takeTouch()`).
  - Look Up from a private item skips the vocabulary history. Add to from a
    private item may pick any item (owner, 2026-12-15: "Any item"); the
    text then belongs to that item and is learned for word suggestions like
    any of its text.
  - Share is offered only in editors of item text (owner, 2026-12-15): a
    note's body and title, and task, event and contact fields, new items
    included. Search, notebook, category and place names, alarm labels and
    owner info have none. The callers mark item text with
    `PimEditorActivity::editsItem()`.
  - Home: on the organiser build the Home gesture or key does nothing while
    an organiser editor is anywhere on the activity stack (the editor, Look
    Up over it, nested editors, Share over it), as going home would drop
    its unsaved text (`Activity::blocksHome()`). Known limit: the power
    button's sleep and low-battery sleep still clear the stack and lose
    unsaved editor text, as before.
  - Book Share is task 27.5.
  - One new label, `STR_PIM_ADD_TO` ("Add to"); the rest reuse
    `STR_PIM_SHARE`, `STR_PIM_ROLE_*`, `STR_PIM_NEW`, `STR_DONE`,
    `STR_PIM_COPY` and `STR_LOOKUP`.

**Fields:**
- Email: a simple suggester in the word strip: "@" after the first part,
  nothing just after "@", then endings (".com", ".co.uk", ".mail" and the
  common second-level domains) once "." is typed after "@", narrowed by
  what follows. A fixed list in `lib/PimUi`, PC-tested.
- Phone fields: a number pad with digits, a space and OK; "+" is added for
  international numbers (not in the review; default, the owner can change
  it).
- Typed dates: a number pad and the pattern from the user's date order
  (DD/MM/YYYY and so on), filled in as digits are typed.
- Date picker (new screen, `lib/PimUi` layout plus a PimScreen): years row
  (this year, next year, Other... as a popup of years), months grid 6 x 2,
  days grid 6 per row, all at least 48 px. Used by Other date..., the
  event date in the Event time popup (assumption, beyond the review), and
  the Calendar's Go to.
- **As built (20.1-20.4):** all three field kinds are
  `PimEditorActivity::Field` values on the Title mode editor, so the
  Copy/Paste bar (17.2) works in each:
  - Phone: a 4 x 4 pad (1 2 3 Del / 4 5 6 + / 7 8 9 Space / 0 OK), flash
    tables; Space is a Normal key, as the SDK draws KeyKind::Space with no
    label. Paste keeps only digits, "+" and space
    (`pim::ui::keepAllowed`). Used for every contact phone label.
  - Date: the same pad with blanks for "+" and Space. The digits fill the
    pattern of the date order (`lib/PimUi` `PimDateEntry.*`): "24/0" then
    the pattern's remaining letters "M/YYYY" greyed after the caret. A
    digit that makes no month or day (13, 32, 31 April, a day in February
    starting with 3) is refused, as is a four-digit year before 1900 or
    one that leaves 29 February in a common year; a two-digit year is left
    to the parser. A starting date the pad couldn't have typed starts it
    empty. OK greys until the day and month (no year), a two-digit year or
    a four-digit year are in; year-month-day needs all eight digits, as
    four make only the year. A contact date's pad has a No year key
    (owner 2026-12-15, built in 21.6) in the "+" slot: it switches to
    DD/MM, MM/DD or MM-DD, OK after 4 digits (year-month-day drops digits
    typed so far, as they were the year; the other orders keep the day and
    month, and finish if both are in); a year-less date stored in
    year-month-day order opens with no year. The
    text goes to the existing `parseTypedDate()` / `parseContactDate()`,
    which keep their meaning of a missing or two-digit year. Replaces
    KeyboardEntryActivity in `PimScreen::typeDate()` (Other date..., Go
    to, an event's Date, Schedule it) and `typeContactDate()`.
  - Email: the suggestion bar shows `pim::ui::suggestEmail()`
    (`PimEmailSuggest.*`): "@", nothing after "@" until a ".", then
    endings from a fixed list (".co.uk", ".com", ".mail" first, in the
    owner's order, then ".net", ".org", ".org.uk", ".uk", ...), narrowed
    by what follows the first "." after the "@" (either case) and
    replacing it; no space is added. No capitals or double-space full stop
    in these fields.
  - Date picker: `DatePickerScreen`, opened by `PimScreen::pickDate(title,
    initial, onDate)`; not yet used (group 21 wires it in). Layout and taps
    are `lib/PimUi` `PimDatePicker.*`: on the 480 x 800 content area rows
    are 57 px and day boxes 75 px wide. One tap area covers the content
    (46 boxes is more than UiAppHost's 26), as in the Calendar. Other...
    lists this year - 50 to + 20; once a year is picked from it the box
    shows "2031..." chosen. With no clock it starts in the build year.
    Tapping a day returns the date at once; Back returns nothing. Month names are the organiser's English names, as
    elsewhere.

**Details, links and views:**
- Details menus are the owner's lists:
  - Notes: Move (Move to notebook: the notebook list; New notebook: the
    new-notebook flow, then the note is moved into it), Link, Private, Copy.
    "Also a" is removed (owner: "Exactly as the review"; Copy kept, owner
    2026-12-14).
  - Tasks: Title; Due date (Today, Tomorrow, Week today = the same weekday
    next week, Other date... = date picker, No due date); Priority 1-5 and
    No priority; Repeat (Does not repeat, Every day, Every week, Every 2
    weeks, Every month, Every year, Every X day = weekly on ticked weekdays
    (assumption: how "Every X day" is read),
    the RRULE BYDAY that `PimRecurrence` already supports); Category (New,
    Existing, No category); Link; Private.
  - Events: Title, Event time (a popup with the date, through the date
    picker, and the start and end), Repeat (as tasks), Location, Category,
    Link, Private.
  - Contacts: First name, Last name, Company, Job title, Phones (Mobile,
    Work, Home, Main, Fax, Phone), Emails (Email, Work email, Home email),
    Address, Birthday, Anniversary, Postcode, Custom field, Link.
  - Copy (the whole item, as 17.1) stays last in the Details of all four
    apps (owner, 2026-12-14). "Also a" goes from every app; Link, New covers
    adding a related task, event or note (owner, 2026-12-14). Every app
    has Move (owner 2026-12-15, "Keep Move for all"; first planned as
    notes only).
- Link: New (New note, New task, New event) creates the item linked to the
  open one, in its notebook, and opens it; Existing opens the link search
  with all four tabs. D32's role-suited actions and Add note go.
- A long press on a linked item opens "Modify link": Edit linked item
  (opens it for editing; Back returns), Edit link (the link search, on the
  item's tab; the item chosen is linked in its place; owner 2026-12-18) and
  Remove link (the item is kept).
- Tasks Show (owner 2026-12-18): a popup "Showing: <status>", "Due:
  <range>" and the sort swap; the first two each open their own popup
  (Open tasks / Completed tasks / All tasks; Any date / Last 30 days / Next
  30 days) with the current one focused. Both are kept in RAM like the
  status was (`PimService::taskShow`, `taskRange`). Completed mirrors Open
  (`pim::ui::TaskShow::Completed`); the range (`pim::ui::TaskRange`,
  `dueInRange`) keeps undated tasks, filters each row by its due date (a
  repeating task's missed and next rows separately, but a missed row stays
  whenever its next row is shown, as the next waits on it), and acts as Any
  while today is unknown.
- Views show labelled fields, and tapping a field opens its editor straight
  away. Task view: Title, Due (Next when repeating), Repeat, Category,
  Priority as 1 2 3 4 5 with the current marked, subtasks, linked items; no
  Done or Skip beside Repeat (a repeating task is done with its tick box;
  Skip goes: default, the owner can change it). Event view: Title, Event time, Repeat,
  Location, Category, linked items; tapping an event in the Calendar edits
  it. Contact view: every field with a value and its label (Company:, Job
  Title:, Mobile:, ... Postcode:, Custom field labels).
- New in Tasks opens a new task with the keyboard for its title, no menu
  (the menu was the templates popup).

**Categories (extends D28 to every app):**
- Store tags, at most one per item, shared by notes, tasks, events and
  contacts (owner: "Yes, notes too"). No store format change: tags already
  attach to any item.
- Filters list All, None, then the categories by name, paged with Previous
  and Next past the popup's size. A new item takes the filter's category; a
  subtask takes its parent's, and changing a parent's category changes its
  subtasks' too (default, the owner can change it).
- Notes' title bar: a Notebooks button on the left (today's picker) and the
  category filter on the right. Tasks and Contacts: the category filter
  ("All" in Contacts opens it). Calendar keeps its Events / Tasks switch.
- A Category screen: the categories as a list with a search row, from
  Details, Category, Existing.
- **As built (21.1-21.3, 2026-12-14; owner answers 2026-12-15):**
  - Categories: `lib/PimUi` `PimCategories.*` works on any item
    (`matchesCategory`, `categoriesMatching`, `setCategoryWithSubtasks`);
    no store format change. Notes, Tasks and Contacts each keep a filter in
    RAM (`PimService::categoryFilter(app)`), All after a restart, as the
    notebooks: two 3-entry arrays in the PimService singleton (a filter and
    its name), 96 B of static RAM on the X4 Pro only (data+bss 115,852 B at
    50837f37, 115,948 B now), so the title
    row can draw the name without reading the store. The filter popup
    (`PimScreen::pickCategoryFilter`) shows All, None, the categories, and
    Previous / Next lines when they run over (`filterPage`, 10 lines a
    page); the title row says "None" too. The old 40-category cap is gone.
    Contacts now lists every notebook and New puts a contact in the default
    notebook. New items made in a filtered list take the category; a new
    subtask takes its parent's, and setting a task's category sets its
    subtasks' (owner 2026-12-15: keep the cascade; a subtask has no
    Category line, D27). Category in Details (tasks and events among their
    own lines; notes and contacts after Move, owner 2026-12-15): New
    category, Existing category (the new `CategoryScreen`: search row and
    paged list) and No category.
  - Notes: a Notebooks button left of the category filter, naming the
    notebook shown ("Notebooks" for All), opens the notebook picker.
  - Details: "Also a" and the Notebook line are gone. Every app has Move
    (owner 2026-12-15, "Keep Move for all"): Move to notebook (the picker)
    or New notebook (a name; an existing notebook of that name, ASCII case
    ignored, is used, otherwise a new top-level one, deleted again if the
    move fails). Contacts keep Private (owner 2026-12-15). An item that
    already has several roles keeps its other roles' settings lines.
  - Link: New (New note, New task, New event: made in the record's
    notebook, linked and opened; with no clock an event asks its day in the
    date picker) and Existing (the link search, all four tabs). D32's
    role-suited actions, Add note and their labels are removed
    (`pim::ui::linkActions` too). A long press on a linked item opens
    Modify link: Remove link (`pim::ui::unlinkItems`, both directions; both
    items kept) and Edit link (opens the item's view, where each field
    edits with a tap; Back returns). Record views always take long presses;
    `PimScreen::loop()` routes a long press that no area takes again as a
    tap, so every other control behaves the same. The "N more linked
    items" list is an option popup, which has no long press: Modify link
    is reached from the view's own rows only.

- **As built (21.4-21.6, 2026-12-15):**
  - Views: `PimRecordScreen` gives every record view the same pages
    (`registerPages`, `layoutPages`, `drawPageArrows`; Previous/Next with
    the arrows or side buttons, the page kept for Back) over blocks
    (`lib/PimUi` `PimViewPages.*`: `pageBlocks` splits by height and by
    UiAppHost's 26 tap areas, so many subtasks page too; `wrapLines` wraps
    notes into one-line blocks, so a long note runs on to the next page
    instead of being cut at 3 lines, at most 400 lines). Labelled lines are
    "Label:" in small text with the value beside it (`drawLabelled`).
  - Task view: tick box and title, then Due (Next when repeating, with a
    Missed line under it when one is missed), Repeat, Category (a
    subtask's is its parent's and doesn't tap), Priority as 1 2 3 4 5 with
    the task's filled, an Event line if also an event, the notes, the
    subtasks (2 tap areas each) and the linked items. Each line taps
    straight into its choices; Done and Skip are gone from the view, and a
    repeating task is done with its tick box (`tickTask` completes the date
    due). Skip missed date is in Details (owner 2026-12-15), listed after
    Repeat only while a date is missed; it calls `handleTaskOccurrence(...,
    false)`, already tested in `RepeatStoreTest` "Skipping".
  - Task Details: Due date offers Today, Tomorrow, Week today (the same
    weekday next week), Other date... (the date picker) and No due date.
    Repeat offers the owner's list with Every X day: the weekdays as
    "[x] Monday" lines and Done, kept as `FREQ=WEEKLY;BYDAY=...`
    (the label stays "Every X day", owner 2026-12-15;
    `RepeatChoice::Weekdays`, `setRepeatWeekdays`, `setEventRepeatWeekdays`;
    a weekly rule on only the due date's weekday still reads as Every
    week). **Not built: "No priority"** (owner's list): the record format
    reads an absent or out-of-range priority as 1 (spec "Default
    priority"), so "none" needs a format change; Priority offers 1-5.
  - Event view: title, then Event time (the time, the day on the line under
    it, the event's own zone in small text when it differs), Repeat,
    Location and Category ("None" when empty), then the weather, Due if
    also a task, the notes and the linked items. Event time (view and
    Details) opens Date: (the date picker; a series asks Only/All as
    before), All day, Start and End. Details is Title, Event time, Repeat,
    Location, Category, then the shared lines; the separate Date and Time
    lines are gone. "Tapping an event in the Calendar edits it" is read as:
    the tap opens this view, where each line edits with one tap.
  - Contact view: every field with its label, Company and Job title first
    (the company only when it isn't the title) and Postcode on its own line
    after the address (`contactLines(..., labelled)`); the subtitle under
    the name is gone. Details is the owner's list: First name ... Anniversary,
    Postcode (on its own), Custom field (the four fields, then Custom
    labels), then Move, Category, Link, Private, Copy.
  - Contacts index (owner 2026-12-15): 13 cells, A-B to W-X, then YZ#
    holding Y, Z and digits/symbols, so each cell is 48 px or more in
    portrait; YZ# splits into Y, Z and #. Greyed where no contact is. An
    accented Latin initial folds into its letter through a 192-byte flash
    table for U+00C0-U+017F (`kLatinFold` in `PimContacts.cpp`: É to E,
    Ø and Œ to O, ß to S, Þ to T); other scripts go under #. A group lists only its contacts and the index shows its letters; a
    letter lists only that letter (tapping it again returns to the group);
    Back (shown even with nothing behind) goes letter, group, all. The
    group and letter are kept in the history anchor's time (group + 1 in
    the low byte, the letter above it), so Back from a contact returns to
    them. With at most 12 rows (`PimListScreen::kMaxRows`) plus the 13
    cells, the list uses 25 of its 26 content tap areas.
  - Follow-ups after review (2026-12-15): moving a series on chosen days
    rotates the days with it; choosing days moves an event's start (or a
    task's due date) to the first ticked day on or after it, and only its
    own weekday is saved as plain weekly; tappable view lines are at least
    48 px; a note past 400 lines ends with a "..." line; the due-date
    picker opens at the date shown (Next for a repeating task).

**Contacts list index:** the right-hand index lists letter groups plus
"#0" (digits and symbols). Tapping a group lists only its contacts and
splits the index into its letters; tapping a letter lists only that
letter; Back returns to all. Replaces the letter jump of D29.

**Calendar:**
- Action bar Back, Previous, New, Next; Previous and Next move a day, a
  week or a month by view, without limit. Show... goes: private records
  follow the global private setting (assumption, beyond the review), and
  day hours and Month marks or titles move to Settings, Organiser. Go to:
  tapping the date in the title opens the date picker (owner, 2026-12-14).
- Day view hours and the Week grid's hours are separated by the note
  body's dotted lines.
- Week grid in Tasks mode becomes a list: each date on the left with its
  tasks grouped under it.
- **As built (23.1-23.2, 2026-12-15):**
  - Action bar Back, Previous, New, Next; Previous and Next use the view's
    `step()`, as Left and Right already did. A tap on the title tab (the
    day, the week's number or the month) opens the date picker
    (`PimScreen::pickDate`); `PimScreen` gained `titleTappable()` and
    `onTitleTap()`, a frame tap area over the tab only, so the Events /
    Tasks switch keeps its slot. The typed Go to is gone.
  - Show... moves to a new page, Settings > Organiser > Calendar
    (`SettingsPage::Calendar`, rows in `lib/PimUi` `PimSettingsRows`,
    PC-tested): Day starts (00:00-23:00), Day ends (01:00-Midnight), Month
    (Marks / Titles), then a "Views" header and a row per view, the shown
    ones first in the view row's order, each saying "Week: shown" or
    "Week: hidden" and opening Hide / Show / Move left / Move right (only
    what it can do; the last shown view can't be hidden). Choosing a start
    at or after the end moves the end an hour after it, and an end at or
    before the start moves the start an hour before it, so the two rows are
    independent single choices. Saved at once in settings area 8, which
    already stored these fields: no record format change. A Calendar left
    in a view that is then hidden reopens in the row's first view
    (`onEnterScreen` already did this).
  - Private records: the Calendar's own toggle is gone; they follow the
    global setting (Settings > Organiser > Security, with a PIN).
  - The Day view's and Week grid's hour lines are `pim_text::drawRule`,
    the note body's dotted line, instead of a solid light grey line.
  - Week grid in Tasks mode (`weekTaskPage` in `PimCalendarWeek.cpp`): no
    day strip; per day with tasks, a DayHeader box 96 px wide on the left
    beside its first task (again at the top of a page if its tasks run on)
    and its tasks as full rows on the right; days without tasks are left
    out. The date box opens the day, as the strip did; a row opens the
    task. Paged like the Day view.
  - Follow-up (review, 2026-12-15): `PimScreen::typeDate()` is deleted, as
    nothing calls it now (the earlier notes that name it describe what was
    built then; `parseTypedDate` stays in `lib/PimUi`, tested, unlinked).
    An empty Tasks list (Day view or Week grid) says "No tasks here"
    (`STR_PIM_NO_TASKS`) where the list starts. Tapping the only shown
    view's row says "At least one view must be shown" (new
    `STR_PIM_ONE_VIEW_SHOWN`). View names are
    `pim_rows::calendarViewName()` in `PimRowText`, shared by the Calendar
    and Settings. Hour-line dots fall on every 4th x, so the Week grid's
    columns line up.
  - Labels: no new strings in 23.1-23.2. Removed `STR_PIM_GO_TO`,
    `STR_PIM_DAY_HOURS_FORMAT` and `STR_PIM_MONTH_FORMAT`; the rows reuse
    `STR_PIM_CALENDAR`, `STR_PIM_DAY_STARTS`, `STR_PIM_DAY_ENDS`,
    `STR_PIM_VIEW_MONTH`, `STR_PIM_MARKS`, `STR_PIM_TITLES`,
    `STR_PIM_VIEWS` and the view-shown formats.

**Agenda (replaces Today and D9's timeline):**
- Renamed Agenda in the strip (order Agenda, Calendar, Contacts, Tasks,
  Notes; owner). One day per page: the date, the day's weather under it,
  then entries in time order with a thin vertical line, no grouping by kind
  and no battery. Earlier/Later move a day; reach 1-7 days back and forward
  (Settings, Organiser, Agenda view; "None" stops at today).
- Entries: alarms (repeating ones every day), timed tasks, events,
  birthdays and anniversaries, notes and contacts at their creation or edit
  time, reading at the time a book was opened, and today's floating tasks
  at the current time. An event made for a later day appears on that day
  only (creation of events is not an entry).
- The review's third example is labelled [Today] but shows later times; it
  is read as the previous day (assumption, owner answer 8).
- **Reading needs a record that does not exist:** CrossPoint keeps recent
  books, not when they were read. Plan: a small append-only log
  (`/CrossPDA/reading.log`: time, book path hash, title; one line per
  opening, merged when the same book is reopened within 30 minutes),
  written from the reader's open path behind `CROSSPDA_PIM` (a flagged hook,
  0 on X4/X3), trimmed to the Agenda's reach.
- The page builder keeps D9's "build only what is shown" rule; the anchor
  becomes a date.
- **As built (24.1-24.3, 2026-12-15):**
  - Reading log: `lib/PimUi` `PimReadingLog.*` over `pim::FileSystem`
    (PC-tested on the memory card). A line is
    `<UTC ms>\t<book path>\t<title>\n`: the path, not its hash, so tapping
    a reading entry opens the book even after it has left the 10 recent
    books; the path also serves for merging. The title is cut to 80 bytes.
    A new line is not written when the last line is the same book less
    than 30 minutes earlier (and no cut line follows it). A cut line is
    ended with a newline before the next one unless the trim rewrote the
    file. Before a write
    that would take the file past 8 KB, the file is read into one PSRAM
    buffer and rewritten with the lines of the last 8 days (7 back and
    today: the longest reach, so a reach raised later still shows them),
    at most 4 KB of the newest. FAT has no safe rename (D2), so a power cut
    during that rewrite can lose the log; it is only a history. A cut last
    line gets a newline before the next one, and is never read. The hook
    is one guarded call in `ReaderActivity::rememberBookOnceRendered()`
    (once per opening, after the first page is drawn):
    `PimService::bookOpened()`. Nothing is written without a trusted
    clock. The log stays plain text and its entries are shown whatever the
    private setting (owner, 2026-12-15). CrossPoint's `reading_sessions.jsonl` was not reused: it is
    written at the end of a measured session, never trimmed, and JSON.
  - Day builder: `lib/PimUi` `PimAgenda.*` builds one day from that day's
    occurrences, two time-index queries, `tasksDueBetween(day, day, today)`
    and one pass for birthdays. Tasks have no time of their own, so a "timed task" is a
    task that is also an event: it is listed once, as its occurrence, with
    the task icon. Tasks follow the Calendar's Tasks mode, as the old Today
    did (`tasksDueBetween`): a dated task on its due date; a repeating one
    on each date due, but before today only on its latest missed date;
    every undone task due earlier, floating or not, also on today. Today's
    tasks are at the current minute (refreshed each time a page is built),
    after everything else at that minute, the oldest due first; other
    days' at the top of the day. Undone tasks with no due date are on
    today only, at the current minute after the dated ones, in the Tasks
    list's default order (priority, then title; subtasks not grouped under
    their parent), with the usual private and notebook rules (owner,
    2026-12-15). Done tasks are at their completion. Notes
    and contacts are at their latest creation or change, on that day only;
    an item that is also a task or event is listed as that. Alarms are
    listed from today on only (the settings say nothing about the past); a
    one-time alarm on the day `nextAlarmTime()` gives. Reading entries come from the
    log. The Today timeline's area 3 settings are read as the Agenda view:
    days back and ahead capped at 7 (the 30 and 90 day defaults read as 7;
    0 is None), Due tasks and Completed tasks as the Tasks choice, Notes,
    Birthdays, Notebooks and the weather switch. The old past/future event
    switches are ignored (D40's list has none). Until the Agenda view
    rows (task 25.1), the Today > Timeline days choices above 7 act as 7,
    and the Today > Widgets row is hidden (the Agenda has no widgets; the
    stored widget settings are kept).
  - Screen: `AgendaScreen` (was `TodayScreen`; the Now block of widgets,
    `PimToday.*` and the timeline builder are removed, `PimTimeline.h`
    keeps only `LocalTime`). Rows: the date ("Sun 13 Dec 2026", with Today,
    Tomorrow or Yesterday at the right; tap: the Calendar's day), the
    weather (the day's high/low and rain chance; today also the nearest
    hour's symbol and temperature and the rain answer; tap: Weather), on
    today up to 3 rain warnings for outdoor events on later days, a light
    rule, then the entries: time at the left, a 2 px vertical line with a
    dot per entry, the kind's icon and the title, and at the right "Day 2
    of 3" or an outdoor event's rain chance (umbrella icon). Alarms open
    the Clock's alarms, reading entries the book. One tap area for the
    page (the row is found from y), so the 26-tap budget is not used up.
    A day with more entries than fit is shown in parts: an Earlier line
    starts a later part and a "N more" line ends a part; Earlier/Later
    still move whole days. Today opens at the part holding the current
    time. The history keeps date and part (`agendaAnchor`, parts up to 63),
    so Back returns to the same page; today opened at the current time
    keeps 0, so Back after midnight shows the new today; a kept page
    outside the reach shows today. A day with no entries says "Nothing on
    this day". A rain-warned event shows the umbrella in place of its
    event or task icon (one icon slot).
    With no 20 px contact icon, contact entries draw the Contacts app's 40 px icon
    at half size, and reading entries CrossPoint's 24 px book. The slot
    and title read "Agenda" (`STR_PIM_AGENDA`; the enum stays
    `AppSlot::Today`); new labels `STR_PIM_AGENDA`, `STR_PIM_YESTERDAY`,
    `STR_PIM_NOTHING_ON_DAY`.

**Settings (supersedes D37's tree):**
- System: Language, Keyboard layouts, Typing, Show hidden files, Show file
  extensions, Clock, Date order, First day of week, Check for updates, SD
  card firmware update, About.
- Device Display: Sleep screen, Sleep screen cover mode, Sleep screen cover
  filter, Quick resume on timeout, Hide battery %, UI theme, UI font,
  Restore light on wake, Night mode, Time to sleep.
- Reader: Text settings, Manage fonts, Reading orientation, Refresh
  frequency (1, 3, 5, 10, 15, 30 pages, Never), Images, Reader menu style,
  Customise status bar, Status bar position, Clear reading cache.
- Controls:
  - Home button: Tap, Double tap, Long press, each one of Launcher,
    Agenda, Refresh screen, Confirm, Toggle frontlight, Open reader, None.
    Long press defaults to the Agenda (owner, 2026-12-14: Agenda added).
  - Left and Right button: Tap and Hold, each one of Launcher, Refresh
    screen, Confirm, Toggle frontlight, Open reader, Previous page, Next
    page, New task, New note, New contact, New event, Calculator,
    Weather, None (Quick note removed, owner 2026-12-17: New note does the
    same). Toggle frontlight is offered only on boards with a frontlight,
    as in the Power lists.
  - Power button: Short click and Double click, each one of Toggle
    frontlight, Sleep, Next page, Refresh screen, Confirm, None.
  - Screen gestures: Touch controls On/Off; Next page and Previous page,
    each Tap, Swipe, Tap or swipe, None.
  - These lists replace D5's action list. Actions in today's list but not
    in these (Calendar, Contacts, Tasks, Notes, Library, Jump to today,
    Search, Sync) are dropped (Jump to today: owner, 2026-12-14; the
    Agenda slot does its job); a stored choice of a dropped action reads as
    the default. "Continue reading" is renamed Open reader. Home double tap
    needs a double-tap detector on the Home key (SDK input check first).
- Library: Use book metadata, Hide new files in recent, Clear read books
  from recent, Move finished books to Read, Refresh library.
- Organiser: Row size, Refresh frequency (On app switch, On changes,
  Manual), Highlights to Notebook (owner: kept, D18; one note per book in
  the chosen notebook, as well as the book's highlights), Agenda view (a
  fixed list that never reorders: Past events and Future events 1-7 days
  or None, Tasks All / Completed only / Due only, Notes created/edited,
  Birthdays/Anniversaries, Notebooks All or ticked, Weather), plus the
  Calendar options moved from Show....
- Weather; Security (applies to the whole device); Connectivity (Wi-Fi
  networks, CrossPoint sync, OPDS servers, Plugins).
- Settings that exist but are not in the tree (time format, units, day
  view hours, density...) go to the section of what they affect
  (assumption, beyond the review).
- Every settings screen, including CrossPoint's own (Language, Clock,
  Check for updates, Home button gestures, CrossPoint sync), uses the
  organiser's font and a Back row at the bottom with no "<" at the top.

- **As built (25.1-25.3, 2026-12-16):**
  - Tree: `SettingsScreen` lists System, Device display, Reader, Controls,
    Library, Organiser, Weather, Security, Connectivity; Weather and
    Security open their organiser pages directly and leave the Organiser
    page, which keeps Row size, Full refresh (Refresh after), Highlights to
    notes, Notebook for highlights, Agenda view and Calendar. "Device
    display" (`STR_PIM_DEVICE_DISPLAY`) is the organiser's name for
    CrossPoint's Display section, in the list and its title.
  - Agenda view (`SettingsPage::AgendaView`, was Today > Timeline; the
    Today page, its Widgets page and the widget rows are gone, the stored
    widget settings are kept): Past events and Future events (None, 1 day,
    2-7 days; area 3 tags 10-11 read as at most 7, default 7), Tasks (All,
    Completed only, Due only, from tags 4 and 7; both off reads as All),
    Notes created or edited, Birthdays and anniversaries, Notebooks,
    Categories (D41), Weather. The old past/future event switches have no
    row and are not used.
  - Buttons (`PimButtons`): the lists above, in that order. Values 15-23
    are added (area 4); a stored action a button no longer offers reads
    as its default and is kept: Quick note (7, owner 2026-12-17), and
    Toggle frontlight where `Frontlight.present()` is false
    (`setFrontlightPresent`, set in `main.cpp` after `Frontlight.begin`).
    The reader's and the organiser's Home pages stay separate (owner
    2026-12-17). Home double tap is area 4 tag 8, default
    None. New task, note and event are made in the default notebook (an
    event today, `newAppointment`), a new contact opens in Contacts.
    Refresh screen pushes a half refresh; Toggle frontlight calls
    `toggleFrontlight()` (main.cpp); Confirm does nothing on organiser
    screens (they have no selection).
  - Home double tap: the SDK reports Home taps and holds only
    (`wasHomeKeyTapped`, `wasHomeKeyLongPressed`); CrossPoint already
    times double taps in `HomeButtonInput` (350 ms) for the reader. On
    organiser screens `MappedInputManager` now runs the same classifier,
    so no SDK change. A tap waits 350 ms only while Home double tap has
    an action (`Activity::usesOrganiserDoubleTap()`).
  - Power button and Screen gestures stay CrossPoint's settings
    (`shortPwrBtn`, `doublePwrBtn`, `pageTurnGesture`,
    `previousPageGesture`, saved in CrossPoint's file). In the organiser's
    Controls their rows offer the owner's lists, limited to what the
    board offers (CrossPoint's `shortPowerButtonOptions()`); a value from
    CrossPoint's longer list (Footnotes, Bookmark, Inverted tap...) keeps
    its CrossPoint name until changed. The Taps and gestures group is
    titled Screen gestures. Power set to Page turn (or a click set to Next
    page) turns the page on organiser screens too, as in the reader.
  - CrossPoint's screens: `UiListActivity` opened from the organiser's
    Settings (`Activity::useOrganiserLook()`, set by
    `SettingsSectionScreen::startSettingsChild`) draws its rows in the
    body font with 48 px rows, a title with no "<", and a 48 px Back row
    at the bottom (`pim::ui::backRow`; the theme's hint band is 0 px on
    touch boards, so it is not used). `syncListViewport` ends the list
    above it, and its rect is the header back target, so a tap there is
    Back. Portrait touch boards only; a screen opened from one of these
    (OPDS server, then its settings), Status bar (its own render; its
    title keeps "<") and CrossPoint screens that are not lists (Clear
    cache, OTA update, KOReader login) keep CrossPoint's look. The header
    shows CrossPoint's battery and clock, not the organiser status strip.

**Launcher:** action bar Previous, Resume, Search (global search), Next; no
Back: the Launcher is the root of the history, and a Back gesture there
does nothing. Assumptions beyond the review: apps on pages of 12; a
Launcher settings screen to pick the apps and their order; new apps (News,
plugins) appended to the last page. Stored as an ordered list in organiser
settings. Sync is an app tile, shown disabled until a sync partner exists.

- **As built (26.1, 2026-12-17):** Settings > Organiser > Launcher lists
  every app in the Launcher's order, hidden ones last, each read as
  "Trash: shown" or "Trash: hidden"; a tap offers Show or Hide, Up and Down
  (the Calendar views' pattern). Settings can't be hidden: without another
  way into Settings, the Launcher is the way back. Stored in area 4 (kept on
  this device, as each device has its own apps) tags 9 and 10. The page
  shown is the Launcher's history anchor, so Back from an app returns to
  it; Home opens page 1. Previous and Next are greyed at the ends, and the
  side buttons' Previous and Next turn pages too. Resume is Open reader:
  the last book, or the Library when there is none. Search is the global
  search. Library left the bar: Books (still CrossPoint's home until
  group 27) leads to it. With today's 12 apps there is one page; a second
  appears only once apps are added. The bar has no Back slot
  (`PimScreen::showsBack()`, `pim::ui::actionBarLayout()`). Opening a
  strip app or Settings keeps the Launcher's page under it, so Back
  returns there; Home on the Launcher goes to its first page.

**Books, Library, Bookmarks, Highlights, reading (new capability
`pim-books`, X4 Pro only; owner):**
- Books: organiser screen with the last book's cover and Continue Reading,
  Library, Bookmarks, Highlights, Transfer (CrossPoint's file transfer);
  Back; app strip.
- Library: organiser status strip; view row Recent, Title, Author, Read;
  bar Back, Sync (CrossPoint sync), Search; no icons.
- Bookmarks: grouped by book, newest first, "Pg. X" and date; Back,
  Previous, Next; long press offers Delete.
- Highlights replace clippings: books with highlights, then a book's
  highlights (start and date); long press opens one on its own screen with
  Back and Delete; a short tap opens the book at the highlight
  (default, the owner can change it). Only books still in the library.
  Existing clippings are converted to highlights once (default, the owner
  can change it); the clipping selection test is replaced or renamed with
  the clippings.
- Reading bar: a tap in the middle shows the slider with Back, Bookmark
  (adds one at once), Font (the font choices in organiser layout) and Menu,
  plus the app strip (owner, 2026-12-14).
- Menu popup: Index (the book's chapters, first; owner 2026-12-14),
  Bookmarks, Highlights (this book), Night mode, Front light,
  Display (Orientation, Frontlight, Night mode), Pages (Go to %, Auto turn
  Off/1/3/6/12). Take screenshot, Show page as QR, Go home and Delete book
  cache leave the menu (cache clearing is in Settings, Reader).
- These are CrossPoint screens: each gets an organiser-layout version under
  `CROSSPDA_PIM`, chosen at the same seams D37 used for Settings, so
  CrossPoint's own stay untouched for X4/X3 and upstream merges.
- **As built (27.1-27.3, 2026-12-17):** `CROSSPDA_PIM` is set only by the
  X4 Pro envs, so it is the X4 Pro switch; no new flag. Three organiser
  screens (`BooksScreen`, `LibraryScreen`, `BookmarksScreen`; history
  kinds 31-33) read CrossPoint's own data: recent books (`RECENT_BOOKS`),
  the library index (CLX1, `LibraryIndexFile`, refreshed with
  `buildLibraryIndex` as CrossPoint's Library does), cover thumbnails (the
  book's own cache, made at 180 px on first show, with a Loading popup; a
  failed cover is recorded as none, as CrossPoint's home does), bookmark
  files (`BookmarkFile`), File Transfer, the OPDS browser ("Get books") and
  Plugins. The Launcher's Books tile opens Books, not CrossPoint's home,
  and Resume with no book read opens this Library. Choices: "Sync" on the
  Library is CrossPoint's Refresh Library (the header icon the owner asked
  to replace), not book sync; "Read" is the books in CrossPoint's Read
  folder (`/read/`, where finished books are moved); the view row holds
  only the four views, and pages turn with the side buttons or Earlier and
  "N more" rows, as the Agenda's do (owner, 2026-12-17); rows are one line
  (the Author view shows the author at the right), and every book in the
  index is named from the index (its title, else its file name), opened
  books too, so a book reads the same in each view; Search matches every
  word in the title or author (ASCII letters folded), works without the
  organiser store, and its results replace the view until a view is
  tapped. Bookmarks lists the books of the recent list and the index whose
  bookmark file exists (a file name can't be turned back into a path), a
  bold heading row per book with its count, then its bookmarks newest
  first; "Pg. X" is the page in its chapter (CrossPoint keeps no page
  number for the whole book), else the percentage. Dates: organiser builds
  add the UTC second a bookmark is made to its file entry (`"t"`, read and
  written only under `CROSSPDA_PIM`, out-of-range values read as undated;
  older bookmarks, synced ones and those made without a clock show no
  date; CrossPoint builds ignore and drop it). Books are ordered by their
  newest dated bookmark, undated ones last by title. A long press asks to
  delete a bookmark (by its place in the file); the save goes through
  `BookmarkFile::save`, so CrossPoint Sync learns of it. A tap on a
  bookmark opens the book there (owner, 2026-12-17):
  `ActivityManager::goToReaderAt()` gives the reader a start position
  (`ProgressChangeResult`, as the reader's own bookmark list builds it),
  applied once the book is loaded; EPUB, TXT and MD only, XTC opens at its
  saved page. 27.4's highlights reuse it. A tap on a book's heading opens
  it where reading stopped. "A book's bookmarks only", from the reader's
  book menu, is group 28. Highlights on Books is greyed until 27.4; Get
  books and Plugins are greyed when CrossPoint's home would hide them (no
  OPDS server; plugins off).
- **Return after a book (owner, 2026-12-17):** a book, File Transfer, Get
  books or Plugins opened from Books, the Library, Bookmarks, the Agenda's
  reading log or Continue Reading returns, when left, to the organiser
  screen it was opened from (the Library at the same view and page):
  `PimNavigation::markReturn()` records the screen in front, and
  `goHome()` makes that history entry again if the history still ends
  there. Home pressed in the book or CrossPoint screen returns there too
  (on an organiser screen nothing is marked, so Home is the Launcher);
  opening any organiser screen forgets it. It is kept in RAM only, so a restart (sleep, a File Transfer reboot)
  lands on Home.
- **As built (27.4-27.5, 2026-12-17):** highlights *are* CrossPoint's
  clippings: Highlights (`HighlightsScreen`, history kinds 34 books and 35
  one book, its key the hash in the store's name) reads the clipping stores
  (`/.crosspoint/clippings/epub_<hash>.bin`) through `ClippingStore`, loaded
  only while reading. So the "convert once" is a reinterpretation: Highlights
  writes no clipping file except on Delete (loading a store can still
  restore its `.bak` backup by renaming it, as the reader's loading does),
  CrossPoint Sync and "My Clippings.txt" keep working, and default builds
  see no change. Books are found as Bookmarks finds them (recent books,
  then the library index), leaving out books whose file is gone. A book's
  list is in book order (chapter, then text offset); a tap opens the book
  as the reader's clipping list does; a long press opens the highlight as a
  screen of its own (`HighlightViewScreen`, history kind 36, its item
  `highlightRef()`; Home and the app strip work as on any organiser screen,
  so it is not opened over the list), wrapped with `wrapLines`, Previous and
  Next only when it takes more than one page. Its Delete is
  `removeClippingAt` (it journals the deletion for sync) after checking the
  store still holds that clipping. The selection popup on organiser builds
  is Copy, Share, Highlight, Look Up (Look Up last and left out without a
  dictionary); Highlight is the old Clip, labelled and confirmed as a
  highlight; Bookmark and Send to Notes leave the popup (Share, Note
  replaces Send to Notes, D18). Share opens `ShareScreen` over the book,
  so Back or a finished Share returns to the same page; a screen opened
  over keeps the book's return mark. Share knows the book
  (`ShareScreen::fromBook`): Note, New saves it as Send to Notes did
  (`pim::ui::sendHighlight`: book source, the highlights notebook, one note
  per book if set), and Note, Add to puts the line naming the book before
  the quote unless the note is that book's (`appendHighlight`). In
  organiser builds every clipping label reads as a highlight (the reader's
  menu, button actions, sync settings and messages; `ClippingLabels.h`). "Highlights to Notebook" (area 9
  tag 4, default Off) is the old Highlights to Notes row with Off added:
  when on, each new highlight also goes to the book's note (or a note of
  its own) as Send to Notes did.
- **As built (28, 2026-12-18):** organiser builds always use CrossPoint's
  toolbar overlay (`usesToolbarMenu()` is true; the Reader Menu Style row is
  hidden by `isHiddenOnDevice`, still stored). Its sheet keeps the chapter
  scrub row and the chapter/page line; under them `ReaderToolbarUi` draws
  the organiser's action bar (Back, Bookmark, Font, Menu) and app strip
  full width in the organiser frame's place, past the sheet's side insets
  (`pim_bar` in `PimBarDraw.*`, shared with `PimScreen`). The toolbar's
  app holds 6 action handlers, all taken, so the strip's slots arrive as
  Tool values from `kAppToolValue`. "Bookmark" is wider than a quarter of
  the bar in the body font, so the bar's slots are sized to their labels
  (`pim::ui::fitSlots`: equal unless a label needs more). Back and a tap on the page close it; Up/Down step chapters;
  Left/Right and Confirm drive the four tools on buttons. Bookmark adds a
  bookmark for the page (a page already marked keeps it) and shows
  CrossPoint's "Bookmark Added." note. Font opens `TextSettingsActivity`
  (Font tab) in the organiser look with the app strip
  (`UiListActivity::useOrganiserLookWithAppStrip()`); Back returns to the
  bar, an app leaves the book. The app strip leaves the book for that app
  (`PimNavigation::openApp`; progress is saved as on Home). Menu is an
  option popup over the bar (`pim::ui::readingMenuItems`): Index (the
  chapter list), Bookmarks and Highlights (this book's, CrossPoint's
  screens; shown only when the book has some, as CrossPoint's menu does),
  Night mode and Front light (On/Off), Display (Orientation, Frontlight,
  Night mode) and Pages (Go to %, Auto turn Off/1/3/6/12). Front light
  needs a frontlight not owned by the slide switch, Night mode a slide
  switch that doesn't own it. Back from Index, Bookmarks or Go to %
  returns to the bar; from Highlights to the page; choosing an auto-turn
  rate closes the bar. Only the EPUB reader has the bar; XTC books keep
  CrossPoint's chapter list on a middle tap (there is no TXT reader).
- **As built (29, 2026-12-18):** a file's long-press actions in the file
  manager gain Move (files only, not folders). Move opens the file manager
  again in a folder-pick mode (`FileBrowserActivity::Mode::PickFolder`,
  `CROSSPDA_PIM`): folders only, starting at the root, with a bold "Move
  here" row on top, greyed and skipped by the buttons in the file's own
  folder (explicit row styles: the SDK's dithered disabled ink can't colour
  list text); dot-folders and
  /CrossPDA are left out; Back goes up, and at the root cancels. The move
  reuses the rename path (`relocateBook`: book cache, bookmarks,
  clippings/highlights, recent books, the open-book path, sleep image)
  and the sleep image check runs for both paths; the library index is
  marked dirty when either path is a library book, and Library, Bookmarks
  and Highlights rebuild a dirty index before reading it
  (`LibraryScreen::openFreshIndex`), so a moved book's bookmarks and
  highlights still show. A file of the same name in the target is never
  overwritten: a popup says so and nothing moves. After a move the file
  manager stays in the folder the file left, reloaded. Reading-log entries
  in /CrossPDA/reading.log keep the old path (the Agenda opens nothing
  for them).
- **Agenda as one timeline (24.5, owner 2026-12-18):** the Agenda is no
  longer a day per page with Earlier and More lines. `lib/PimUi`
  `PimAgendaPages` (`AgendaTimeline`) runs the reach's days into lines -
  each day's date line, then its entries - and cuts pages around the
  current time: today's lines are its date, the timed entries before now,
  then (the "now" point) its all-day entries, a Now line and the rest
  (floating tasks, being at the current minute, follow Now). Page 0 starts
  at that point; later pages are cut forward from it and earlier pages
  backward, so the now page always opens on what is next. A page that
  starts inside a day repeats the day's date at its top, and a date line
  never ends a page when its day goes on. Days are read only when a page
  reaches them (today, plus about one more per page turned), so moving a
  page costs one day's build at most; the lines (about 56 B each) are kept
  in PSRAM until the screen starts again at now. Starting again happens on
  entering, on Now (the action, the Agenda slot, the Agenda button action),
  at midnight, and on the now page when a timed entry passes the current
  time (checked every 5 s; nothing is redrawn otherwise, so the Now line
  has no clock of its own). The action bar is Back, a left arrow, Now and
  a right arrow (`PimScreen::actionArrow()`). The now page and later
  pages have a weather line at the top: the forecast hour nearest now plus
  Weather ahead (Settings, Agenda view: Now, +1, +2, +3, +6 or +12 hours;
  default 3; area 3 tag 20, 0-24), with its symbol, hour, the rain answer
  (or "Weather") and the temperature; earlier pages have none, so they
  hold one line more. The rain-warning lines under today's date are gone:
  each warned event carries its umbrella and chance on its own line. The
  history anchor is the day and page (`agendaAnchor`); 0, or a page kept on
  another day, opens at now. Defaults taken: the Now line has no time; an
  empty day shows only its date line; today's all-day entries (and
  birthdays) are on the now page, not before it.

**Small items:** Calculator "Copy" copies to the clipboard (Copy to note
goes) and keys get outlines; Clock screens are titled World clock, Timer,
Alarm, Stopwatch; on X4 Pro builds the file manager can move files between
folders (`pim-navigation` "Moving files", under `CROSSPDA_PIM`; owner
2026-12-14: not part of `pim-books`); every
screen whose content runs over gets Previous and Next (owner answer 7);
templates are removed (code, `templatesFor`, the Organiser row; area 9's
tag stays reserved).

**Dummy weather for testing:** a `CROSSPDA_DEV_WEATHER` flag, on only in
the emulator/dev environment. With it, a forecast file in Open-Meteo's
`/v1/forecast` JSON form at `/CrossPDA/dev/forecast.json` is run through
`pim::ui::parseForecast` and saved as the cached forecast for each saved
place (`pim_weather` cache), with its days shifted so the first is today.
Release builds carry none of it. A sample file goes in `docs/` or `test/`.

**Decided on 2026-12-14 (owner):** "Also a" goes; Copy stays in all four
Details menus; Go to from the Calendar's title date; Agenda in the Home list
and the Home long-press default; the reading bar Back, Bookmark, Font, Menu
with Index first in Menu; Share from a book opens the editor for a new
event or contact and returns to the page; Quick note kept, Jump to today
dropped; moving files is its own X4 Pro requirement.

**Defaults the owner can change:** item-view selection actions in the
action bar; Skip goes with Done/Skip; "+" on the phone pad; a parent's
category change reaches its subtasks; existing clippings converted to
highlights once; a short tap on a highlight opens the book there; only notes
change notebook on the device.

**Assumptions beyond the review:** the global private setting in place of
the Calendar's own toggle; settings outside the owner's tree placed by what
they affect; 12 apps per Launcher page, a Launcher settings screen and new
apps on the last page; "Every X day" as weekly on ticked weekdays; the event
date chosen in the Event time popup through the date picker; tapping an
empty ruled line adds lines; the review's third Agenda example read as
yesterday; Edit link opens the linked item.

**Recommended build order** (groups 19-29 in tasks.md): news-reader 1.1
(label gate) first; then 19 (quick fixes and the dummy weather), 20 (fields
and the date picker, needed by Details), 21 (categories, Details, links,
views), 22 (selection, strip actions, Share, Look Up; replaces group 18),
23 (Calendar), 24 (Agenda), 25 (Settings and gestures), 26 (Launcher), 27
(Books, Library, Bookmarks, Highlights), 28 (reading bar and menu), 29
(files); then 15.2's layout pass over everything, 12 and 7.5.

### D41. Agenda by category (owner, 2026-12-16)

The owner wants to see some kinds of item on the Agenda only from some
categories, for example tasks from Home and Work and new contacts from
Work only.

- Settings, Organiser, Agenda view (for now Today, Timeline) gets a
  Categories row that opens a page with one row each for Tasks, Events,
  Notes and Contacts. Each row shows All, or the first ticked category and
  "+N" for the others. There is no quick filter on the Agenda itself (owner).
- A row opens a popup of All, None and the categories, a page at a time,
  with the Previous and Next lines of the list filters (D28). All shows
  everything and closes the popup. Tapping None or a category ticks or
  unticks it and shows the page again; ticked lines read "Work: shown".
  From All, the first tick keeps only that category; unticking the last
  gives All again. So there is no "show nothing" state: the Tasks and Notes
  switches already hide a kind.
- Entries are filtered by the kind they are listed as. A task that is also
  an event follows Events. Birthdays and anniversaries follow Contacts
  (owner). Alarms, reading entries and weather are never filtered.
- A ticked category that is later deleted is ignored. If nothing ticked is
  left, the kind shows all, as with the notebook filter. Tags whose names
  differ only in case count as one category (D28), so a ticked tag is read
  as the tag findTag() picks for its name.
- At most 16 categories can be ticked per kind; a 17th tick shows a message
  and changes nothing.
- Stored in area 3, tags 16-19 (one per kind), only when not All: a flags
  byte (bit 0: None) followed by up to 16 tag IDs. An absent field means
  All, so older firmware and settings saved before this change show
  everything.
- The Timeline page now has 11 rows, so the most rows on a settings page
  goes from 10 to 11 (88 + 11 x 48 = 616 px, above the action bar).

### D42. Books, selection, Back and the note screen (owner, 2026-12-18)

The owner asked for these changes to the X4 Pro organiser:

- **Back on the left.** Back always sits in the left quarter of the action
  bar, including when it is the only button. The other actions share the
  remaining three quarters equally. Before this change, a lone Back filled
  the whole bar and was drawn in the middle.
- **Books.** The box at the top showed the last book's cover and title.
  With the sample book this read "Welcome to Crosspoint", which looked like
  a greeting, so the box goes and the rows move up. The last book's title
  now appears under Continue reading, in a smaller regular font.
- **The book's selection.** The handles stay. The floating popup by the
  words goes, and the actions move to the action bar, as in note views:
  Back, Copy, Share, Highlight. The bar has only four slots, so when
  exactly one word is selected, Share becomes Look Up (owner's choice).
- **One selection look.** The book's handles and selection marking are used
  in the note editor and in the item views too.
- **Library views.** A List / Covers chip at the top right, like the
  category chip in other apps. Covers shows a grid. A cover exists only for
  a book that has been opened, so covers for the books on screen are made
  as the page is shown, then cached (owner's choice). Until a cover is
  ready, a box with the title stands in for it. The first visit to a page
  is slow; later visits are fast.
- **The note screen.** New and existing notes use one screen with a Title
  line and a Body area. Each shows a grey guide ("Title", "Body") while it
  is empty. Tapping a field types in it. The old rule that a new note's
  first line becomes its title is dropped.
