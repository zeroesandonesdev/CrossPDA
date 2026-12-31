# Spec Delta

## Purpose

Lets the desktop app write new firmware to an X4 Pro over its USB cable.

## ADDED Requirements

### Requirement: Firmware page
The hub SHALL have an "Update firmware..." page, reached from the Sync page's "This computer" section and from the Help menu. It SHALL show the newest release found, a "Choose a file..." button, the connected device's port, and an Update button that stays disabled until a checked file and a device are both present.

#### Scenario: Opening the page with no device
- **WHEN** "Update firmware..." is opened and no X4 Pro is plugged in
- **THEN** the page says "Plug the X4 Pro into this computer with a USB cable" and Update is disabled

### Requirement: Firmware from releases or a file
The hub SHALL look for the newest release on the configured releases page and offer its `crosspda-<version>-x4pro.bin`. It SHALL also accept a `.bin` file the owner chooses. A failed or offline release check SHALL NOT block choosing a file.

#### Scenario: Offline
- **GIVEN** the computer has no internet connection
- **WHEN** the page opens
- **THEN** it says "Can't reach the releases page" and "Choose a file..." still works

#### Scenario: A file built by the owner
- **WHEN** the owner chooses `firmware.bin` from `.pio/build/x4pro`
- **THEN** the page shows the file's name, size and the version from its version tag (`CROSSPDA-VERSION-V1:<version>;`), and Update is enabled once a device is found

#### Scenario: A file with no version tag
- **WHEN** the owner chooses an image that carries no version tag
- **THEN** the page shows the file's name and size with no version, and the file is otherwise checked as usual

### Requirement: Images are checked before writing
The hub SHALL refuse a file that is smaller than 64 KB, that is not an ESP32-S3 app image, that fails the image's own checksum or SHA-256, that is larger than the 6,553,600-byte app slot, or whose board tag names a board other than the X4 Pro. A file with no board tag SHALL be allowed after a warning. A downloaded release SHALL also match the size the releases page gave.

#### Scenario: Wrong board
- **WHEN** the chosen image carries the board tag of another board
- **THEN** the page says "This firmware is for a different device" and Update stays disabled

#### Scenario: Truncated download
- **WHEN** a release download is cut off
- **THEN** the image check fails, the page says "The download was incomplete" and offers Try again

### Requirement: Update keeps settings
An update SHALL write the app image to the first app slot (offset 0x10000) and clear the boot choice (otadata, 0xE000-0xFFFF) so the device starts that slot, and SHALL NOT write any other area. "Reinstall everything" SHALL, only after a confirmation, write the factory image except its NVS partition (0x9000-0xDFFF, found from the image's partition table), so the protected-book keys, the plugin device ID and the trusted-time floor are kept; an image whose partition layout is not the X4 Pro's SHALL be refused. The SD card is never touched.

#### Scenario: Reinstall everything
- **WHEN** the owner chooses Reinstall everything with a full image
- **THEN** the hub asks first, saying "This reinstalls the X4 Pro's firmware from the start. Your books, settings, Wi-Fi and pairings are kept."
- **AND** after the owner confirms it writes 0x0-0x8FFF and 0xE000 to the end of the image in one run, leaving NVS as it was

#### Scenario: Normal update
- **GIVEN** the device last updated itself into its second app slot
- **WHEN** an update finishes
- **THEN** the device restarts into the new firmware in the first slot with its Wi-Fi, pairing and reading settings kept

### Requirement: Progress and failure
The page SHALL show the steps (Connecting, Writing with a percentage, Checking, Restarting) and allow Cancel only before writing starts. If the device cannot be reached, it SHALL explain how to put the X4 Pro into download mode. A failure while writing SHALL say the device may not start until an update succeeds, and offer Try again.

#### Scenario: Unplugged while writing
- **WHEN** the cable is pulled at 40%
- **THEN** the page says "Writing stopped. Plug the X4 Pro back in and try again; it may not start until firmware is written." and offers Try again
