# InkPIM — session log

Newest first. Append-only: add a new dated entry at the top, never rewrite old ones.

## 2026-12-06

**Changed**
- Forked crosspoint-reader/crosspoint-reader to github.com/zeroesandonesdev/InkPIM
  and cloned it recursively to `/home/ben/InkPIM`. Added the `upstream` remote.
- Created the `inkpim` working branch from upstream `develop` at `68d2bc00`.
- Set up the build toolchain: `.venv` (Python 3.13 via `uv`, because the system
  Python 3.14 has no `python3-venv`) with pioarduino PlatformIO Core 6.1.19,
  following `docs/contributing/getting-started.md`.
- First unmodified `pio run -e x4pro` build: **success**. RAM 34.5% of
  internal DRAM, flash 81.8% of the 6.4 MB app slot.
- Added HANDOVER.md and SESSIONS.md.

**Decided, and why**
- Target device: Xteink X4 Pro, running CrossPoint.
- Fork CrossPoint as the base rather than writing a new firmware on
  `freeink-sdk`: CrossPoint already does display, input, power, SD, Wi-Fi, web
  server, OTA, settings and the UI toolkit and keyboard. Keep the e-reader as one
  app behind a Palm-style launcher.
- The four apps must be built into the firmware. CrossPoint's SD plugins can't
  run code on the device (declarative `device.json` plus browser-side JS only).
- Won't upstream: CrossPoint's `SCOPE.md` restricts it to reading features.
- Keep PIM code in `src/pim/` and `develop` as an upstream mirror, to keep merges
  simple.
- One shared store with a links table, so notes, events, tasks and contacts can
  all link to each other.

**Learned**
- X4 Pro: ESP32-S3, 16 MB flash, 8 MB PSRAM, 800x480 panel, GT911 touch plus
  buttons, BM8563 RTC, no buzzer. Details in HANDOVER.md.
- The SDK's RTC wake timer only supports the RX8130. Calendar alarms will need
  the ESP32's own deep-sleep timer, and can only be visual.
- The SDK includes `BleKeyboardHost`, so Bluetooth keyboard input may be an
  option for typing notes.

**Open**
- Only ~1.2 MB of app flash is free. Watch the binary size as the apps grow
  (options in HANDOVER.md, Gotchas).
- The owner needs to flash a stock build to prove the flash path works.
- Storage format: custom record files or SQLite (with 8 MB PSRAM). Undecided.
