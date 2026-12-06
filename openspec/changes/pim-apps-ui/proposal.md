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
- **Home screen is the user's choice:** a **Today** screen of user-chosen,
  user-ordered widgets (including weather), or a Palm-style **Launcher**.
- **An app strip on every screen** (Calendar, Contacts, Tasks, Notes), standing
  in for the Palm's four hard buttons.
- **User-remappable buttons** (tap and hold per button), with defaults: Home tap
  goes to the chosen home screen, Home hold to the other one, and Left/Right are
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
- **Weather widget** using Open-Meteo, with the source set by the user: Off,
  Device, Hub or Both.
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
  density setting and the full-refresh setting.

### Modified Capabilities

None.

## Impact

- **Depends on** `core-data-model` (the store and its queries) and on that
  change's hardware checks (alarm wake, Bluetooth keyboard).
- **Changes CrossPoint's home screen and Home key behaviour.** This is the main
  place where CrossPalm edits CrossPoint code rather than adding to it, so expect
  merge conflicts with upstream there.
- **Extends** CrossPoint's button remapping (`ButtonRemapActivity`,
  `MappedInputManager`) from buttons to actions.
- **New screens** under `src/activities/pim/`, built with FreeInkUI
  (`UiListActivity`, `UiAppHost`) according to `docs/contributing/touch-and-ui.md`.
- **Network:** a direct Open-Meteo request, only when the weather source
  includes Device. It is the only internet request CrossPalm makes from the device,
  and it carries no personal data apart from the chosen location.
- **Program space:** the screens must fit in what is left after the store;
  budget to be set in this change's design.
- **Out of scope:** sync, the desktop and Android apps, and the "Hub" weather
  source until a hub exists. **"Share to CrossPalm"** (sending emails, web pages
  or text from other apps to the device as notes) belongs to the hub apps in
  steps 3 and 5. There is deliberately **no email client** on the device.
