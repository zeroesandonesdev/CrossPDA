# InkPIM — handover

Current state of the project. Rewritten in place; the dated history is in
[SESSIONS.md](SESSIONS.md).

## What this is

InkPIM is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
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

- `/home/ben/InkPIM` (inside WSL, not `/mnt/c`, for build speed).
- Remotes: `origin` = github.com/zeroesandonesdev/InkPIM (the fork),
  `upstream` = crosspoint-reader/crosspoint-reader.
- Branches: **`inkpim`** = our work. `develop` = untouched mirror of upstream;
  merge `upstream/develop` into `inkpim` to pick up CrossPoint fixes.
- Planned: all PIM code under `src/pim/`, touching CrossPoint's own code as little
  as possible (mainly the home screen), so upstream merges stay easy.
- Upstream code: `src/activities/` (screens), `src/components/`, UI toolkit
  FreeInkUI in `freeink-sdk/libs/ui/FreeInkUI` (submodule `freeink-sdk`).
- Upstream's `AGENTS.md` / `CLAUDE.md` and `.agents/rules/` describe CrossPoint's
  coding, memory and UI rules. They are worth following for code quality; their
  PR/commit approval rules are for upstream contributions.

## Build and flash

```sh
cd /home/ben/InkPIM
source .venv/bin/activate        # pioarduino PlatformIO Core 6.1.19, Python 3.13
pio run -e x4pro                 # build
pio run -e x4pro -t upload       # flash over USB (owner does this; replaces device firmware)
```

- The venv was created with `uv venv --python 3.13 --seed .venv` because the
  system Python 3.14 lacks `python3-venv` (installing it needs sudo). Then
  `uv pip install 'https://github.com/pioarduino/platformio-core/archive/refs/tags/v6.1.19.zip'`.
- Clone with `--recursive`; the `freeink-sdk` submodule is required.
- Output: `.pio/build/x4pro/firmware.bin`. It can also be flashed with the web
  installer at crosspointreader.com ("Custom .bin") or
  `esptool.py --chip esp32s3 --port /dev/ttyACM0 --baud 921600 write_flash 0x10000 firmware.bin`.

## Status

- Version: unmodified upstream CrossPoint at `68d2bc00` on branch `inkpim`.
- Stock `pio run -e x4pro` **builds successfully** (about 4 minutes from a cold
  cache). RAM 34.5% (113,140 of 327,680 B internal DRAM, not counting PSRAM);
  **flash 81.8%** (5,362,782 of 6,553,600 B app partition).
- Not yet flashed to the device.
- No PIM code yet.

## Design decisions so far

- **Fork CrossPoint rather than write from scratch:** it already provides the
  display driver, touch/buttons, sleep and battery, SD, Wi-Fi web server, OTA,
  settings, UI toolkit and on-screen keyboard.
- **Shared store, not SQLite:** probably a small custom record format on the SD
  card (items + links + index), paged in like CrossPoint caches books. SQLite is
  likely too heavy; revisit now that the X4 Pro has 8 MB PSRAM.
- **Data model:** one `items` table (type = note/event/task/contact, title, body,
  timestamps, category, private) + per-type detail + a `links` table
  (from, to, relation). Each app is a filtered view; every detail screen shows
  "Linked items".
- **Alarms:** visual only (no buzzer). Plan to wake via the ESP32-S3's own
  deep-sleep timer (`esp_sleep_enable_timer_wakeup`) set to the next alarm, since
  the SDK's RTC wake timer doesn't support the BM8563. Unverified on hardware.
- **Sync** with Google Calendar/Contacts is deferred. The Wi-Fi web UI is the
  planned "HotSync": edit and back up from a PC browser.

## Next steps

1. Confirm the stock `x4pro` build works, then the owner flashes it to check the
   toolchain end to end.
2. Read FreeInkUI and an existing activity (e.g. `src/activities/home`) to learn
   how screens, navigation and the keyboard work.
3. Design and host-test the storage layer (items + links) under `src/pim/`.
4. Notes → Tasks → Calendar (day/week/month) → Contacts → linking UI → search
   and categories → web UI editing and backup.

## Gotchas

- **Flash space is the tight resource, not RAM.** `partitions.csv` gives each of
  the two OTA app slots (`app0`, `app1`) 0x640000 = 6.4 MB, and stock CrossPoint
  already fills 81.8%, leaving ~1.2 MB. If the PIM outgrows that, options are:
  drop unused CrossPoint features (OPDS, LCP DRM, extra fonts or languages),
  shrink the 3.4 MB `spiffs` partition, or give up OTA (one big app slot).

- Don't build under `/mnt/c/...`; WSL builds there are very slow.
- First build downloads the whole ESP32 toolchain (several hundred MB).
- Flashing replaces the device firmware. CrossPoint can be reflashed from
  crosspointreader.com if needed.
