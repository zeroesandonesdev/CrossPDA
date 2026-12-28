# Spec Delta

## Purpose

Takes tasks out of notebooks, including tasks that are also events.
Replaces the core-data-model rule that every item is in exactly one
notebook, and widens pim-projects' rule for projects and files.

## REMOVED Requirements

### Requirement: Every item is in exactly one notebook
**Reason**: Tasks, projects and files are in no notebook.
**Migration**: Replaced by "Only notes, contacts and plain events are in a notebook"; existing tasks are cleared by "Existing tasks lose their notebook once".

## MODIFIED Requirements

### Requirement: A default notebook receives new items
The store SHALL have a configurable default notebook. An item that is in a notebook by its roles and is created without one SHALL be placed in the default notebook; any other item SHALL be in no notebook. On a new store, a notebook named "Inbox" SHALL be created and set as the default.

#### Scenario: New store
- **WHEN** a store is created for the first time
- **THEN** it contains a notebook "Inbox" which is the default notebook

#### Scenario: Quick capture without a notebook
- **GIVEN** the default notebook is "01 INBOX"
- **WHEN** a note is created without a notebook
- **THEN** it is in "01 INBOX"

#### Scenario: A new task
- **GIVEN** the default notebook is "01 INBOX"
- **WHEN** a task is created
- **THEN** it is in no notebook

### Requirement: A notebook query includes all notebooks below it
Asking for the items in a notebook SHALL return the items in that notebook and in all notebooks below it, unless the caller asks for that notebook only. The result SHALL be filterable by role. Items in no notebook SHALL never be returned.

#### Scenario: Parent includes children
- **GIVEN** a note in "Technology" and an event in "Technology / Computers / Server"
- **WHEN** items in "Technology" are requested
- **THEN** both are returned

#### Scenario: Role filter within a subtree
- **GIVEN** the same items
- **WHEN** events in "Technology" are requested
- **THEN** only the event is returned

## ADDED Requirements

### Requirement: Only notes, contacts and plain events are in a notebook
An item SHALL be in exactly one notebook if it has no project or file role and has the note or contact role, or the event role without the task role. Every other item SHALL be in no notebook. Moving an item SHALL NOT change its roles, body or links. A writer SHALL write the notebook of an item in no notebook as the all-zero ID, and readers SHALL ignore it. Items in no notebook SHALL NOT be listed or counted in any notebook, nor stop one from being deleted.

#### Scenario: A task blocks no notebook
- **GIVEN** notebook "Old jobs" holds only task "Paint shed", saved by older software with that notebook
- **WHEN** "Old jobs" is deleted
- **THEN** it is deleted and "Paint shed" is still in Tasks

#### Scenario: A task with a time
- **GIVEN** task "Fix fence" is given an event time on Saturday at 10:00
- **THEN** it is in no notebook, and the Calendar shows it on Saturday

#### Scenario: A plain event
- **WHEN** event "Dentist" is made in "02 LIFE"
- **THEN** it is in "02 LIFE"

### Requirement: Existing tasks lose their notebook once
When a store opens and after every sync session, every item with the task, project or file role that is in no notebook by its roles, and whose notebook field is not the all-zero ID, SHALL get the all-zero ID. Only the notebook field and its stamp SHALL change; the changed time and every other field SHALL stay. Items with no roles or only unknown roles SHALL be left alone. Running it again SHALL write nothing.

#### Scenario: First open after updating
- **GIVEN** 300 tasks, each in some notebook
- **WHEN** new firmware opens the store
- **THEN** each task is written once with no notebook and its changed time as before, and opening the store again writes none

### Requirement: Inbox adoption skips items in no notebook
When the hub adopts items into its default notebook after a device's first sync, it SHALL skip every item that is in no notebook by its roles, such as tasks, projects and files.

#### Scenario: A device's tasks at first sync
- **GIVEN** a device whose default notebook differs from the hub's, with task "Pay council tax" and note "Shopping list" in its default notebook
- **WHEN** the device first syncs with the hub
- **THEN** the note moves to the hub's default notebook, and the task stays in no notebook
