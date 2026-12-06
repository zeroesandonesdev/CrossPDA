# Spec Delta

## Purpose

Defines how the hub apps connect CrossPalm to outside services through plugins,
so the device firmware never needs to know about any service, and so the same
service is never synced twice from two places.

## ADDED Requirements

### Requirement: Plugins translate between CrossPalm and a service
A plugin SHALL sync a chosen subset of CrossPalm data with one external service, translating between CrossPalm's data model and the service's. The device SHALL NOT contain plugin code or service credentials; plugins SHALL run only in hub apps.

#### Scenario: Service credentials stay on the hub
- **WHEN** a plugin that needs a password or token is set up
- **THEN** the credentials are stored only on that hub copy and never synced to the device

### Requirement: Each service has exactly one owner
Each configured external service SHALL be synced by exactly one hub copy, its owner. Other copies SHALL receive that service's data only through CrossPalm sync, and SHALL refuse to run the same plugin for the same account while another copy owns it.

#### Scenario: Second hub
- **GIVEN** the desktop owns the Joplin plugin
- **WHEN** the user tries to enable Joplin on the Android app for the same account
- **THEN** the app explains the desktop owns it and offers to move ownership instead

### Requirement: External IDs travel with the data
The record of which external record belongs to which CrossPalm item SHALL be stored as CrossPalm data and synced between copies, so ownership can move between copies without creating duplicates.

#### Scenario: Moving ownership
- **GIVEN** the desktop owns Joplin and has synced 360 notes
- **WHEN** ownership moves to the Android app and it syncs Joplin
- **THEN** no note is duplicated in CrossPalm or in Joplin

### Requirement: Plugins only change what they own
A plugin SHALL only create, change or delete items and fields in the parts of CrossPalm it syncs, and SHALL NOT remove links, roles or fields it does not understand.

#### Scenario: Link kept
- **GIVEN** a note synced with Joplin is attached to a CrossPalm task
- **WHEN** the note is edited in Joplin and synced
- **THEN** the note's text changes and it is still attached to the task

### Requirement: Plugins report what they did
Every plugin run SHALL report items added, changed and deleted on each side, and any items it could not sync with the reason.

#### Scenario: Unsupported item
- **WHEN** a plugin meets an item it cannot represent in its service
- **THEN** the run finishes, and the report lists that item and why it was skipped

### Requirement: Hub can deliver weather to the device
When the device's weather source is "Hub" or "Both", the hub copy it syncs with SHALL fetch the forecast for the device's chosen location and deliver it on sync.

#### Scenario: Forecast on sync
- **GIVEN** the device's weather source is Hub
- **WHEN** the device syncs with the desktop
- **THEN** the device receives a forecast and the weather widget shows its age
