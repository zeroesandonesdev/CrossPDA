# Spec Delta

## Purpose

Maps Joplin to-dos to CrossPDA tasks, which are in no notebook, for the
joplin-plugin plan (not built).

## ADDED Requirements

### Requirement: To-dos map to tasks in no notebook
A Joplin to-do SHALL map to a CrossPDA task in no notebook; the plugin SHALL remember its Joplin notebook. A task made in CrossPDA SHALL go to Joplin in one notebook chosen in the plugin's settings, by default "CrossPDA tasks". Moving a to-do between Joplin notebooks SHALL NOT change the CrossPDA task. A to-do SHALL arrive with no category; its Joplin tags SHALL be kept by the plugin and SHALL NOT become a category.

#### Scenario: A to-do from a Joplin notebook
- **GIVEN** Joplin has to-do "Renew passport" in notebook "02 LIFE"
- **WHEN** the plugin syncs
- **THEN** CrossPDA has task "Renew passport" with no notebook, and Joplin's to-do stays in "02 LIFE"

#### Scenario: A tagged to-do
- **GIVEN** Joplin to-do "Book pitch" has the tags "Football" and "Club"
- **WHEN** the plugin syncs
- **THEN** CrossPDA has task "Book pitch" with no category, and the plugin still knows its two tags

#### Scenario: A task made on the device
- **GIVEN** task "Buy posts" was made on the device
- **WHEN** the plugin syncs
- **THEN** Joplin has to-do "Buy posts" in the notebook "CrossPDA tasks"

### Requirement: Timed to-dos are tasks and events
A to-do due at a time other than local 00:00 SHALL map to one CrossPDA item that is a task and an event at that time; a to-do due at local 00:00 SHALL map to a plain task due that day. A task that is also an event SHALL go to Joplin as a to-do due at the event's start, and a plain task as a to-do due at local 00:00 on its due date.

#### Scenario: A to-do due at a time
- **GIVEN** Joplin to-do "Call the vet" is due 14 December at 09:00
- **WHEN** the plugin syncs
- **THEN** CrossPDA has one item "Call the vet", a task and an event at 09:00 on 14 December

#### Scenario: A to-do due on a date only
- **GIVEN** Joplin to-do "Renew passport" is due 31 January at 00:00
- **WHEN** the plugin syncs
- **THEN** CrossPDA has task "Renew passport" due 31 January, which is not an event

#### Scenario: A task with a time goes to Joplin
- **GIVEN** task "Fix fence" has an event time of 10:00 on 12 December
- **WHEN** the plugin syncs
- **THEN** Joplin has to-do "Fix fence" due 12 December at 10:00
