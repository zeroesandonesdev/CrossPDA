# Spec Delta

## Purpose

Defines two-way sync between CrossPalm and the user's Joplin notes and to-dos
through Joplin desktop, including how CrossPalm features that Joplin lacks are
kept intact.

## ADDED Requirements

### Requirement: Sync goes through Joplin desktop only
The plugin SHALL read and write Joplin data only through Joplin desktop's local Data API with the user's API token. It SHALL NOT contact Joplin Server or handle Joplin's encryption keys or master password.

#### Scenario: Encrypted Joplin
- **GIVEN** the user's Joplin uses end-to-end encryption with a self-hosted Joplin Server
- **WHEN** the plugin syncs
- **THEN** it only talks to Joplin desktop on the same computer, and Joplin syncs the changes to the server itself

#### Scenario: Joplin not running
- **WHEN** the plugin runs while Joplin desktop is closed
- **THEN** it reports that Joplin is not reachable and changes nothing

### Requirement: Notes and to-dos are synced; contacts and events are not
Items with the note or task role SHALL sync as Joplin notes or to-dos. Items with only the event or contact role SHALL NOT be sent to Joplin. For an item that is also an event, its note and task parts SHALL sync and its event fields SHALL stay in CrossPalm.

#### Scenario: Contact
- **WHEN** a contact is created in CrossPalm and the plugin runs
- **THEN** nothing is created in Joplin

#### Scenario: Scheduled task
- **GIVEN** "Fix fence" is a task and an event
- **WHEN** the plugin runs
- **THEN** Joplin has a to-do "Fix fence" with its text and due date, and no calendar information

### Requirement: The user chooses which notebooks sync
The user SHALL choose which notebooks sync with Joplin; all notebooks SHALL be chosen by default. Items in notebooks not chosen SHALL NOT be sent, and Joplin notes in notebooks not chosen SHALL NOT be imported.

#### Scenario: Excluded notebook
- **GIVEN** "Finances" is not chosen
- **WHEN** the plugin runs
- **THEN** no note in "Finances" is sent to or taken from Joplin

### Requirement: Private items never go to Joplin
Items with the private flag SHALL NOT be sent to Joplin. Making a synced item private SHALL leave the Joplin copy alone and stop syncing it, after warning the user that the Joplin copy remains.

#### Scenario: Marking private
- **GIVEN** a note already synced to Joplin
- **WHEN** it is marked private in CrossPalm
- **THEN** the user is warned that Joplin still has a copy, and later changes are not sent

### Requirement: Field mapping
Title, body, created and changed times, notebook, sort position, tags, to-do status, due date and completion SHALL map to Joplin's matching fields. A note's source SHALL map to Joplin's author and source URL. CrossPalm-only fields, such as priority, SHALL be kept in CrossPalm and SHALL NOT be lost when Joplin changes the item.

#### Scenario: Priority survives a Joplin edit
- **GIVEN** a task with priority 2 synced to Joplin
- **WHEN** its text is edited in Joplin and the plugin runs
- **THEN** the CrossPalm task has the new text and still has priority 2

### Requirement: Notebooks and tags mirror Joplin
The plugin SHALL keep the chosen part of CrossPalm's notebook tree and Joplin's notebook tree the same, including creating, renaming, moving and deleting notebooks on either side. Tags SHALL mirror the same way.

#### Scenario: Notebook renamed in Joplin
- **WHEN** "Kids" is renamed to "Family" in Joplin and the plugin runs
- **THEN** the CrossPalm notebook is renamed "Family" and its items stay in it

### Requirement: First sync imports the existing library
The first sync SHALL import every note and to-do in the chosen Joplin notebooks, with their notebooks and tags, without creating duplicates when run again.

#### Scenario: Owner's library
- **GIVEN** Joplin holds 360 notes in 112 notebooks
- **WHEN** the plugin first runs with all notebooks chosen
- **THEN** CrossPalm holds 360 notes in the same 112-notebook tree, and running it again changes nothing

### Requirement: Attachments stay in Joplin
Attachments SHALL NOT be copied into CrossPalm. Attachment links in bodies SHALL be kept unchanged in both directions.

#### Scenario: Image edited around
- **GIVEN** a Joplin note with an embedded image
- **WHEN** the note is edited on the device and synced back
- **THEN** the image is still shown in Joplin

### Requirement: Repeating tasks appear as their next occurrence
A repeating task SHALL appear in Joplin as one to-do due on its next occurrence. Completing it in Joplin SHALL complete that occurrence in CrossPalm, after which the Joplin to-do SHALL be reopened with the following due date.

#### Scenario: Bins completed in Joplin
- **GIVEN** "Bins" every Tuesday shows in Joplin due Tuesday 5 January
- **WHEN** it is ticked in Joplin and the plugin runs
- **THEN** CrossPalm records the 5 January occurrence as done, and Joplin shows "Bins" open and due 12 January

### Requirement: Subtasks appear as separate to-dos
Each subtask SHALL appear in Joplin as its own to-do with a "Part of: <parent title>" line visible in Joplin. That line SHALL NOT be added to the CrossPalm body, and editing it in Joplin SHALL NOT change the parent link.

#### Scenario: Subtask in Joplin
- **GIVEN** "Buy posts" is a subtask of "Fix fence"
- **WHEN** the plugin runs
- **THEN** Joplin shows a to-do "Buy posts" containing "Part of: Fix fence", and the CrossPalm body of "Buy posts" has no such line

### Requirement: CrossPalm links are kept
Links between items SHALL be kept in CrossPalm whatever happens to the items' text in Joplin. Deleting a note in Joplin SHALL delete it in CrossPalm and remove its links, but SHALL NOT delete linked items.

#### Scenario: Deleted in Joplin
- **GIVEN** "Fencing ideas" is attached to "Fix fence"
- **WHEN** "Fencing ideas" is deleted in Joplin and the plugin runs
- **THEN** it is deleted in CrossPalm, and "Fix fence" remains with no attachment

### Requirement: Conflicts keep both versions
If a note's text changed in both CrossPalm and Joplin since the last run, the plugin SHALL keep both: one as the synced note, the other as a conflict note in CrossPalm's "Conflicts" notebook, linked to it.

#### Scenario: Edited in both
- **WHEN** a note is edited in Joplin and on the device before the plugin runs
- **THEN** neither edit is lost, and the run reports one conflict
