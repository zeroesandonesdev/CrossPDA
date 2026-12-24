# Spec Delta

## Purpose

Defines how two copies of a CrossPDA store (the X4 Pro, the desktop app, and
later the Android app) exchange changes, so that every copy ends up with the
same items, notebooks, tags and links without losing anyone's edits.

## ADDED Requirements

### Requirement: Copies sync only after pairing
Two copies SHALL sync only after the user has paired them once, by confirming a short code shown on both. A copy SHALL refuse sync from any copy it is not paired with, and the user SHALL be able to remove a pairing.

#### Scenario: First pairing
- **WHEN** the user starts pairing on the desktop and on the device, and both show the same 6-digit code
- **THEN** after the code is confirmed on both, the two copies are paired

#### Scenario: Unpaired desktop
- **WHEN** the device starts a sync and the computer that answers is not a desktop it is paired with
- **THEN** the device refuses the connection and sends no data

#### Scenario: Unpaired device
- **WHEN** a device the desktop is not paired with tries to sync with it
- **THEN** the desktop refuses and no data is sent

### Requirement: Sync traffic is private
Sync traffic SHALL be encrypted and authenticated using the pairing, so that others on the same network can neither read nor change it.

#### Scenario: Shared Wi-Fi
- **GIVEN** the device and desktop sync over a shared Wi-Fi network
- **WHEN** another computer on that network captures the traffic
- **THEN** it cannot read any titles, bodies or other record contents

### Requirement: The user starts a sync
On the device, a sync SHALL start when the user chooses Sync (from the Launcher or a mapped button), like HotSync. The device SHALL show progress and a result: records sent, records received, and any conflicts.

#### Scenario: HotSync-style sync
- **GIVEN** the device and desktop are paired and on the same network
- **WHEN** Sync is chosen on the device
- **THEN** both copies exchange changes and the device shows how many records were sent and received

### Requirement: No edits while a sync runs
While a sync runs, the device SHALL show the Sync screen and allow no other screen or edit until the sync ends or the user cancels it; a cancelled sync SHALL stop after the current batch, keeping only complete records. The desktop SHALL run one sync at a time and SHALL keep edits made during a sync and save them when it ends (owner, 2026-12-24).

#### Scenario: Cancel
- **GIVEN** a sync is running on the device
- **WHEN** the user cancels it
- **THEN** the device returns to the screen it came from after the current batch, and the next sync completes the exchange

### Requirement: Only changes since the last sync are exchanged
Each copy SHALL keep one record of how far it holds each origin's changes (its knowledge vector), exchanged at the start of every session, plus per paired copy that copy's last reported position, and SHALL send only records the other copy doesn't yet hold, including deletion markers and links.

#### Scenario: One edit
- **GIVEN** the two copies were in sync and one note was edited on the device
- **WHEN** they sync
- **THEN** only that note's record is sent

### Requirement: Changes on one side are copied to the other
A record changed on only one side since the last sync SHALL be copied to the other side unchanged, keeping its ID, origin and version.

#### Scenario: New task on the desktop
- **WHEN** a task created on the desktop is synced
- **THEN** the device has a task with the same ID, title, fields and links

### Requirement: Conflicting short fields: the newest version wins
When the same record was changed on both sides, every field other than the body SHALL take the value from the newer version, field by field where both changes can be told apart. One exception: when the merged record no longer has a role, every field of that role SHALL be removed, even one the other side changed later (the record format's role rule).

#### Scenario: Different fields
- **GIVEN** a task's priority was changed on the device and its due date on the desktop
- **WHEN** they sync
- **THEN** both copies have the device's priority and the desktop's due date

### Requirement: Conflicting note text: both versions are kept
When an item's body was changed on both sides, one version SHALL stay on the item and the other SHALL be saved as a new note in a "Conflicts" notebook, linked to the item. Nothing typed SHALL be lost.

#### Scenario: Same note edited twice
- **GIVEN** "Fencing ideas" was edited on the device and on the desktop
- **WHEN** they sync
- **THEN** the item keeps one text, a linked note in "Conflicts" holds the other, and the sync result reports 1 conflict

### Requirement: Deletion wins over an unchanged record
A deletion on one side SHALL delete the record on the other side, unless the other side changed it after the deletion. In that case the record SHALL be kept and the user told, and the links and changed occurrences that the same deletion removed SHALL come back with it; links a user removed on purpose SHALL stay removed.

#### Scenario: Deleted on device, untouched on desktop
- **WHEN** a note deleted on the device is synced
- **THEN** it is deleted on the desktop

#### Scenario: Deleted on one side, edited on the other
- **GIVEN** a note deleted on the device and edited later on the desktop
- **WHEN** they sync
- **THEN** the note is kept on both and the sync result says it was restored

#### Scenario: Kept item brings back its links
- **GIVEN** a task with two attached notes deleted on the device after one attachment was removed on purpose, and the task edited later on the desktop
- **WHEN** they sync
- **THEN** the task is kept on both with the attachment the deletion removed, and the one removed on purpose stays removed

### Requirement: Deletion markers are removed once every copy has them
A deletion marker SHALL be removed only after every copy paired with this one has synced past it.

#### Scenario: Two paired copies
- **GIVEN** the device is paired with the desktop and an Android app, and a note was deleted
- **WHEN** only the desktop has synced since
- **THEN** the device keeps the deletion marker until the Android app has also synced

### Requirement: Private items sync between CrossPDA copies
Private items SHALL sync between paired CrossPDA copies with their private flag, and SHALL be hidden behind the PIN on every copy.

#### Scenario: Private contact
- **WHEN** a private contact created on the device is synced
- **THEN** the desktop has it, marked private

#### Scenario: Conflict note of a private item
- **GIVEN** a private note's text edited on both copies
- **WHEN** they sync
- **THEN** the conflict note is private too

### Requirement: Interrupted sync is safe
If a sync is interrupted, each copy SHALL keep only complete records, and the next sync SHALL resume without duplicating or losing records.

#### Scenario: Wi-Fi drops mid-sync
- **WHEN** Wi-Fi is lost halfway through a sync and Sync is chosen again later
- **THEN** both copies end with the same records and no duplicates

### Requirement: Every implementation passes the shared fixtures
Every CrossPDA implementation that reads, writes or syncs a store SHALL pass the shared fixtures of example stores, syncs and expected results.

#### Scenario: New implementation
- **WHEN** the desktop app's store code is tested
- **THEN** it loads and produces the expected results for every shared fixture
