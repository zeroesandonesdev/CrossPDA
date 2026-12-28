# Spec Delta

## Purpose

Imports Joplin to-dos as tasks, not as notes that are also tasks, and with
no category.

## ADDED Requirements

### Requirement: Joplin to-dos import as tasks
The Joplin Markdown import SHALL make each to-do a task with its title, body, due date and completion, in no notebook and with no category; a to-do due at a time other than local 00:00 SHALL also be an event at that time, while one due on a date only or at local 00:00 SHALL be a plain task, and each other note a note in the notebook of its folder with its tags as categories. A re-import SHALL update a to-do's task and a note's note, matching the role as well as the source.

#### Scenario: A to-do in a folder
- **GIVEN** the Joplin export has to-do "Renew passport" in folder "02 LIFE" with the tag "Admin"
- **WHEN** it is imported
- **THEN** "Renew passport" is a task with no notebook and no category, and no note is made for it

#### Scenario: Re-importing after a split
- **GIVEN** an earlier import made "Renew passport" a note and a task, which has since been split
- **WHEN** the same file is imported again with a new due date
- **THEN** the task gets the new due date and the note keeps its note role

#### Scenario: A to-do due at a time
- **GIVEN** the Joplin export has to-do "Call the vet" due 14 December at 09:00
- **WHEN** it is imported
- **THEN** "Call the vet" is one item, a task due 14 December and an event at 09:00 on 14 December, in no notebook

#### Scenario: A to-do due on a date only
- **GIVEN** the Joplin export has to-do "Renew passport" due 31 January with no time
- **WHEN** it is imported
- **THEN** "Renew passport" is a task due 31 January and not an event
