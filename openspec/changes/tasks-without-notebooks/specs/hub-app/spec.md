# Spec Delta

## Purpose

Takes notebooks out of the hub's task screens.

## ADDED Requirements

### Requirement: The Tasks screen has no notebooks
The hub's Tasks screen SHALL NOT have a notebook column or a notebook filter. It SHALL filter by category, by what is shown (Open, All, Completed) and by due dates, and sort as today.

#### Scenario: Opening Tasks
- **WHEN** Tasks is chosen in the icon bar
- **THEN** the table lists tasks from every former notebook, with the category filter in the filter row and no notebook column

### Requirement: The Task dialog has no Notebook row
The Task dialog's Organise group SHALL hold Category and tags, and Private, and SHALL NOT have a Notebook row; the Event dialog SHALL NOT show one for a task that is also an event. New tasks made anywhere in the hub SHALL have no notebook, and the details pane SHALL NOT name a notebook for a task.

#### Scenario: A new task
- **WHEN** New task is chosen, "Book car service" typed and Save clicked
- **THEN** "Book car service" is a task with no notebook

### Requirement: The Notes screen shows a split item's task
After a split, the note's info strip SHALL show the task as a link chip, and opening it SHALL open the Task dialog.

#### Scenario: Following the chip
- **GIVEN** note "Fencing ideas" was split from a task
- **WHEN** its "Fencing ideas" task chip is clicked
- **THEN** the Task dialog opens for the task

### Requirement: The Task dialog can give a task a time
The Task dialog SHALL have a Time row (start, end, all day). Setting it SHALL make the task also an event, as one item; clearing it SHALL take the event role away.

#### Scenario: A task with a time
- **GIVEN** task "Fix fence" is open in the Task dialog
- **WHEN** a time of 10:00 to 12:00 on 12 December is set and Save is clicked
- **THEN** "Fix fence" is one item, a task and an event, and the Calendar shows it at 10:00
