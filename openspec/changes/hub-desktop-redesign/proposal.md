# Proposal: hub-desktop-redesign

## Why

The hub desktop app built in `hub-sync` (groups 9-10) works, but it is a plain
list-and-editor app, and a sync can only be started on the device. The owner
(2026-12-26) wants the desktop to feel like a classic desktop organiser — one
window where the day's calendar, contacts and tasks sit side by side, as in
Palm Desktop — wants to start a sync from the desktop, and wants the two
copies to stay in sync on their own when that is cheap enough. The owner also
wants an interface that can be rearranged and reskinned later without
rewriting screens.

## What Changes

- **Desktop layout in the spirit of Palm Desktop, with modern styling** and
  CrossPDA's own names, icons and colours (no Palm branding or artwork):
  - a left icon bar (Agenda, Calendar, Contacts, Tasks, Notes, then Sync),
    menus, a toolbar with Sync now, and a status bar;
  - **Agenda** as the start screen (a setting chooses another): one
    scrolling timeline, the desktop's version of the device Agenda;
  - **Calendar**: a day view with an hour grid, two small months and a
    Tasks / Contacts side list, with Day / Week / Month / Year views (Year is
    desktop-only) and the device's Events / Tasks switch;
  - **Tasks**: a table with filters, sorting and a details pane the user can
    turn off;
  - **Contacts**: a sortable table with an alphabet strip, an optional details
    pane and a tabbed edit window;
  - **Notes**: three columns (notebook tree, note list, note) with the note
    shown either as editable Markdown or rendered;
  - events, tasks and contacts open in edit windows with OK and Cancel;
    single click selects, double-click opens, everywhere.
- **Adaptable interface.** The app is built in layers (skin, components,
  panels, layouts), so a new look touches only the skin and a new
  arrangement only a layout. Built-in Light and Dark skins, plus user skin
  files that change the look (colours, fonts, sizes, icons) without a
  rebuild.
- **Native skin on Windows** (owner, 2026-12-27): a built-in skin, the
  default on Windows, with Segoe UI, the Windows accent colour and light or
  dark setting, Windows 11-style controls, scrollbars and menus (keyboard
  access too), Mica behind the whole window on Windows 11 with the app's own
  title bar (Snap Layouts kept), and Windows' modern file dialogs. The other skins stay selectable (design D17).
- **Item dialogs and the Notes info strip** (owner, 2026-12-27): task, event
  and contact windows become centred dialog cards with grouped fields, a
  date picker, dropdowns and a footer of Move to Trash, Cancel and Save; the
  Notes screen shows notebook, tags, links and private in a slim strip above
  the title, and the note body fills the pane (design D18).
- **Screens aligned with both mock-ups** (owner, 2026-12-28): the frame,
  Agenda, Calendar, Contacts, Sync page and the remaining dialogs follow the
  first mock-up and the dialogs mock-up; where they differ the newer one and
  the Native look win, except the toolbar, which gains Cut, Paste and Find
  (owner's choice). Pane dividers can be dragged; Find moves to each
  screen's search (design D19).
- **Sync page with a sync log** (the last 100 syncs, their results and the
  conflict notes they made).
- **Desktop "Sync now" to a waiting device.** On the device, Sync > Wait for
  computer connects to the paired desktop and waits; the desktop's Sync now
  then runs a normal sync with it, as often as the user likes. The device
  stays the connecting side, so this works over every path Sync works today
  (remembered, discovered and typed address, the emulator at `127.0.0.1`, a
  hub in WSL). Two optional protocol messages; protocol version unchanged.
- **Automatic sync**, chosen on the device with a warning for each option:
  Off (default), live while plugged in, live while plugged in plus regular
  syncs on battery, or always live. The desktop pushes its changes to a
  connected device a few seconds after editing stops. Background syncs let
  the user keep editing on the device, which **revises the hub-sync rule
  that the device allows no edits while a sync runs** for those syncs.
- Screens were designed one at a time with the owner (2026-12-26); smaller
  details are drafted with defaults for the owner's review.
- Only fields the record format already has are shown; nothing changes in the
  record format or the sync merge.

## Capabilities

### New Capabilities

None. Both capabilities below are introduced by the `hub-sync` change, which
is archived before this one.

### Modified Capabilities

- `hub-app`: the desktop window's frame, Agenda, Calendar, Tasks, Contacts and
  Notes screens, edit windows, skins, the Sync page and its log, Sync now and
  automatic push.
- `pim-sync`: a device can wait for the desktop; the desktop can start a sync
  with a waiting device; automatic sync modes on the device; edits allowed
  during background syncs.

## Impact

- `hub/desktop/` (screens rebuilt on a new skin / component / panel / layout
  structure; store, sync and merge code unchanged apart from the sync log and
  the change notification for automatic push), `hub/shared/.../net` (Wait and
  Go handling in the hub server).
- Device: `src/activities/pim/SyncScreen.*`, `PimSyncJob.*`, `PimService.*`
  (sharing the store between the loop task and a background sync),
  `lib/PimSync` (waiting loop), the Sync settings, translations for the new
  strings; X4 Pro builds only (`CROSSPDA_PIM`), measured against the 97%
  flash limit.
- `docs/pim-sync-protocol.md`: Wait and Go messages and the waiting flow.
- Battery life on the device for the automatic sync options (measured on the
  X4 Pro before the warnings quote a figure).
- Depends on `hub-sync` milestone 1 (its 11.1-11.3 checks) being done first.
