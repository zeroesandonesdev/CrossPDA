# Spec Delta

## Purpose

Defines the list and detail screens of Notes, Tasks, Calendar and Contacts: one
shared detail screen where roles are switched on and off and links are shown and
added, plus each app's list and the calendar's views and alarms.

## ADDED Requirements

### Requirement: Opening a record shows its content first
Opening any item from any app SHALL show a view screen led by its content: title, body (or a contact's fields), the fields of its roles that matter for reading (such as due date or event time), and its linked items. Rarely changed settings SHALL NOT take space on this screen.

#### Scenario: Same item from two apps
- **GIVEN** "Fix fence" has the task and event roles
- **WHEN** it is opened from Tasks and then from Calendar
- **THEN** both show the same view, with its due date, event time and linked items

### Requirement: Details popup for settings
A Details action SHALL open a popup holding the item's settings: priority, notebook, due date, the "Also a" role choices (note, task, event, contact), Private, and Delete. Closing it with OK SHALL save; Cancel SHALL discard.

#### Scenario: Note becomes a task
- **GIVEN** note "Fencing ideas" is open
- **WHEN** Details is opened, Task is ticked under "Also a" and OK is tapped
- **THEN** the item is listed in Tasks and still in Notes

#### Scenario: Unticking asks first
- **GIVEN** an item with an event on Saturday
- **WHEN** Event is unticked in Details and OK is tapped
- **THEN** the user is asked to confirm that the time slot will be removed

### Requirement: Linked items are on the view, never in a menu
A record's view SHALL list every item linked to it in either direction, each marked with its main role and opening with one tap. Linked items SHALL NOT be reachable only through Details or another menu.

#### Scenario: Seen from the note
- **GIVEN** "Fencing ideas" is attached to "Fix fence"
- **WHEN** "Fencing ideas" is opened
- **THEN** "Fix fence" is listed on the view and opens with one tap

### Requirement: Link is a one-tap action on every record
Every record view SHALL offer a Link action in its always-visible action bar. Link SHALL act on the record that is open.

#### Scenario: Linking from a to-do
- **GIVEN** task "Fix fence" is open
- **WHEN** Link is tapped
- **THEN** the attach picker opens for "Fix fence" without opening any other menu first

### Requirement: Lists mark records with links and subtasks
List rows SHALL show a small marker when the record has linked items and, for tasks with subtasks, the done/total count.

#### Scenario: Markers
- **GIVEN** "Fix fence" has an attached note and 1 of 3 subtasks done
- **WHEN** the Tasks list is shown
- **THEN** its row shows the link marker and 1/3

### Requirement: Private records are hidden until the PIN is entered
Private items SHALL be hidden from lists, search, Today and linked-item lists until the PIN is entered, and SHALL be hidden again when the device sleeps. The user SHALL be able to set, change and remove the PIN.

#### Scenario: Hidden by default
- **GIVEN** a private contact and a PIN set
- **WHEN** the Contacts list is shown without the PIN entered
- **THEN** the private contact is not listed

#### Scenario: Shown after PIN
- **WHEN** the PIN is entered and the Contacts list is shown
- **THEN** the private contact is listed until the device next sleeps

### Requirement: Shared notes show their source
A note with a source SHALL show a short header naming the kind, who it was from and the date, above its body.

#### Scenario: Shared email
- **GIVEN** a note shared from an email from Bob Smith on 3 December
- **WHEN** it is opened
- **THEN** a header such as "Email from Bob Smith, 3 Dec" is shown above the body

### Requirement: The Link picker attaches existing or new items
The Link picker SHALL offer recent items first, then search, then New note and New contact. Choosing a new one SHALL create it in the open record's notebook and link it in one step.

#### Scenario: Attach a recent note
- **GIVEN** "Fencing ideas" was edited a minute ago
- **WHEN** Link is tapped on "Fix fence"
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
