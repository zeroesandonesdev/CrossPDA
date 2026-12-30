# Tasks: hub-firmware-update

Built by the session that owns `hub/`. Commit and push each part after its
checks and a review, as for hub-desktop-redesign.

## 1. Image checks

- [x] 1.1 A Kotlin firmware image checker (D3) with a version reader, and fixtures in `test/pim_fixtures/firmware/` (an x4pro image, the image truncated, the image with another board's tag, a file with no tag). Verify `./gradlew :shared:test`
  - As built: `hub/shared/.../firmware/FirmwareImage.kt`, tests in `FirmwareImageTest.kt`; verify with `./gradlew :shared:jvmTest` (the module has no `test` task). The version comes from the version tag of 1.2, not from `esp_app_desc_t` (the Arduino core's own; see D3). The 64 KB minimum is ported (`minSize`, lowered only in tests). The fixtures are synthetic images just over 64 KB (mostly zeros) written by `test/pim_fixtures/firmware/make_firmware_fixtures.py`, not a real 6 MB build: valid, truncated, another board, no version tag, no tags. `esptool image_info` reads them as valid. A real x4pro build (before 1.2) passes the checks, with no version.
- [x] 1.2 Firmware: the version tag (firmware change, built by the firmware session). Store `CROSSPDA-VERSION-V1:<CROSSPOINT_VERSION>;` once in .rodata beside the board tag (`src/network/FirmwareBoardTag.cpp`), so every image carries it; at most 47 printable characters (0x21-0x7E), no `;`. Verify the hub reads it from a `pio run -e x4pro` build
  - As built (2026-12-30): `board_tag::VERSION_TAG` = `"CROSSPDA-VERSION-V1:" CROSSPOINT_VERSION ";"` beside `TAG` in `src/network/FirmwareBoardTag.cpp`, with `version()`/`versionLen()` like `boardName()`. Settings > About's Firmware row reads it through `version()`, which keeps it in every image (--gc-sections would drop an unreferenced array). Two `static_assert`s fail the build if `CROSSPOINT_VERSION` is over 47 bytes or holds a space, `;` or a non-printable byte; `scripts/git_branch.py` (`dev_version`) turns such characters in a branch name into `-` and cuts the branch so a dev version fits 47. Release versions (`2.1.0`, `0.1.0`, `-rc+<7-hex>`, `-slim`) fit. The tag appears once in the x4pro and default `firmware.bin`; a port of `FirmwareImage.check` reads the x4pro build as OK, board x4pro, version `2.1.0-dev-crosspda-8ced5104`. Cost: x4pro +100 B (6,317,138 B), default +86 B (5,454,995 B: the 49-byte tag, two accessors, About +16 B); RAM unchanged.

## 2. Sources

- [x] 2.1 The releases client (D4): newest release with an `-x4pro.bin` asset, download with progress and cancel into the cache, size check, then 1.1; offline and no-URL cases. Verify desktop tests with a recorded API response
  - As built: `hub/desktop/.../FirmwareReleases.kt`, tests in `FirmwareSourcesTest.kt`. The URL is `hub.releasesUrl` in `hub/gradle.properties` (the `/releases` list), written into the app's resources at build time. Drafts, pre-releases, assets still uploading and assets with no size are skipped. A kept download is reused when GitHub's `digest` matches, or with no digest when the asset ID and `updated_at` match (kept in `<asset>.upload`); a fresh download is checked against the digest too. Cancel (`DownloadCancel`) closes the connection, so a waiting read ends at once. The result's version is the version tag's, else the asset name's. The API answer fixture (`releases.json`) is written in GitHub's shape by the generator, since the project has no releases yet.
- [x] 2.2 "Choose a file..." with the 1.1 checks and their messages
  - As built: the checks and messages only (`hub/desktop/.../FirmwareFile.kt`, `checkFirmwareFile`, which blocks: call it off the UI thread); the button and file dialog come with the page in 4.1.

## 3. Flashing

- [x] 3.1 The esptool runner (D1, D2): port discovery by USB ID (D5), the update and reinstall commands, progress parsed into steps and percent, cancel before writing, exit codes to messages. Verify desktop tests against recorded esptool output
  - As built: `hub/desktop/.../EsptoolRunner.kt` (`FlashRun`, which takes the esptool path) and `DevicePorts.kt` (`findDevicePorts`: on Windows a PowerShell CIM query of present Ports-class devices, on Linux sysfs), tests in `EsptoolRunnerTest.kt` against esptool v5.3.0 output written by hand in `hub/desktop/src/test/resources/esptool/`. Written against v5.3.0 (the copy PlatformIO uses here); 3.2 should pin a build with the same output. esptool's exit codes are only 0, 1 (pySerial error) and 2 (any other error), so failures are told apart by its error text; any failure after writing starts gives the "may not start" message. The update clears otadata by writing it blank in the same run (D2).
- [ ] 3.2 Packaging: download the pinned esptool Windows build, check its SHA-256, install it beside the hub with its licence; a packaging test that runs `esptool version`. Verify `package-windows.ps1`
  - Notes from 3.1: check the packaged esptool with piped output (as the hub runs it: stdout and stderr to a pipe, `NO_COLOR=1`, `PYTHONUNBUFFERED=1`, `PYTHONIOENCODING=utf-8`, `PYTHONUTF8=1`, no `TERM`), and record whether the build is one-file or one-folder (a one-file build runs esptool as a child process; cancel stops descendants first).
  - Ship an `esptool.cfg` with an empty `[esptool]` section in the folder the hub runs esptool from (`FlashRun`'s `workDir`), so esptool doesn't go looking for a config file in the home folder.

## 4. Page

- [ ] 4.1 The "Update firmware..." page and the Reinstall confirmation on DialogCard, reached from the Sync page's This computer section and the Help menu; sync paused while flashing (D6). Verify desktop tests
- [ ] 4.2 Owner check on Windows with a real X4 Pro: update from a release, from a local build, reinstall everything, unplug at 40% then Try again, and the download-mode steps (record the button combination in design D5)

## 5. Wrap-up

- [ ] 5.1 `hub/README.md` and HANDOVER: how to update firmware from the hub, and the esptool version
