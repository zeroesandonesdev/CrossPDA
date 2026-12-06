# Spec Delta

## Purpose

Defines device-level security in the Palm tradition: owner details shown if the
device is lost, an optional PIN lock on wake, and a single PIN shared with
private records.

## ADDED Requirements

### Requirement: Owner information on the sleep screen
The user SHALL be able to enter owner information (such as a name and a contact number), which SHALL be shown on the sleep screen when set.

#### Scenario: Lost device
- **GIVEN** owner information "If found please call 07700 900000" is set
- **WHEN** the device sleeps
- **THEN** the sleep screen shows that text

### Requirement: Optional lock on wake
The user SHALL be able to require the PIN on wake, either on every wake or only after the device has slept longer than a chosen number of minutes. While locked, no PIM data SHALL be shown, apart from owner information and the time.

#### Scenario: Locked after a long sleep
- **GIVEN** lock after 15 minutes is set
- **WHEN** the device is woken after sleeping for an hour
- **THEN** the PIN is asked for before any item is shown

#### Scenario: Short sleep
- **GIVEN** lock after 15 minutes is set
- **WHEN** the device is woken after 2 minutes
- **THEN** it opens without asking for the PIN

### Requirement: One PIN for lock and private records
The same PIN SHALL unlock the device and show private records. Unlocking the device SHALL NOT by itself show private records.

#### Scenario: Unlocked but private still hidden
- **GIVEN** lock on wake is on and a private contact exists
- **WHEN** the device is unlocked with the PIN
- **THEN** the private contact is still hidden until private records are shown with the PIN

### Requirement: Alarms show while locked
Alarm and timer notices SHALL show over the lock screen with only their label, and dismissing them SHALL NOT unlock the device.

#### Scenario: Alarm on a locked device
- **WHEN** a locked device wakes for an alarm labelled "Training"
- **THEN** "Training" is shown with Dismiss, and the device stays locked
