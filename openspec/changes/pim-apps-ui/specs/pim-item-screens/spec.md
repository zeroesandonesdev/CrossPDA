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

### Requirement: Record action bar
Every record view SHALL show an always-visible action bar with New, Edit, Link and Details. New SHALL create a new item in the app the record was opened from and in the record's notebook.

#### Scenario: New from a task opened in Tasks
- **GIVEN** "Fix fence" (task and event) was opened from Tasks and is in "Home"
- **WHEN** New is tapped
- **THEN** a new task in "Home" opens for editing

#### Scenario: New from the same item opened in Calendar
- **GIVEN** "Fix fence" was opened from Calendar
- **WHEN** New is tapped
- **THEN** a new event in "Home" opens for editing

#### Scenario: Linking without a menu
- **GIVEN** task "Fix fence" is open
- **WHEN** Link is tapped
- **THEN** the Link picker for "Fix fence" opens directly

### Requirement: List action bar and row taps
Every list SHALL show an always-visible action bar with New, Search and Show... (the list's sort and display preferences). Tapping a row SHALL open that record; lists SHALL NOT depend on long-press or other hidden gestures.

#### Scenario: Opening from a list
- **WHEN** a row in the Tasks list is tapped outside its tick-box area
- **THEN** that task's record view opens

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

### Requirement: The Link picker suits the open record
The Link picker SHALL list, in order: actions suited to the open record, recent items to link with one tap, Search, and creating a new linked item. Actions that add a role (such as Make it a task or Schedule it) SHALL change the open record itself; the others SHALL create or attach other items. A new item SHALL be created in the open record's notebook.

#### Scenario: Link on a note
- **GIVEN** note "Fencing ideas" is open
- **WHEN** Link is tapped
- **THEN** the picker offers Make it a task, Schedule it, Attach to a task, Attach to an event and Link a contact, followed by recent items

#### Scenario: Link on a task
- **GIVEN** task "Fix fence" is open
- **WHEN** Link is tapped
- **THEN** the picker offers Schedule it, Add a subtask, Attach a note, Add a contact and New note for it, followed by recent items

#### Scenario: Link on a contact
- **GIVEN** contact "Bob Smith" is open
- **WHEN** Link is tapped
- **THEN** the picker offers New note about Bob, New task for Bob, New meeting with Bob and Link existing, followed by recent items

#### Scenario: Make it a task keeps one item
- **GIVEN** note "Fencing ideas" is open
- **WHEN** Make it a task is chosen from Link
- **THEN** "Fencing ideas" itself gains the task role and no new item is created

#### Scenario: Attach a recent note
- **GIVEN** "Fencing ideas" was edited a minute ago
- **WHEN** Link is tapped on "Fix fence"
- **THEN** "Fencing ideas" is among the recent items and one tap attaches it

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

### Requirement: Birthdays and anniversaries appear in the calendar
Contacts' birthdays and anniversaries SHALL appear every year as untimed entries in the day, week and month views, without creating event items. Tapping one SHALL open the contact.

#### Scenario: Birthday in the day view
- **GIVEN** Bob Smith's birthday is 14 March
- **WHEN** the day view for 14 March of any year is shown
- **THEN** "Bob Smith's birthday" appears at the top, and tapping it opens Bob's contact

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

### Requirement: New from a template
The user SHALL choose a notebook whose items act as templates. New SHALL offer "From template", creating a copy of the chosen template's title, body, roles, priority and tags, with new copies of its subtasks, and linking the same attached items. Dates SHALL NOT be copied.

#### Scenario: Training session plan
- **GIVEN** a template task "Training session plan" with subtasks "Book pitch" and "Plan drills"
- **WHEN** New, From template, Training session plan is chosen
- **THEN** a new task with two new subtasks is created in the current notebook, and the template is unchanged

### Requirement: Trash screen
A Trash screen SHALL list trashed items newest first with the date each was deleted, and offer Restore, Delete now and Empty Trash. The delete confirmation SHALL say the item can be restored from Trash for 30 days.

#### Scenario: Restoring
- **WHEN** a trashed note is chosen and Restore is tapped
- **THEN** the note is back in its notebook with its links
