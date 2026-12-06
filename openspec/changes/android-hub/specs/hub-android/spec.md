# Spec Delta

## Purpose

Defines the Android hub app: a full CrossPDA copy on the user's phone that can
sync with the X4 Pro anywhere and with the desktop app, and hosts phone plugins.

## ADDED Requirements

### Requirement: The Android app holds a full copy and the same apps
The Android app SHALL keep its own complete copy of the store and offer the same four apps, notebooks, links, Details and Link actions as the desktop app.

#### Scenario: Offline on the phone
- **GIVEN** the phone has synced before
- **WHEN** the app is opened with no network
- **THEN** all items from the last sync are available and editable

### Requirement: Device sync over Bluetooth LE or Wi-Fi
The phone SHALL sync with a paired X4 Pro over Bluetooth LE when no shared Wi-Fi network is available, and over Wi-Fi when it is, using the same sync rules as the desktop.

#### Scenario: Away from home
- **GIVEN** the device and phone are paired and there is no Wi-Fi
- **WHEN** Sync is chosen on the device
- **THEN** they sync over Bluetooth LE and the device shows the result

### Requirement: The phone syncs with the desktop app too
The Android app SHALL sync with the desktop app as another paired copy, so changes made on any of the three copies reach the other two.

#### Scenario: Three copies
- **GIVEN** a note edited on the device and synced to the phone
- **WHEN** the phone later syncs with the desktop
- **THEN** the desktop has the edited note without the device being present

### Requirement: Private items are hidden behind the PIN
Private items on the phone SHALL be hidden until the PIN is entered, as on the device and desktop.

#### Scenario: Private note on the phone
- **WHEN** the Notes list is shown on the phone without the PIN
- **THEN** private notes are not listed

### Requirement: Phone location is delivered on sync
If the user allows it, the phone SHALL send its current location, rounded to 2 decimal places, to the device on each sync, for the weather app's Current place. The location SHALL NOT be stored in any item.

#### Scenario: Current place
- **GIVEN** location sharing is allowed
- **WHEN** the phone syncs with the device
- **THEN** the device's weather app has a Current place with the sync time
