# Spec Delta

## Purpose

Keeps tasks, and tasks that are also events, in the Agenda when it is
limited to some notebooks, since they are in no notebook.

## ADDED Requirements

### Requirement: The Agenda's notebooks don't hide tasks
The Agenda's notebook setting SHALL limit only items that are in a notebook. Tasks, including tasks that are also events, SHALL be shown whatever it holds, limited only by the Agenda's task categories.

#### Scenario: Agenda limited to Work
- **GIVEN** the Agenda shows only the notebook "Work", and task "Pay council tax" is due today
- **WHEN** today's Agenda is shown
- **THEN** "Pay council tax" is listed

#### Scenario: A task with a time
- **GIVEN** the Agenda shows only the notebook "Work", and task "Fix fence" has an event time today at 10:00
- **WHEN** today's Agenda is shown
- **THEN** "Fix fence" is shown at 10:00
