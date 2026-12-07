# Spec Delta

## Purpose

Defines how CrossPDA firmware is updated and flashed, so that an update never
replaces CrossPDA with stock CrossPoint and installing a new build never loses
the user's data or settings.

## ADDED Requirements

### Requirement: Updates come only from CrossPDA releases
Over-the-air update checks SHALL look only at CrossPDA's own release location. The firmware SHALL NOT offer or install CrossPoint releases.

#### Scenario: New CrossPoint release
- **GIVEN** CrossPoint has published a newer release than the installed CrossPDA
- **WHEN** the device checks for updates
- **THEN** no update is offered

### Requirement: Updates can be switched off
The user SHALL be able to turn update checks off. With no CrossPDA release location configured in the build, update checks SHALL be off and the menu SHALL say so.

#### Scenario: Build without releases
- **GIVEN** a build with no release location configured
- **WHEN** the update menu is opened
- **THEN** it says updates are not available for this build and makes no network request

### Requirement: The store is backed up before an update
Before installing an update, the device SHALL write a backup of the store, and SHALL NOT install if that backup fails.

#### Scenario: Update with data
- **WHEN** an update is accepted
- **THEN** a store backup is written to `/CrossPDA/backups/` before the new firmware is installed

#### Scenario: Store not open or read-only
- **GIVEN** the store was not opened (recovery mode, after a crash, or it failed to open), or is read-only or its saves were refused after a card error
- **WHEN** an update is accepted
- **THEN** it installs without a backup, so an update can still fix a store that won't open

#### Scenario: Clock not set
- **GIVEN** the device has never had a trusted time
- **WHEN** an update is accepted
- **THEN** it is not installed, and the screen says the clock is not set and to connect to Wi-Fi

### Requirement: Flashing an app image keeps data and settings
Installing a new CrossPDA build as an app image (over the air, `pio run -t upload`, or `firmware.bin` written at the app offset) SHALL keep all CrossPDA data and settings, CrossPoint settings, Wi-Fi networks, reading progress and the internal settings area (NVS).

#### Scenario: Flashing a new build over a device in use
- **GIVEN** a device with notes, tasks, events, contacts, changed CrossPDA settings, a saved Wi-Fi network and a book in progress
- **WHEN** a newer CrossPDA build is flashed with `pio run -t upload`
- **THEN** after restart all of those are unchanged

### Requirement: Release files say which one keeps data
Each CrossPDA release SHALL provide `firmware.bin` as the update file, and SHALL label `firmware.factory.bin` as for first installs only, stating that it resets the device's internal settings area (the device secret).

#### Scenario: Choosing a file
- **WHEN** the user reads a release's download list
- **THEN** `firmware.bin` is marked as the file for updating a device that already runs CrossPDA

### Requirement: Partition layout changes keep data areas in place
A build that changes the flash partition layout SHALL keep the NVS area and the first app area at their existing offsets and sizes, so flashing it does not erase the internal settings area.

#### Scenario: Freeing program space
- **GIVEN** a new layout that shrinks the font-cache area to enlarge the app areas
- **WHEN** it is flashed over an existing device
- **THEN** the NVS area keeps its contents, and only the font cache is rebuilt
