# Proposal: android-hub

## Why

The desktop hub (step 3) only syncs when the user is at their computer. A phone
is always with the user, so an Android hub lets the X4 Pro sync anywhere. Android
also keeps its own calendar and contacts databases in sync with whatever
accounts are on the phone (Google, Outlook/Exchange and others), so a plugin
that reads and writes those connects CrossPalm to all of them without writing a
connector per service. And Android's share sheet makes "Share to CrossPalm" one
tap from any email or browser app. This is step 5 of the roadmap. Design and
tasks are written when the step starts.

## What Changes

- **An Android hub app** sharing the desktop app's code (Kotlin Multiplatform):
  the same full copy of the store, the four apps, sync and plugin host.
- **Device sync from the phone** over Bluetooth LE or Wi-Fi, so syncing doesn't
  need a shared network or a computer.
- **A calendar and contacts plugin** using Android's own calendar and contacts
  storage, for whichever accounts the user picks.
- **Share to CrossPalm from any Android app** through the share sheet.

## Capabilities

### New Capabilities

- `hub-android`: the Android app's copy of the store and how it syncs with the
  device and other copies.
- `android-calendar-contacts`: syncing CrossPalm events and contacts with the
  phone's calendars and address book.
- `share-from-android`: sharing content from Android apps into CrossPalm.

### Modified Capabilities

None.

## Impact

- **Depends on** `hub-sync` (sync protocol, plugin host, one-owner rule,
  share-to-CrossPalm behaviour) and on the desktop app's shared Kotlin code.
- **Firmware:** the device side of sync over Bluetooth LE, alongside Wi-Fi.
  The SDK's BLE stack (NimBLE) is already in the build; program space must be
  checked.
- **Android permissions:** calendar and contacts read/write, Bluetooth, and
  nearby devices. Only requested when the related feature is turned on.
- **Joplin stays on the desktop:** the Joplin plugin needs Joplin desktop's Data
  API, so the Android app receives Joplin notes through CrossPalm sync, not
  directly.
- **Out of scope:** tasks sync with Android task apps (Android has no system task
  storage), and iCloud.
