# Spec Delta

## Purpose

Defines the desktop app, the "Palm Desktop" of CrossPalm: a full copy of the
user's organiser on their computer, with the same four apps and organisation as
the device, plus backup and restore.

## ADDED Requirements

### Requirement: The desktop app holds a full copy of the store
The desktop app SHALL keep its own complete copy of the user's CrossPalm data, using the same data model as the device, so it works without the device present.

#### Scenario: Device not present
- **GIVEN** the desktop has synced with the device before
- **WHEN** the desktop app is opened with the device switched off
- **THEN** all notes, tasks, events and contacts from the last sync are available and editable

### Requirement: Same four apps and organisation as the device
The desktop app SHALL offer Notes, Tasks, Calendar and Contacts with the same roles, notebooks (used as categories), tags, two-way links, Details settings and context-aware Link actions as the device.

#### Scenario: Note becomes a scheduled task on the desktop
- **WHEN** a note is made a task and then scheduled on the desktop, and the copies sync
- **THEN** on the device it is the same single item in Notes, Tasks and Calendar, with its attachments

### Requirement: Long writing is comfortable on the desktop
The desktop app SHALL edit note bodies as Markdown with a full keyboard, and SHALL preserve attachment placeholders and Markdown it does not display.

#### Scenario: Editing a Joplin note's text
- **GIVEN** a note containing an attachment link
- **WHEN** text around it is edited on the desktop
- **THEN** the attachment link is unchanged

### Requirement: Backup and restore of the whole store
The desktop app SHALL export the whole store to a single backup file and restore from one. Restoring SHALL ask for confirmation and say that the restored data will be synced to paired copies.

#### Scenario: Backup
- **WHEN** Backup is chosen
- **THEN** a single file containing every record, including deletion markers and private items, is saved where the user chooses

#### Scenario: Restore
- **GIVEN** a backup file from last week
- **WHEN** it is restored and confirmed
- **THEN** the desktop store matches the backup, and the next sync brings paired copies up to date

### Requirement: Private items need the PIN on the desktop too
Private items on the desktop SHALL be hidden until the same PIN as on the device is entered.

#### Scenario: Private contact
- **GIVEN** a private contact synced from the device
- **WHEN** the desktop Contacts list is shown without the PIN
- **THEN** the contact is not listed
