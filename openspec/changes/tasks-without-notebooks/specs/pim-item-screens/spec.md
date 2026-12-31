# Spec Delta

## Purpose

Updates the device's task screens for tasks with no notebook: the Tasks
list filtered by category in its title bar only and listing tasks with no
notebook, task Details with Event time and without Move, and new tasks with
no notebook.

## MODIFIED Requirements

### Requirement: Details menu for settings and links
A Details action SHALL open a menu of the item's settings, saving each choice at once. Notes SHALL offer Move, Category, Link, Private and Copy; tasks Title, Due date, Event time, Remove event time (only when the task has a time), Priority, Repeat, Category, Link, Private and Copy, without Move; events Title, Event time, Repeat, Location, Category, Move (except for a task and event, which has no notebook), Link, Private and Copy; contacts their fields, Move, Category, Link, Private and Copy (design D40, owner 2026-12-15), without "Also a".

#### Scenario: Moving a note to a new notebook
- **GIVEN** note "Fencing ideas" is open
- **WHEN** Details, Move, New notebook is chosen and "Garden" is typed
- **THEN** a notebook "Garden" exists and the note is in it, not in its old notebook

#### Scenario: New notebook with a name already used
- **GIVEN** a notebook "Garden" exists and note "Seeds" is open
- **WHEN** Details, Move, New notebook is chosen and "garden" is typed
- **THEN** "Seeds" is in the existing Garden and no second Garden is made

#### Scenario: Moving a contact to another notebook
- **GIVEN** contact "Bob Smith" is in "Personal" and a notebook "Work" exists
- **WHEN** Details, Move, Move to notebook is chosen and Work is picked
- **THEN** Bob Smith is in Work

#### Scenario: Category on a note
- **GIVEN** note "Fencing ideas" is open
- **WHEN** Details, Category, Existing category is chosen and House is tapped
- **THEN** the note has the category House and is listed when Notes is filtered to House

#### Scenario: Due a week today
- **GIVEN** today is Monday 14 December and task "Bins" is open
- **WHEN** Details, Due date, Week today is chosen
- **THEN** "Bins" is due Monday 21 December

#### Scenario: Repeating on chosen days
- **GIVEN** task "Training" is open
- **WHEN** Details, Repeat, Every X day is chosen and Monday and Thursday are ticked
- **THEN** "Training" repeats every Monday and Thursday

#### Scenario: Task Details has no Move
- **GIVEN** task "Bins" is open
- **WHEN** Details is chosen
- **THEN** it offers Title, Due date, Event time, Priority, Repeat, Category, Link, Private and Copy, and no Move (Remove event time is added once the task has a time)

#### Scenario: Copying a whole note
- **WHEN** Copy is chosen in a note's Details
- **THEN** the note's title and body are on the clipboard

#### Scenario: Contact phone
- **GIVEN** contact "Sam" is open
- **WHEN** Details, Phones, Work is chosen and a number is typed
- **THEN** Sam's view shows "Work:" with that number

## ADDED Requirements

### Requirement: The title-bar category filter is the task filter
The Tasks list SHALL list tasks whether or not they are in a notebook. It SHALL be filtered by category only through the category filter in its title bar (All, None or one category), together with Show...'s status, due dates and sort. Show... SHALL NOT offer a category, and tasks SHALL NOT be filtered by notebook.

#### Scenario: Tasks in no notebook are listed
- **GIVEN** task "Pay council tax" is in no notebook and task "Paint shed" still names an old notebook
- **WHEN** Tasks is opened with the filter on All
- **THEN** both tasks are listed

#### Scenario: Filtering tasks by category
- **WHEN** "Football" is chosen in the Tasks title bar's category filter
- **THEN** the list shows only tasks with the category "Football", from every former notebook

#### Scenario: Show... has no category
- **WHEN** Show... is opened in Tasks
- **THEN** it offers what is shown, the due dates and the sort (and the project once `pim-projects` adds it), and no category

### Requirement: New tasks have no notebook
New tasks, from Tasks, from a task, from a record's New, from the Calendar, from Share and from imports, SHALL be made with no notebook. A task's view SHALL NOT show a notebook.

#### Scenario: A new subtask
- **GIVEN** task "Fix fence" is open
- **WHEN** New is tapped and "Buy posts" is typed
- **THEN** "Buy posts" is a subtask of "Fix fence" with no notebook

#### Scenario: A new task from a note
- **GIVEN** note "Fencing ideas" in "02 LIFE" is open
- **WHEN** New, New task is chosen and "Buy wire" is typed
- **THEN** "Buy wire" is a task with no notebook, linked to the note

### Requirement: A split item shows its other half
After a split, the note's view SHALL list the task among its linked items, and the task's view SHALL list the note, each opening with one tap.

#### Scenario: From the note to the task
- **GIVEN** "Fencing ideas" was a note and a task and has been split
- **WHEN** the note is opened and "Task: Fencing ideas" is tapped
- **THEN** the task "Fencing ideas" opens with its due date and priority

### Requirement: A task can be given a time
A task's Details SHALL offer Event time, which sets a start and end (or all day) on the task's due date and makes the task also an event, and, once it has a time, Remove event time, which asks first and then takes the event role away. The item SHALL stay one task, in no notebook, shown at its time in the task view, the Calendar and the Agenda.

#### Scenario: Giving a task a time
- **GIVEN** task "Fix fence" is due Saturday 12 December
- **WHEN** Details, Event time, Start is chosen and 10:00 is set, then Details, Event time, End is chosen and 12:00 is set
- **THEN** the task view shows 10:00 to 12:00 on 12 December, and the Calendar shows "Fix fence" on 12 December at 10:00 with its tick box

#### Scenario: Removing the time
- **GIVEN** task "Fix fence" has an event time
- **WHEN** Details, Remove event time is chosen and confirmed
- **THEN** "Fix fence" is a task only, due 12 December, and is not on the Calendar's events

### Requirement: A timed task's dates follow its start
On a task with a time, Repeat SHALL count from the event start. Removing the time SHALL keep the start's date as the due date when the task repeats or has no due date.

#### Scenario: A repeating task keeps its dates when the time goes
- **GIVEN** task "Bins" repeats weekly from its event start on Wednesday 6 January at 18:00, and its due date is Monday 4 January
- **WHEN** Details, Remove event time is chosen and confirmed
- **THEN** "Bins" is due Wednesday 6 January and still repeats every Wednesday
