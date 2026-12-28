# Spec Delta

## Purpose

A task may also be an event, as one item, but never a note or a contact.
Old note-and-task and task-and-contact items are split once into a note
(or contact) and a linked task. Changes the core-data-model rule that items
carry any combination of the roles.

## MODIFIED Requirements

### Requirement: Items carry any combination of four roles
An item SHALL carry zero or more of the roles note, event and contact, in any combination. The task role SHALL be alone or with the event role only, and SHALL NOT be combined with note or contact. Adding or removing a role SHALL change that item in place and SHALL NOT create, copy or delete any other item, except for the one-time split of an old mixed item.

#### Scenario: Scheduling a task keeps it one item
- **GIVEN** a task "Fix fence"
- **WHEN** the event role is added with start Saturday 10:00
- **THEN** the item appears in both the task and event sets and is still one item

#### Scenario: Removing a role keeps the item
- **GIVEN** an item with the task and event roles
- **WHEN** the event role is removed
- **THEN** the item still exists with the task role and its body unchanged

## ADDED Requirements

### Requirement: A task is never a note or a contact
The apps, imports and the hub SHALL refuse to save an item that has the task role together with the note or contact role. The check SHALL use only the item being saved. A received item with such a mix SHALL be stored as received and split at the next open.

#### Scenario: Adding the note role to a task is refused
- **GIVEN** task "Fix fence"
- **WHEN** an app tries to save it with the note role added
- **THEN** the save is refused and "Fix fence" is still a task only

### Requirement: Old mixed items are split
When a store opens and after every sync session, every item with the task role and the note or contact role SHALL be split. The item SHALL keep its ID, notebook, body and other fields, and lose the task and event roles and their fields. A linked task with an empty body and no notebook SHALL get the title, private, trashed, source and task fields, and the event role, event fields and repeat if the item had them.

#### Scenario: A note and task becomes two items
- **GIVEN** item "Fencing ideas" is a note in "02 LIFE" and a task due Saturday with priority 2, category Home and subtask "Ring the timber yard"
- **WHEN** new firmware opens the store
- **THEN** "Fencing ideas" is a note in "02 LIFE" with its body
- **AND** a task "Fencing ideas" due Saturday with priority 2, category Home, the subtask, no notebook and the note attached exists

#### Scenario: A note, task and event
- **GIVEN** item "Training" is a note, a task and an event every Monday at 18:00
- **WHEN** new firmware opens the store
- **THEN** "Training" is a plain note
- **AND** a task "Training" that is also an event every Monday at 18:00 exists, linked to the note

#### Scenario: A task and event is not split
- **GIVEN** item "Fix fence" is a task and an event on Saturday at 10:00
- **WHEN** new firmware opens the store
- **THEN** "Fix fence" is still one item with both roles

### Requirement: A split moves the task's links
When a mixed item is split, its subtask links, and its occurrence links if the task takes the event role, SHALL move to the task with the same link IDs. Its category and projects SHALL be on both the item and the task. Its other links and its files SHALL stay on the item.

#### Scenario: Subtasks follow the task
- **GIVEN** mixed item "Fix fence" is a note and a task with subtask "Buy posts" and category "Home"
- **WHEN** it is split
- **THEN** "Buy posts" is a subtask of the task "Fix fence", and both the note and the task have the category "Home"

### Requirement: The split is safe to cut off and to repeat
The split SHALL write the task and its links with IDs worked out from the split item's ID, and save the split item last, so a split cut off by a power cut completes at the next open without a second task. A live item at the task's ID SHALL get the split item's current task and event fields; a deletion marker there SHALL give the task a new ID. A run with nothing to do SHALL write nothing. Hidden private and trashed items SHALL be included.

#### Scenario: Power lost during the split
- **GIVEN** the new task was written but the note was not yet saved without the task role
- **WHEN** the store opens again
- **THEN** the split completes and there is one task "Fencing ideas"

#### Scenario: Mixed again by old firmware
- **GIVEN** "Fencing ideas" was split, and old firmware later gave the note the task role again with due date Friday
- **WHEN** new firmware opens the store
- **THEN** the existing task "Fencing ideas" is due Friday, the note is a plain note, and there is still one task
