# Tasks: hub-firmware-update

Built by the session that owns `hub/`. Commit and push each part after its
checks and a review, as for hub-desktop-redesign.

## 1. Image checks

- [ ] 1.1 A Kotlin firmware image checker (D3) with a version reader, and fixtures in `test/pim_fixtures/firmware/` (an x4pro image, the image truncated, the image with another board's tag, a file with no tag). Verify `./gradlew :shared:test`

## 2. Sources

- [ ] 2.1 The releases client (D4): newest release with an `-x4pro.bin` asset, download with progress and cancel into the cache, size check, then 1.1; offline and no-URL cases. Verify desktop tests with a recorded API response
- [ ] 2.2 "Choose a file..." with the 1.1 checks and their messages

## 3. Flashing

- [ ] 3.1 The esptool runner (D1, D2): port discovery by USB ID (D5), the update and reinstall commands, progress parsed into steps and percent, cancel before writing, exit codes to messages. Verify desktop tests against recorded esptool output
- [ ] 3.2 Packaging: download the pinned esptool Windows build, check its SHA-256, install it beside the hub with its licence; a packaging test that runs `esptool version`. Verify `package-windows.ps1`

## 4. Page

- [ ] 4.1 The "Update firmware..." page and the Reinstall confirmation on DialogCard, reached from the Sync page's This computer section and the Help menu; sync paused while flashing (D6). Verify desktop tests
- [ ] 4.2 Owner check on Windows with a real X4 Pro: update from a release, from a local build, reinstall everything, unplug at 40% then Try again, and the download-mode steps (record the button combination in design D5)

## 5. Wrap-up

- [ ] 5.1 `hub/README.md` and HANDOVER: how to update firmware from the hub, and the esptool version
