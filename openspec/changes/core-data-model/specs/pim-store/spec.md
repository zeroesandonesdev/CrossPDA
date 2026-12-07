# Spec Delta

## Purpose

Defines how PIM data is kept on the device's SD card: where it lives, how it
survives power loss, and the identity, version and deletion information every
record carries so that later sync between copies needs no format change.

## ADDED Requirements

### Requirement: CrossPDA settings are kept with the store
All CrossPDA settings (such as home screen, widgets, button mappings, density, refresh, date formats, weather places and the private PIN) SHALL be stored as records in the store in `/CrossPDA/`, and SHALL be included in backups. They SHALL NOT be stored in the internal settings area (NVS) or under `/.crosspoint/`.

#### Scenario: Reader cache cleared
- **GIVEN** the home screen is set to Launcher and two weather places are saved
- **WHEN** the user deletes `/.crosspoint/` and restarts
- **THEN** the home screen is still Launcher and both places are still saved

### Requirement: Store lives in its own folder on the SD card
The store SHALL keep all of its files in the `/CrossPDA/` folder at the root of the SD card. It SHALL NOT keep data under `/.crosspoint/`, which CrossPoint treats as a disposable cache.

#### Scenario: Clearing the reader cache
- **GIVEN** a store with items
- **WHEN** the user deletes `/.crosspoint/` and restarts
- **THEN** all items, notebooks, tags and links are still present

### Requirement: Saved changes survive power loss
A change SHALL be durable once the store reports it saved. If power is lost during a save, the store SHALL reopen with every earlier saved change intact and the interrupted change either fully applied or not applied at all.

#### Scenario: Power cut mid-save
- **GIVEN** 100 saved items
- **WHEN** power is lost while a 101st item is being saved and the store is reopened
- **THEN** the 100 items are intact and the 101st is either complete or absent

### Requirement: Damaged files do not lose other records
If a store file is partly unreadable, the store SHALL open with every record it can read, report that damage was found, and SHALL NOT overwrite the damaged file until a copy of it has been kept.

#### Scenario: Corrupted record
- **GIVEN** a store file where one record's bytes are damaged
- **WHEN** the store is opened
- **THEN** all other records load, damage is reported, and a copy of the original file is kept in `/CrossPDA/`

### Requirement: Every record has a random 128-bit ID
Every item, notebook, tag and link SHALL have an ID of 128 random bits, written as 32 lowercase hexadecimal characters. IDs SHALL never be reused, including after deletion.

#### Scenario: ID format
- **WHEN** an item is created
- **THEN** its ID matches `^[0-9a-f]{32}$` and differs from every other ID in the store

### Requirement: Every record carries its origin and version
Every record SHALL store the ID of the store copy that last changed it and a version that increases with every change. Versions SHALL keep increasing on this copy even if the wall clock moves backwards.

#### Scenario: Clock set back
- **GIVEN** an item last changed with the clock at 12:00
- **WHEN** the clock is set back to 11:00 and the item is changed again
- **THEN** the new version is greater than the previous one

#### Scenario: Copy identity
- **WHEN** a new store is created
- **THEN** it generates a random copy ID, stores it, and stamps it as the origin of every record it changes

### Requirement: Deletions leave a marker
Deleting a record SHALL replace it with a deletion marker keeping its ID, origin, version and type. Deleted records SHALL NOT appear in any query. Markers SHALL be kept until a later sync change defines when they may be removed.

#### Scenario: Deleted item
- **WHEN** an item is deleted
- **THEN** it is not returned by any query, and a deletion marker with its ID and a higher version is stored

### Requirement: Unknown fields are preserved
When the store reads a record containing fields it does not recognise, it SHALL keep those fields and write them back unchanged when that record is next saved.

#### Scenario: Field from a newer app
- **GIVEN** a record written by a newer CrossPDA version with an extra field
- **WHEN** this version edits the record's title and saves it
- **THEN** the extra field is still present and unchanged

### Requirement: Format version is checked on open
The store SHALL record its format version. A store whose format is newer than the firmware understands SHALL be opened read-only, and a store in an older format SHALL be upgraded only after a copy of the original has been kept.

#### Scenario: Newer format
- **GIVEN** a store written by a newer format version
- **WHEN** older firmware opens it
- **THEN** items can be read, any save is refused, and the user is told the store is newer

### Requirement: Large note bodies are supported
The store SHALL accept bodies of at least 512 KB and titles of at least 255 bytes of UTF-8. Text SHALL be stored exactly as given.

#### Scenario: Largest Joplin note
- **WHEN** a 300 KB Markdown body with non-ASCII characters is saved and read back
- **THEN** the text read back is byte-for-byte identical

### Requirement: Text search across all items
The store SHALL find items in which every word of the search appears somewhere in the title or body, in any order, ignoring case for ASCII letters, across all roles. Words are separated by ASCII spaces, tabs and line breaks only; other text, including non-ASCII letters, is compared byte for byte, without Unicode case folding or normalisation. Each result SHALL say whether the title matched, and title matches SHALL be listed before body-only matches.

#### Scenario: Words in any order
- **GIVEN** a note whose body contains "posts for the fence"
- **WHEN** "fence posts" is searched
- **THEN** the note is returned

#### Scenario: Title matches first
- **GIVEN** a note whose body contains "gravel board" and a task titled "Gravel delivery"
- **WHEN** "gravel" is searched
- **THEN** both are returned, the task first as a title match and the note as a body match

#### Scenario: Every word required
- **GIVEN** a note containing "fence" but not "posts"
- **WHEN** "fence posts" is searched
- **THEN** the note is not returned

### Requirement: Deleting moves items to the trash first
Deleting an item SHALL move it to the trash with the time it was deleted. Trashed items and their links SHALL be hidden from every query except listing the trash, and the user SHALL be able to restore them. Restoring SHALL bring back the item and its links.

#### Scenario: Undo a mis-tap
- **GIVEN** "Fencing ideas" is attached to "Fix fence"
- **WHEN** "Fencing ideas" is deleted and then restored from the trash
- **THEN** it is back in its notebook and attached to "Fix fence" again

#### Scenario: Trashed parent
- **GIVEN** "Fix fence" has subtask "Buy posts"
- **WHEN** "Fix fence" is deleted
- **THEN** "Buy posts" is listed as a top-level task until "Fix fence" is restored or permanently deleted

### Requirement: Trash is emptied after 30 days
Items SHALL be permanently deleted 30 days after being trashed, or earlier when the user empties the trash or deletes an item from it. Permanent deletion SHALL follow the deletion rules of `pim-links` and leave a deletion marker.

#### Scenario: Thirty days later
- **GIVEN** a note trashed on 1 March
- **WHEN** the store is opened on 31 March or later
- **THEN** the note is permanently deleted and a deletion marker is kept

### Requirement: Whole-store backup and restore on the device
The device SHALL write a backup of the whole store to a single dated file in `/CrossPDA/backups/` on request and automatically once a week, keeping the newest four. Backups written before a firmware install SHALL be counted separately: the newest two are kept, and they SHALL NOT push out other backups or count as the weekly one. It SHALL restore from a chosen backup file after confirmation, keeping a backup of the current store first.

#### Scenario: Weekly backup
- **GIVEN** the last backup is 8 days old
- **WHEN** the device next opens the store
- **THEN** a new backup file is written and only the newest four regular backups are kept

#### Scenario: Update backups
- **GIVEN** four regular backups and two written before installs
- **WHEN** another install writes a backup
- **THEN** the oldest install backup is deleted and all four regular ones are kept

#### Scenario: Restore
- **WHEN** the user restores last week's backup and confirms
- **THEN** the current store is first saved as a backup, and the store then matches last week's file

### Requirement: Items can be listed by time within a range
The store SHALL list items whose created, changed or completed time falls within a given range, newest or oldest first, without reading every item, so a timeline page can be built on demand.

#### Scenario: Yesterday's activity
- **GIVEN** 1,000 items, of which 3 were changed yesterday and 1 task completed yesterday
- **WHEN** items changed or completed yesterday are requested
- **THEN** exactly those 4 are returned, in time order
