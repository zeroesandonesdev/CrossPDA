# Spec Delta

## Purpose

Defines links between items: shared attachments, subtasks, and changed
occurrences of repeating events. Links let one note serve several tasks, events
and contacts without copies, and are visible from both ends.

## ADDED Requirements

### Requirement: Links connect two items and are visible from both ends
A link SHALL connect two different items and have a type. Asking for an item's links SHALL return links where the item is at either end, with the type and which end the item is on.

#### Scenario: Attached note seen from both sides
- **GIVEN** note "Fencing ideas" is attached to task "Fix fence"
- **WHEN** the links of "Fencing ideas" are requested
- **THEN** the result includes "Fix fence" as an item it is attached to

#### Scenario: An item cannot link to itself
- **WHEN** a link from an item to the same item is created
- **THEN** creation fails

### Requirement: Attachments are shared, not copied
An "attached" link SHALL refer to the existing item. Editing an attached item SHALL change it everywhere it is attached. One item MAY be attached to any number of items, and the same pair SHALL NOT have two "attached" links.

#### Scenario: One note, two tasks
- **GIVEN** "Fencing ideas" is attached to "Fix fence" and "Order posts"
- **WHEN** the body of "Fencing ideas" is edited
- **THEN** both tasks show the edited body

#### Scenario: Attaching twice
- **GIVEN** "Fencing ideas" is attached to "Fix fence"
- **WHEN** it is attached to "Fix fence" again
- **THEN** there is still exactly one link between them

### Requirement: Attachments follow an item through role changes
Links SHALL belong to items, not roles. Adding or removing a role SHALL NOT add or remove links.

#### Scenario: Scheduled task keeps its note
- **GIVEN** "Fix fence" (task) has "Fencing ideas" attached
- **WHEN** the event role is added to "Fix fence"
- **THEN** the calendar entry for "Fix fence" has "Fencing ideas" attached

### Requirement: Subtasks are ordered items linked to a parent
A "subtask of" link SHALL make one task item a subtask of another. A task SHALL have at most one parent, the links SHALL NOT form a cycle, and a parent's subtasks SHALL have a sort position. Subtasks MAY be nested.

#### Scenario: Ordered steps
- **WHEN** "Measure gap", "Buy posts" and "Ask Bob" are added as subtasks of "Fix fence" in that order
- **THEN** listing the subtasks of "Fix fence" returns them in that order

#### Scenario: Cycle rejected
- **GIVEN** "Buy posts" is a subtask of "Fix fence"
- **WHEN** "Fix fence" is made a subtask of "Buy posts"
- **THEN** the change fails

### Requirement: Parent progress counts subtasks
The store SHALL report, for any task, how many direct subtasks it has and how many are done. Completing all subtasks SHALL NOT automatically complete the parent.

#### Scenario: Progress
- **GIVEN** "Fix fence" has three subtasks, one done
- **WHEN** its progress is requested
- **THEN** the result is 1 of 3 done, and "Fix fence" is not done

### Requirement: Deleting an item never deletes another item
Deleting an item SHALL delete every link at either end of it and SHALL NOT delete any other item. Subtasks of a deleted parent SHALL become top-level tasks. The one exception is changed occurrences of a repeating event, which are deleted with their series (see `pim-recurrence`).

#### Scenario: Deleting an attached note
- **GIVEN** "Fencing ideas" is attached to "Fix fence"
- **WHEN** "Fencing ideas" is deleted
- **THEN** "Fix fence" still exists and has no attachments

#### Scenario: Deleting a parent task
- **GIVEN** "Fix fence" has subtask "Buy posts"
- **WHEN** "Fix fence" is deleted
- **THEN** "Buy posts" still exists as a task with no parent
