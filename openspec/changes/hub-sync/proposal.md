# Proposal: hub-sync

## Why

After steps 1-2 the X4 Pro is a standalone organiser, but its data lives only on
its SD card: there is no backup, no way to type long notes on a real keyboard,
and no route to Joplin, calendars or other services. This change adds the
"Palm Desktop" equivalent: a desktop app holding its own copy of the same data,
syncing with the device in the spirit of HotSync, and hosting the sync plugins
that later connect CrossPDA to other services. It is step 3 of the roadmap. The
decisions here were made in discussion on 2026-12-06; design and tasks are
written when the step starts.

## What Changes

- **A desktop app** ("Palm Desktop"): the same four apps (Notes, Tasks, Calendar,
  Contacts) with the same data model, notebooks, links and Link actions as the
  device, plus backup and restore of the whole store.
- **CrossPDA sync** between copies of the store, device-to-desktop first, designed
  so any copy can sync with any other (desktop, device, and later the Android
  app). The device only ever speaks this one protocol.
- **Sync rules:** changes since the last sync are exchanged using the versions,
  origins and deletion markers already in the data model, plus small per-field
  change stamps added to items and settings records (owner, 2026-12-24: add a
  field to records rather than keep reference copies on the desktop). Short
  fields: the newest change wins, field by field. Note text edited on both
  sides: both versions are kept.
- **A plugin host** in the desktop (and later Android) app. Plugins translate
  between CrossPDA's data model and external services. Each external service is
  synced by exactly one copy, and the record of which external record belongs
  to which item travels with the data so that job can move between copies.
- **Share to CrossPDA** on the desktop: drag and drop, paste, or an optional
  capture mailbox turn emails, web pages and text from the user's normal apps
  into notes with a source. There is deliberately no email client.
- **Weather via the hub:** the desktop can fetch the forecast and deliver it on
  sync (the "Hub" and "Both" weather sources from `pim-home`).

## Capabilities

### New Capabilities

- `pim-sync`: syncing records between copies of a CrossPDA store: pairing,
  starting a sync, exchanging changes, conflicts, and deletion markers.
- `hub-app`: the desktop app's own behaviour: its copy of the store, the four
  apps, and backup and restore.
- `hub-plugins`: the plugin host, the one-owner rule for each external service,
  and the shared record of external IDs.
- `share-to-crosspda`: turning content shared from other applications into notes.

### Modified Capabilities

- `pim-store` (from `core-data-model`, not yet archived): records gain field
  stamps (tag 65520), the PIN moves to a synced settings area 13, the sync file
  (pairing IDs and keys, peer vectors) is added to the store folder on the
  card, and restore offers "Restore from
  backup" and "Restore latest" instead of a byte copy. Described in design.md
  D5, D13, D15 and D16 and in `docs/pim-record-format.md` (task 1.3); the
  delta spec is written when `core-data-model` is archived.

## Impact

- **New codebase:** a Kotlin Multiplatform project (desktop now, Android in
  step 5), probably in its own repository. The specs stay in this repo for now;
  once the app repository exists, the shared data-model and sync specs should
  move to an OpenSpec store that both repositories use.
- **Firmware:** a Sync screen and the device side of the protocol over Wi-Fi.
  This uses the existing Launcher Sync entry and the Sync button action in
  `pim-navigation`.
- **Shared contract:** the Kotlin store must implement `docs/pim-record-format.md`
  and pass the shared fixtures in `test/pim_fixtures/` (from `core-data-model`).
- **Depends on** `core-data-model` and `pim-apps-ui`.
- **Out of scope:** Joplin (`joplin-plugin`), the Android app and phone plugins
  (`android-hub`), and syncing attachments.
