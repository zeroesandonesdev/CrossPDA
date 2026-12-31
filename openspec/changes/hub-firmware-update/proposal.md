# Proposal: hub-firmware-update

## Why

On 2026-12-30 the owner asked for the desktop app to update the X4 Pro's
firmware. Today an owner has three routes, all on the device or a
developer's PC: the device's own update from the releases page
(`src/network/OtaUpdater.cpp`), a `.bin` file on the SD card
(`src/activities/settings/SdFirmwareUpdateActivity.cpp`), or PlatformIO over
USB. The owner chose a **USB cable** route in the desktop app: it works even
when the firmware on the device will not start, and it needs no firmware
change.

## What Changes

- **An "Update firmware..." page in the hub**, Windows first, that flashes
  the X4 Pro over its USB cable.
- **Two sources** (owner choice): the newest release on this project's
  GitHub releases page, or a `.bin` file the owner picks (for example one
  built with `pio run -e x4pro`).
- **Checks before writing:** the file is a valid ESP32-S3 app image that fits
  the app slot, and its board tag is not another board's.
- **Settings and the SD card are kept.** The hub writes the app image to the
  first app slot and clears the boot choice so the device starts that slot.
  A "Reinstall everything" choice, after a confirmation, writes the full
  factory image except its NVS area, so the protected-book keys, the plugin
  device ID and the trusted-time floor are kept too.
- **The hub bundles Espressif's esptool** (a standalone program) to do the
  writing, and shows its progress in the hub's own words.

## Capabilities

### New Capabilities

- `hub-firmware-update`: updating the device firmware from the desktop app
  over USB.

### Modified Capabilities

None. No firmware, record format or sync protocol change.

## Impact

- `hub/desktop`: a new page and dialog; `hub/shared` or `hub/desktop`: a
  firmware image checker, a releases client and an esptool runner.
- `hub/packaging`: the Windows installer carries esptool (adds roughly
  10-20 MB) and its licence notice.
- No change to the firmware or to flash use on the device.
- Built by the session that owns `hub/`; planned by the firmware session.
