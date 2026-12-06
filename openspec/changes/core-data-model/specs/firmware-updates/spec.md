# Spec Delta

## Purpose

Defines how CrossPDA firmware is updated, so that an over-the-air update never
replaces CrossPDA with stock CrossPoint and silently removes the user's
organiser.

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
