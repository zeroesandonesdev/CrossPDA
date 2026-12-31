# Design: hub-firmware-update

## Context

- The X4 Pro is an ESP32-S3 with native USB. The firmware builds with
  `ARDUINO_USB_MODE=1` and `ARDUINO_USB_CDC_ON_BOOT=1` (`platformio.ini:40-41`),
  so the USB-Serial/JTAG port is present whenever the firmware runs, and
  esptool can reset the chip into its ROM download mode through it without
  pressing buttons. Windows 10 and 11 have a built-in driver for that port.
- Partitions (`partitions.csv`): otadata at 0xE000 (0x2000), app0 at 0x10000,
  app1 at 0x650000, each 0x640000 (6,553,600 B). The device's own updaters
  write the other slot and switch otadata, so the running firmware may be in
  either slot.
- Releases (`.github/workflows/release.yml:92-94`) carry
  `crosspda-<version>-x4pro.bin` (app image) and
  `crosspda-<version>-x4pro-factory.bin` (full image for offset 0; its NVS
  area is blank, so writing it whole would erase NVS).
  The device updater uses the same names (`OtaUpdater.cpp`).
- Every image carries the board tag `CROSSPOINT-BOARD-V1:<board>;`
  (`src/network/FirmwareBoardTag.h`), and the device's checks are in
  `src/network/FirmwareFlasher.cpp` (`validateImageFile`).
- The hub is Kotlin (`hub/`), packaged for Windows by
  `hub/packaging/package-windows.ps1` into Setup.exe.

## Goals / Non-Goals

- Goals: flash from the hub over USB, from a release or a file, keeping
  settings; work when the device firmware will not start.
- Non-goals: Wi-Fi updates from the hub (the owner chose USB); other boards;
  macOS and Linux packaging in this change (the code should not block them);
  showing the device's current version (the sync protocol does not carry
  it, see Later).

## Decisions

### D1. Bundle esptool rather than write the flashing protocol

The hub runs Espressif's standalone esptool (the Windows build from its
GitHub releases, pinned to v5.3.0 and its SHA-256 checked at packaging
time), installed beside the hub in the app's `resources\esptool` folder. Writing the ROM loader protocol in Kotlin
(SLIP framing, the stub loader, compressed writes, reset sequences) is a
large, risky piece to own; esptool is what PlatformIO already uses for this
device. Cost: about 14 MB in Setup.exe, and esptool's GPL-2.0-or-later
licence, met by shipping, beside the unchanged esptool.exe, its licence, its
complete source (the PyPI sdist of the same version, plus the workflow that
builds esptool.exe) and the notices of the libraries inside it. The hub talks to it
only through its command line and parses its progress lines; a version
change is caught by a packaging test.

### D2. What is written

- Update: `esptool --chip esp32s3 --port <port> --baud 921600 --before
  default-reset --after hard-reset write-flash 0xe000 <otadata-blank.bin>
  0x10000 <app.bin>` (esptool v5 spelling), so the bootloader, which falls
  back to the first app slot when otadata is blank, starts the new image.
  otadata is cleared by writing it blank (8 KB of 0xFF, what an erase
  leaves) in the same run rather than by a second `erase-region` run: one
  connection, one hash check and one restart. esptool writes the files in
  address order, so otadata is cleared first; if the app write is then cut,
  the bootloader finds no valid image in app0 and tries the other slot.
  NVS and the SD card are kept.
- Reinstall everything, after a confirmation: the factory image in two
  parts in one run, `write-flash 0x0 <full-boot.bin> 0xe000 <full-rest.bin>`:
  the bootloader and partition table (0x0-0x8FFF), then otadata and the app
  (0xE000 to the end). NVS (0x9000-0xDFFF) is not written: it holds the
  protected-book keys (DeviceSecret), the plugin device ID and the
  TrustedTime floor, which writing the image whole would wipe (its NVS is
  all 0xFF). Settings, Wi-Fi and pairings are on the SD card, so both
  actions keep them. The NVS offset and size come from the image's own
  partition table at 0x8000 (MD5 entry checked); the image is refused unless
  it has one NVS partition before otadata, otadata at 0xE000 (0x2000) and
  app0 at 0x10000 (0x640000), NVS offset and size in whole 4 KB sectors (so
  writing around it erases none of it), and no factory app partition (the
  bootloader would start that instead of app0). The bootloader's chip ID
  must be the ESP32-S3's. The file is read once: the bytes checked are the
  bytes split and written. (Owner, 2026-12-30.)
- Reinstall starts app0: the real `firmware.factory.bin` (checked
  2026-12-30) has otadata entry 0 at 0xE000 with seq 1 and a valid CRC, which
  selects ota_0 (app0), and entry 1 at 0xF000 unused (seq 0, the rest 0xFF).
- The image is written as it is. esptool v5.3.0 `write-flash` defaults flash
  mode, frequency and size to `keep` (`esptool/__init__.py` lines 290, 297
  and 322, `@add_spi_flash_options(allow_keep=True)` on `write_flash_cli`,
  line 782), so it does not patch the bootloader header.
- Cancel is allowed only until esptool says writing has started, and that
  line reaches the hub before the first erase: in v5.3.0 (upstream sdist),
  `log.print` flushes while a stage is active (`logger.py` lines 154-161),
  and `write_flash` starts a stage (`cmds.py` line 1416) before it prints
  `Compressed ... bytes to ...` (`loader.py` line 1436, in
  `flash_defl_begin`, before it sends FLASH_DEFL_BEGIN, which erases) or,
  uncompressed without the stub, `Erasing flash...` (`cmds.py` line 1420).
  The flush also sends the unflushed lines before it (`Flash will be
  erased...`). Left open: a Cancel in the few milliseconds between that
  flush and the hub reading the line still stops esptool.
- Each run writes its files under new names (`createTempFile`) in that
  folder and deletes them when it ends, so two runs, or two Windows users of
  the shared folder, never use the same file.
- esptool prints each file's path when it writes more than one, and the
  Windows build crashes on a path the code page can't encode, so the files
  it writes live in a folder it can print (the hub's firmware folder, else
  `%ProgramData%\CrossPDA Hub\firmware`); an app image elsewhere is copied in.
- Why not the other slot like the device does: the hub cannot easily tell
  which slot runs; writing app0 and clearing otadata is always correct.

### D3. Checks in Kotlin before esptool runs

Ported from `FirmwareFlasher.cpp`: size at least 64 KB (the device's
`TOO_SMALL`) and at most 6,553,600 B, image magic 0xE9, chip ID 9 (ESP32-S3),
segment table within the file, XOR checksum and the appended SHA-256, and a
board-tag scan (refuse another board; warn when there is no tag).

The version for display comes from a version tag,
`CROSSPDA-VERSION-V1:<version>;`, which the firmware stores once in .rodata
beside the board tag, holding `CROSSPOINT_VERSION` (task 1.2, a firmware
change). It is found with the board tag's rules: in segment data only, up to
47 printable characters (0x21-0x7E) before the `;`; the first non-empty one
counts. Why not `esp_app_desc_t`: every env, release builds included, links
the prebuilt Arduino core, whose app description is its own (project
`arduino-lib-builder`, version its git hash), so it never holds ours. An
image with no version tag (older builds, other projects) shows no version; a
downloaded release then shows the version from its asset name.

Shared fixtures in `test/pim_fixtures/firmware/`: small synthetic images
written by `make_firmware_fixtures.py` (valid, truncated, another board's tag,
no version tag, no tags) rather than a real 6 MB build.

### D4. Releases

The releases page URL is a build setting of the hub, like the firmware's
`CROSSPDA_RELEASES_URL`; with none set, only "Choose a file..." shows. The hub
reads the GitHub releases API, picks the newest non-draft release with the
`-x4pro.bin` asset, downloads to its cache folder, and checks size then D3.
Downloads are kept until a newer one replaces them. Nothing about the user is
sent beyond a plain HTTP request with a generic User-Agent.

### D5. Finding the device

The hub lists serial ports and picks those with Espressif's USB ID
(303A:1001, USB-Serial/JTAG). One port: used. Several: a drop-down. None:
the "plug in" message; if the owner says it is plugged in, the page shows the
download-mode steps: hold the left button while pressing Power (or while
plugging in). The left button is GPIO0, the ESP32-S3's boot strap pin, which
the chip reads at reset: held low then, it starts the ROM download mode.
To be confirmed on hardware in task 4.2.

### D6. Sync and flashing do not overlap

Starting an update stops "always in sync" and waits for any running sync to
end; they use different links (Wi-Fi vs USB) but a device restarting mid-sync
would leave a needless error. Sync resumes after.

The hold covers every Go the hub sends: the sync page's automatic and Sync
now requests, and Go already queued in the server (`HubServer.pauseGo`, which
`advanceGo` honours). The page waits until the server is idle: no Go out
waiting for its session and no session running (`HubServer.goIdle`). A
session a device starts on its own (without a Go) is not held back: the hub
can't refuse one politely, and the owner who is updating firmware over USB
is not also starting a sync on the device.

## Risks / Trade-offs

- A cut write leaves no working app: the ROM download mode still works, so
  Try again recovers (D5's steps when auto-reset fails).
- esptool output wording can change between versions: pinned version, a test
  on its progress lines.
- Installer size grows by 10-20 MB.

## Migration Plan

None; a new feature.

## Later

- Show the device's firmware version: add it to the sync PairHello/Hello in
  a later protocol version.
- macOS and Linux packages with esptool.
