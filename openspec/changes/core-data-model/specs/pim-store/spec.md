# Spec Delta

## Purpose

Defines how PIM data is kept on the device's SD card: where it lives, how it
survives power loss, and the identity, version and deletion information every
record carries so that later sync between copies needs no format change.

## ADDED Requirements

### Requirement: Store lives in its own folder on the SD card
The store SHALL keep all of its files in the `/CrossPalm/` folder at the root of the SD card. It SHALL NOT keep data under `/.crosspoint/`, which CrossPoint treats as a disposable cache.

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
- **THEN** all other records load, damage is reported, and a copy of the original file is kept in `/CrossPalm/`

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
- **GIVEN** a record written by a newer CrossPalm version with an extra field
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
The store SHALL find items in which every word of the search appears somewhere in the title or body, in any order, ignoring case for ASCII letters, across all roles. Each result SHALL say whether the title matched, and title matches SHALL be listed before body-only matches.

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
