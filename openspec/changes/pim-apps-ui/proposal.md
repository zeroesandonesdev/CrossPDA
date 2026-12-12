# Proposal: pim-apps-ui

## Why

The `core-data-model` change gives the X4 Pro a shared PIM store but no way to
use it. This change adds the four apps (Notes, Tasks, Calendar, Contacts), a
home screen and fast navigation between them, turning the device into a
standalone Palm-style organiser. The UI decisions were settled in discussion on
2026-12-06 and are recorded here as requirements so they aren't lost before the
store is built. Design and tasks will be written when this step starts.

## What Changes

- **Portrait is the main orientation**, with landscape offered where it helps
  (week and month views, typing on a Bluetooth keyboard). Layouts follow the
  Palm's 160x160 grid at 3x, which is exactly the 480 px portrait width.
- **Home is a Palm-style Launcher** (the Home button); **Today** is the first
  slot of the app strip (owner, 2026-12-12). **Today is a timeline:** a Now block of user-chosen widgets (weather, due
  tasks...) in the middle, the past above (events, completed tasks, edited
  notes, things shared in) and the future below (events, dated tasks,
  birthdays, forecasts on day headers), paged on e-ink. What it shows and how
  far it reaches are user settings.
- **An app strip on every screen** (Today, Calendar, Contacts, Tasks, Notes),
  standing in for the Palm's four hard buttons.
- **User-remappable buttons** (tap and hold per button), with defaults: Home tap
  goes to the Launcher, Home hold to Today, and Left/Right are
  previous/next.
- **Palm's record pattern:** opening a record shows its content first, with a
  **Details** popup for settings (priority, notebook, due date, "Also a" roles,
  Private). **Linked items and the Link action stay on the screen**, never
  behind a menu.
- **Palm-inspired look at finger size:** Palm's layout and ruled lines, with
  rows of 48, 64 or 80 px (a density setting) and oversized touch areas, and a
  setting for when the screen does a full refresh.
- **Private records** hidden until a PIN is entered, and a **source header** on
  notes shared from other apps.
- **A notebook picker** used as the category selector in every app: recent,
  then pinned, then browse one level at a time. Choosing a parent includes
  everything below it.
- **App-specific lists:** Memo-style notes in manual order; tasks with subtask
  progress and repeating tasks; day, week and month calendar views with
  untimed, multi-day and repeating events; contacts with Palm's fields.
- **On-screen alarms** for events, if the wake-timer hardware check in
  `core-data-model` succeeds.
- **Global search** across all four apps, and **quick capture** of a note into
  the default notebook.
- **A weather app** modelled on the owner's BigWeather: now with quick answers,
  hourly, 7-day and details, for saved places from Open-Meteo, with forecasts
  on calendar days, at event locations, and rain warnings on Today. Weather
  source (Off, Device, Hub or Both) is set by the user.
- **Import** of `.vcf`, `.ics` and Joplin Markdown exports from the SD card.
- **Export** of notes as `.txt` or plain `.md` files (one note, a notebook or
  all notes).
- **Bold, italic and underline** in notes, shown formatted while viewing and
  while editing, from a formatting row above the keyboard.
- **Book highlights to Notes** from the reader.
- **Templates** and a **Trash** screen.
- **UK-style defaults:** 24-hour time, Monday first, day-month-year.
- **A status strip** with date, time and battery on every organiser screen,
  with marks for timers, sync, offline and private; while reading, the
  book's own status bar, at the bottom or top, with a live clock.
- **Works offline** except weather fetching, place search, Wi-Fi sync, update
  checks and clock correction.
- **Clock** (world clock, stopwatch, timer, alarm clock; silent, on-screen with
  frontlight flash), **Calculator**, owner info and **lock on wake**.
- **Keyboard word suggestions** from the user's own words, English (UK/US) word
  lists and StarDict headwords; no auto-correct; auto-capitalise and double-space
  full stop.
- **Typing** with both the on-screen keyboard and a Bluetooth keyboard as
  first-class options, if the Bluetooth keyboard hardware check succeeds.

## Capabilities

### New Capabilities

- `pim-home`: the Today screen and its widgets, the Launcher, choosing between
  them, and the weather widget's data source.
- `pim-navigation`: the app strip, button mapping, the notebook picker, moving
  between linked items with Back, global search and quick capture.
- `pim-item-screens`: list and record screens for the four apps, the Details
  popup, linked items and the Link action, private records, calendar views and
  alarms.
- `pim-text-entry`: typing with the on-screen keyboard and a Bluetooth keyboard,
  and editing Markdown bodies.
- `pim-appearance`: the Palm-inspired layout, finger-sized touch targets, the
  density, full-refresh, and date and time format settings.
- `pim-timeline`: the Today timeline: past and future entries around the Now
  block, day headers, paging, and its settings.
- `pim-weather`: the weather app, saved places, and weather in the calendar,
  event views and Today.
- `pim-import`: importing vCard, iCalendar and Joplin Markdown files from the SD
  card.
- `pim-export`: exporting one note, a notebook or all notes as `.txt` or
  `.md` files to the SD card.
- `reader-to-notes`: sending book highlights to Notes.
- `pim-offline`: the rule that everything works offline except a named list of
  network features, which show an offline state.
- `pim-clock`: world clock, stopwatch, timer and alarm clock, notifying silently
  on screen.
- `pim-calculator`: a Palm-style calculator.
- `pim-security`: owner information, optional lock on wake, and one PIN shared
  with private records.

### Modified Capabilities

None.

## Impact

- **Depends on** `core-data-model` (the store and its queries) and on that
  change's hardware checks (alarm wake, Bluetooth keyboard).
- **Changes CrossPoint's home screen and Home key behaviour.** This is the main
  place where CrossPDA edits CrossPoint code rather than adding to it, so expect
  merge conflicts with upstream there.
- **Extends** CrossPoint's button remapping (`ButtonRemapActivity`,
  `MappedInputManager`) from buttons to actions.
- **New screens** under `src/activities/pim/`, built with FreeInkUI
  (`UiListActivity`, `UiAppHost`) according to `docs/contributing/touch-and-ui.md`.
- **Network:** a direct Open-Meteo request, only when the weather source
  includes Device. It is the only internet request CrossPDA makes from the device,
  and it carries no personal data apart from the chosen location.
- **Program space:** the screens must fit in what is left after the store;
  budget to be set in this change's design.
- **Out of scope:** sync, the desktop and Android apps, and the "Hub" weather
  source until a hub exists. **"Share to CrossPDA"** (sending emails, web pages
  or text from other apps to the device as notes) belongs to the hub apps in
  steps 3 and 5. There is deliberately **no email client** on the device.
