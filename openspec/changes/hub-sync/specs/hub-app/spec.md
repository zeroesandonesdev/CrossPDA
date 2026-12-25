# Spec Delta

## Purpose

Defines the desktop app, the "Palm Desktop" of CrossPDA: a full copy of the
user's organiser on their computer, with the same four apps and organisation as
the device, plus backup and restore.

## ADDED Requirements

### Requirement: The desktop app holds a full copy of the store
The desktop app SHALL keep its own complete copy of the user's CrossPDA data, using the same data model as the device, so it works without the device present.

#### Scenario: Device not present
- **GIVEN** the desktop has synced with the device before
- **WHEN** the desktop app is opened with the device switched off
- **THEN** all notes, tasks, events and contacts from the last sync are available and editable

### Requirement: Same four apps and organisation as the device
The desktop app SHALL offer Notes, Tasks, Calendar and Contacts with the same roles, notebooks (used as categories), tags, two-way links, Details settings and context-aware Link actions as the device. As on the device since its design D40, an existing item does not gain roles: a related task or event is made with Link, New, and items that already hold several roles show and edit each role's settings (owner, 2026-12-25).

#### Scenario: Note gets a scheduled task on the desktop
- **GIVEN** a note containing an attachment link
- **WHEN** Link, New task is used on the note on the desktop, the new task is given a due date, and the copies sync
- **THEN** on the device the note is unchanged, with its attachment link, and the task is linked to it and shows in Tasks and in the Calendar's Tasks mode on its due date

### Requirement: Every tag is shown and edited on the desktop
The desktop app SHALL show and edit every tag on an item, where the device shows the first tag as its Category, and SHALL never remove a tag the user did not remove (owner, 2026-12-25).

#### Scenario: Several tags kept
- **GIVEN** a note with several tags imported from Joplin
- **WHEN** one tag is added or removed on the desktop
- **THEN** every other tag is kept

### Requirement: Long writing is comfortable on the desktop
The desktop app SHALL edit note bodies as Markdown with a full keyboard, and SHALL preserve attachment placeholders and Markdown it does not display.

#### Scenario: Editing a Joplin note's text
- **GIVEN** a note containing an attachment link
- **WHEN** text around it is edited on the desktop
- **THEN** the attachment link is unchanged

### Requirement: Backup and restore of the whole store
The desktop app SHALL export the whole store to a single backup file and restore from one. Restoring SHALL offer two modes, ask for confirmation, and say that the result will be synced to paired copies; the device SHALL offer the same two modes for its own backups (owner, 2026-12-24).

#### Scenario: Backup
- **WHEN** Backup is chosen
- **THEN** a single file containing every record, including deletion markers and private items, is saved where the user chooses

### Requirement: Restore from backup makes the backup win
"Restore from backup" SHALL replace the current data with the backup's and spread it to every paired copy on the next sync; note text typed on other copies since, and not edited on the restoring copy, SHALL be kept as conflict notes; note text edited on the restoring copy since the backup SHALL be replaced, even where that edit was of text from another copy.

#### Scenario: Restore from backup
- **GIVEN** a backup file from last week, and a task's due date changed on the device since
- **WHEN** Restore from backup is chosen and confirmed, and the copies sync
- **THEN** every copy has the data as in the backup, including the task's old due date

#### Scenario: Restore from backup keeps text typed elsewhere
- **GIVEN** a backup file from last week, and a note's text edited on the device since
- **WHEN** Restore from backup is chosen on the desktop and the copies sync
- **THEN** the note has the backup's text and the device's text is kept as a conflict note

#### Scenario: Restore from backup rolls back text edited here
- **GIVEN** a backup file from last week, a note's text edited on the device since, and that text then edited again on the desktop
- **WHEN** Restore from backup is chosen on the desktop and the copies sync
- **THEN** the note has the backup's text and no conflict note is made

### Requirement: Restore latest brings back only what was lost
"Restore latest" SHALL bring back only records that are in the backup but were deleted or are missing since, and SHALL leave every other record as it is.

#### Scenario: Restore latest
- **GIVEN** a backup file from last week, a note deleted since, and another note edited since
- **WHEN** Restore latest is chosen and confirmed
- **THEN** the deleted note is back and the edited note keeps its newer text

### Requirement: Private items need the PIN on the desktop too
Private items on the desktop SHALL be hidden until the PIN is entered. The PIN SHALL be one value for all paired copies: it can be set, changed or removed on the device or on the desktop, and the change reaches the other copies at the next sync, where private items are hidden again until the new PIN is entered (owner, 2026-12-24).

#### Scenario: Private contact
- **GIVEN** a private contact synced from the device
- **WHEN** the desktop Contacts list is shown without the PIN
- **THEN** the contact is not listed

#### Scenario: PIN changed on the desktop
- **GIVEN** the PIN is changed on the desktop
- **WHEN** the device syncs
- **THEN** the device hides private items and shows them only after the new PIN is entered
