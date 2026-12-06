# Spec Delta

## Purpose

Defines the list and detail screens of Notes, Tasks, Calendar and Contacts: one
shared detail screen where roles are switched on and off and links are shown and
added, plus each app's list and the calendar's views and alarms.

## ADDED Requirements

### Requirement: One detail screen for every item
Opening any item from any app SHALL show the same detail screen: title, notebook, a tick box for each of the four roles, the fields of each role that is on, the body, and the item's links.

#### Scenario: Same item from two apps
- **GIVEN** "Fix fence" has the task and event roles
- **WHEN** it is opened from Tasks and then from Calendar
- **THEN** both show the same screen with Task and Event ticked

### Requirement: Roles are switched with tick boxes
Ticking a role SHALL add it and show its fields for editing; unticking SHALL remove it after confirmation, because its fields are discarded.

#### Scenario: Note becomes a task
- **GIVEN** note "Fencing ideas" is open
- **WHEN** Task is ticked
- **THEN** task fields appear and the item is listed in Tasks

#### Scenario: Unticking asks first
- **GIVEN** an item with an event on Saturday
- **WHEN** Event is unticked
- **THEN** the user is asked to confirm that the time slot will be removed

### Requirement: Linked items are listed and openable
The detail screen SHALL list every item linked to this one in either direction, each marked with its main role, and each SHALL open with one tap.

#### Scenario: Seen from the note
- **GIVEN** "Fencing ideas" is attached to "Fix fence"
- **WHEN** "Fencing ideas" is opened
- **THEN** "Fix fence" is listed under Linked

### Requirement: Attaching existing or new items
"+ Attach..." SHALL offer recent items first, then search, then New note and New contact. Choosing a new one SHALL create it in the current item's notebook and attach it in one step.

#### Scenario: Attach a recent note
- **GIVEN** "Fencing ideas" was edited a minute ago
- **WHEN** "+ Attach..." is opened on "Fix fence"
- **THEN** "Fencing ideas" is near the top and one tap attaches it

### Requirement: Notes list in Memo style
The Notes list SHALL show each note's first line in a manual order that the user can change by moving notes up and down.

#### Scenario: Reordering
- **WHEN** a note is moved to the top of its notebook
- **THEN** it is listed first from then on

### Requirement: Tasks list shows priority, due date and progress
The Tasks list SHALL show each task's done box, title, priority, due date, and done/total subtasks when it has subtasks. It SHALL offer showing open tasks only or all tasks, and sorting by priority or due date.

#### Scenario: Parent progress
- **GIVEN** "Fix fence" has 3 subtasks, 1 done
- **WHEN** the Tasks list is shown
- **THEN** "Fix fence" shows 1/3

#### Scenario: Last subtask done
- **WHEN** the last open subtask of a parent is ticked
- **THEN** the user is offered to mark the parent done too, and it is not marked automatically

### Requirement: Subtasks are shown two levels deep
A task's detail screen SHALL list its subtasks in order, and those subtasks' own subtasks one level further. Deeper levels SHALL be reached by opening a subtask.

#### Scenario: Nested step
- **GIVEN** "Fix fence" > "Buy posts" > "Get quote"
- **WHEN** "Fix fence" is opened
- **THEN** "Buy posts" and "Get quote" are both visible

### Requirement: Repeating tasks show the latest missed and next
A repeating task SHALL appear with at most one missed occurrence, marked as missed, and its next occurrence. Each SHALL be completable or skippable.

#### Scenario: Away for three weeks
- **GIVEN** "Bins" every Tuesday was last handled three weeks ago
- **WHEN** the Tasks list is shown
- **THEN** one missed "Bins" and the next "Bins" are shown, and nothing older

### Requirement: Calendar day, week and month views
The Calendar SHALL offer a day view (untimed and multi-day events at the top, then time slots, then tasks due that day), a week view and a month view marking days that have events.

#### Scenario: Multi-day event
- **GIVEN** a holiday from 1 to 8 August
- **WHEN** the day view for 3 August is shown
- **THEN** the holiday appears at the top as an untimed event

### Requirement: Changing a repeating event asks what to change
Editing or deleting an occurrence of a repeating event SHALL ask whether to change this occurrence only or the whole series.

#### Scenario: Move one training
- **WHEN** one training occurrence's time is changed and "this one only" is chosen
- **THEN** only that date's training moves

### Requirement: On-screen alarms
If the device can wake on a timer, an event alarm SHALL wake the device at the alarm time, show the event full screen, and offer Dismiss and Snooze. With no interaction, the device SHALL return to sleep after one minute with the alarm still listed on Today. If timer wake is not possible, alarms SHALL be shown when the device is next woken.

#### Scenario: Alarm while asleep
- **GIVEN** an event at 10:00 with a 10-minute alarm and the device asleep
- **WHEN** it is 09:50
- **THEN** the device wakes and shows the event full screen

### Requirement: Contacts list
The Contacts list SHALL show contacts sorted by last name, then first name, with company, and jump to a letter. The detail screen SHALL show all contact fields that have values, with custom fields under their shared labels.

#### Scenario: Letter jump
- **WHEN** the letter S is chosen
- **THEN** the list moves to the first contact whose last name starts with S

### Requirement: Deleting asks for confirmation and names the effect
Deleting an item SHALL ask for confirmation, and SHALL say how many links will be removed and that linked items will be kept.

#### Scenario: Deleting a shared note
- **GIVEN** "Fencing ideas" is attached to two tasks
- **WHEN** delete is chosen
- **THEN** the confirmation says the note will be removed from 2 tasks and the tasks kept
