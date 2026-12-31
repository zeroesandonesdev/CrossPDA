# Spec Delta

## Purpose

Defines attachments: files attached to notes. In this change their bytes are
kept only by the hub that added them; their records sync to every copy.

## ADDED Requirements

### Requirement: A file is attached to exactly one note
An attachment SHALL be an item with the file role (design D6), holding the original file name, the size in bytes, the SHA-256 hash, optionally its media type, and the name of the computer that added it. It SHALL be joined to exactly one note by an "attachment of" link. It SHALL be in no notebook and SHALL NOT be a project member by itself.

#### Scenario: Attaching a PDF
- **WHEN** "Quote - tiler.pdf" (1.2 MB) is attached in the hub to note "Tile sizes"
- **THEN** a file item titled "Quote - tiler", 1.2 MB, with the PDF's hash, is attached to "Tile sizes"

### Requirement: A file reaches a project only through its note
A project SHALL relate to a file only through a member note that has the file attached. Removing the note from the project SHALL remove the file from what the project shows.

#### Scenario: Through the note
- **GIVEN** note "Tile sizes" has "Quote - tiler" attached and is in project "Bathroom renovation"
- **WHEN** the note is removed from the project
- **THEN** the project no longer shows "Quote - tiler" anywhere

### Requirement: A file's bytes never change
The file name, size, hash, media type and "added on" fields of a file item SHALL NOT change after it is made. Replacing an attachment SHALL make a new file item on the same note and delete the old one.

#### Scenario: Replacing a quote
- **GIVEN** "Quote - tiler" is attached to note "Tile sizes"
- **WHEN** it is replaced with a newer PDF
- **THEN** the note has one attachment, the new file, and the old file item is deleted

### Requirement: A file follows its note
Moving a note to the trash SHALL keep its attachments and restoring it SHALL bring them back. Deleting a note for good SHALL delete its attachments. A file item whose note has been deleted SHALL be deleted by the hub's orphan sweep.

#### Scenario: Deleting a note on the device
- **GIVEN** note "Tile sizes" has one attachment
- **WHEN** the note is deleted for good on the device and the device syncs
- **THEN** the attachment's record is deleted on the hub too

### Requirement: The hub's file sweep follows the counting link
The hub's orphan sweep SHALL delete a file for a deleted note only when that note is the one the file's counting "attachment of" link names (the lowest live link ID), or the file has no live link. At the end of a direction it SHALL sweep a file with no live link, labelled with its deleted note, or with the file itself when no deleted note is named.

#### Scenario: The other note is deleted
- **GIVEN** a file has two "attachment of" links, and the counting one names note "Tile sizes"
- **WHEN** the other note is deleted
- **THEN** the file stays, attached to "Tile sizes"

### Requirement: A late link brings a swept file back
A link that arrives for a file the hub swept with its own label SHALL bring the file back while its note lives.

#### Scenario: A late link
- **GIVEN** a file reached the hub without its link, and the hub swept it at the end of the session
- **WHEN** its link to the live note "Tile sizes" arrives in a later session
- **THEN** the file is back, attached to "Tile sizes"

### Requirement: The hub keeps the bytes, with no size limit
The hub SHALL keep each attachment's bytes in its store folder's `files/` folder, named by the item ID, the first 8 hex characters of the hash, and the lower-case extension. It SHALL never delete bytes for which its store has no readable record: such bytes SHALL be moved to `files/stray/`. It SHALL accept files of any size, showing progress while it copies and hashes them. Opening an attachment SHALL open a copy under the original file name with the computer's own program.

#### Scenario: A large file
- **WHEN** a 2 GB video is attached to a note in the hub
- **THEN** it is attached, with a progress line while it is copied

### Requirement: A copy without the bytes says so
A hub that holds an attachment's record but not its bytes SHALL show the attachment dimmed with a "not on this computer" mark. Opening it SHALL say that the file isn't on this computer, name the computer that added it, and offer Locate file... and Remove. A located file SHALL be kept only if its SHA-256 matches.

#### Scenario: Second computer
- **GIVEN** "Quote - tiler" was attached on BEN-PC and has synced through the device to LAPTOP
- **WHEN** it is opened on LAPTOP
- **THEN** LAPTOP says "This file isn't on this computer. It was added on BEN-PC." and offers Locate file...

#### Scenario: Locating the wrong file
- **WHEN** Locate file... picks a file whose hash differs
- **THEN** it is not kept and the hub says it is a different file

### Requirement: The device names attachments but keeps no bytes
In this change the device SHALL NOT download or store attachment bytes, and SHALL NOT list file items in any list, search or link picker. A note's view SHALL list its attachments by name (the file item's title, which the hub can change; the original file name when the title is empty) and size, each marked "On the computer", and tapping one SHALL only say that it can be opened on the computer (design D7). A note body's `[name](:/id)` links SHALL still show as placeholders naming the file.

#### Scenario: A note with an attachment on the device
- **GIVEN** note "Tile sizes" has "Quote - tiler.pdf" attached in the hub, so its title is "Quote - tiler"
- **WHEN** the note is opened on the device after a sync
- **THEN** its view lists "Quote - tiler, 1.2 MB, On the computer", and no file item is listed anywhere else on the device

### Requirement: Backups keep no file bytes
Backups SHALL hold records only. A restored attachment whose bytes are missing SHALL show as "not on this computer".

#### Scenario: Restore on a new PC
- **GIVEN** the hub's store is restored from a backup on a PC without the old `files` folder
- **WHEN** a note with an attachment is opened
- **THEN** the attachment shows as not on this computer
