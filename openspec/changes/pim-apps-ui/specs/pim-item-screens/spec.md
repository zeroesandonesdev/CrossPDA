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

### Requirement: Details menu for settings and links
A Details action SHALL open a menu of the item's settings and link actions. For a task it SHALL hold Title, Due date, Priority, Repeat, Category, Add note (a new note, or an existing one found by search; no recent notes), Link, notebook, the "Also a" role choices (note, task, event, contact) and Private; other roles SHALL offer the settings that apply to them. Each choice SHALL be saved as soon as it is made.

#### Scenario: Note becomes a task
- **GIVEN** note "Fencing ideas" is open
- **WHEN** Details is opened and Task is ticked under "Also a"
- **THEN** the item is listed in Tasks and still in Notes

#### Scenario: Unticking asks first
- **GIVEN** an item with an event on Saturday
- **WHEN** Event is unticked in Details
- **THEN** the user is asked to confirm that the time slot will be removed

#### Scenario: Attaching an existing note
- **GIVEN** task "Fix fence" is open and note "Fence measurements" exists
- **WHEN** Details, Add note, Existing note is chosen and "Fence measurements" is picked
- **THEN** "Fence measurements" is listed on the task's view and opens with one tap

### Requirement: Linked items are on the view, never in a menu
A record's view SHALL list every item linked to it in either direction, each marked with its main role and opening with one tap. Linked items SHALL NOT be reachable only through Details or another menu, except that when there are more than three, the view SHALL show the first two and a row "N more linked items" that opens a list of all of them.

#### Scenario: Seen from the note
- **GIVEN** "Fencing ideas" is attached to "Fix fence"
- **WHEN** "Fencing ideas" is opened
- **THEN** "Fix fence" is listed on the view and opens with one tap

### Requirement: Record action bar
Every record view SHALL show an always-visible action bar with Back, New, Delete and Details. New SHALL create a new item in the app the record was opened from and in the record's notebook, except that New on a task opened from Tasks SHALL create a subtask of it. Delete SHALL ask for confirmation first (see "Deleting asks for confirmation and names the effect"). Link SHALL be in Details.

#### Scenario: New from a task opened in Tasks
- **GIVEN** "Fix fence" (task and event) was opened from Tasks and is in "Home"
- **WHEN** New is tapped and a title is typed
- **THEN** a new subtask of "Fix fence" in "Home" is created and opened

#### Scenario: New from the same item opened in Calendar
- **GIVEN** "Fix fence" was opened from Calendar
- **WHEN** New is tapped
- **THEN** a new event in "Home" opens for editing

#### Scenario: Linking from Details
- **GIVEN** task "Fix fence" is open
- **WHEN** Details is tapped and Link is chosen
- **THEN** the Link picker for "Fix fence" opens

### Requirement: List action bar and row taps
Every record list SHALL show an always-visible action bar with Back, New, Search and Show... (the list's sort and display preferences). The Trash screen has Back and its own actions instead (see "Trash screen"). Tapping a row SHALL open that record; lists SHALL NOT depend on long-press or other hidden gestures.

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
While a PIN is set, private items SHALL be hidden from lists, search, Today and linked-item lists until the PIN is entered, and SHALL be hidden again when the device sleeps. With no PIN set, private items SHALL be shown. The user SHALL be able to set, change and remove the PIN. Changed dates of a private repeating event SHALL be private with it, a new subtask of a private task SHALL be private, and a snoozed private alarm SHALL be labelled only "Private".

#### Scenario: Hidden by default
- **GIVEN** a private contact and a PIN set
- **WHEN** the Contacts list is shown without the PIN entered
- **THEN** the private contact is not listed

#### Scenario: Shown after PIN
- **WHEN** the PIN is entered and the Contacts list is shown
- **THEN** the private contact is listed until the device next sleeps

#### Scenario: No PIN
- **GIVEN** a private note and no PIN set
- **WHEN** the Notes list is shown
- **THEN** the note is listed

### Requirement: Shared notes show their source
A note with a source SHALL show a short header naming the kind, who it was from and the date, above its body.

#### Scenario: Shared email
- **GIVEN** a note shared from an email from Bob Smith on 3 December
- **WHEN** it is opened
- **THEN** a header such as "Email from Bob Smith, 3 Dec" is shown above the body

### Requirement: The Link picker suits the open record
The Link picker SHALL list, in order: actions suited to the open record, Search, and creating a new linked item. It SHALL NOT list recent items. Actions that add a role (such as Make it a task or Schedule it) SHALL change the open record itself; the others SHALL create or attach other items. A new item SHALL be created in the open record's notebook.

#### Scenario: Link on a note
- **GIVEN** note "Fencing ideas" is open
- **WHEN** Link is chosen in Details
- **THEN** the picker offers Make it a task, Schedule it, Attach to a task, Attach to an event and Link a contact, then Search and New linked item

#### Scenario: Link on a task
- **GIVEN** task "Fix fence" is open
- **WHEN** Link is chosen in Details
- **THEN** the picker offers Schedule it, Add a subtask, Attach a note, Add a contact and New note for it, then Search and New linked item

#### Scenario: Link on a contact
- **GIVEN** contact "Bob Smith" is open
- **WHEN** Link is chosen in Details
- **THEN** the picker offers New note about Bob, New task for Bob, New meeting with Bob and Link existing, then Search and New linked item

#### Scenario: Make it a task keeps one item
- **GIVEN** note "Fencing ideas" is open
- **WHEN** Make it a task is chosen from Link
- **THEN** "Fencing ideas" itself gains the task role and no new item is created

#### Scenario: Attach a note by searching
- **GIVEN** task "Fix fence" is open and there are 300 notes
- **WHEN** Attach a note is chosen from Link and "fen" is typed
- **THEN** only notes matching "fen", such as "Fencing ideas", are listed, and one tap attaches it

### Requirement: Choosing an item to link is a search
Every choice of an existing item to link (Attach to a task or an event, Link a contact, Add a contact, Attach a note, Link existing, Existing note in Add note, and Search in the Link picker) SHALL open a screen with a search row and the role tabs Notes, Tasks, Events and Contacts, instead of a list of every item. Before anything is typed, the tab SHALL list its items that can be linked, most recently changed first; typing SHALL narrow the list to matching items. Tapping an item SHALL link it and return to the record.

#### Scenario: Picking a found item
- **GIVEN** the search screen lists "Fencing ideas"
- **WHEN** it is tapped
- **THEN** it is linked and the record is shown again with it among its linked items

### Requirement: The link search shows the tabs the action allows
An action that needs one kind of item SHALL show only that kind's tab; Link existing and Search SHALL show all four tabs.

#### Scenario: Attach to a task shows only tasks
- **GIVEN** note "Fencing ideas" is open
- **WHEN** Attach to a task is chosen from Link
- **THEN** the search screen opens on Tasks with no other tabs

#### Scenario: Link existing on a contact
- **GIVEN** contact "Bob Smith" is open
- **WHEN** Link existing is chosen and the Events tab is tapped
- **THEN** events that can be linked are listed, most recently changed first

### Requirement: Notes are edited where they are shown
A note's view SHALL show its title above its body, with the body on faint ruled lines like lined paper. Tapping the title SHALL edit the title, and tapping the body SHALL edit the body, without an Edit action. A task's title SHALL be edited by tapping it in the same way.

#### Scenario: Adding text to a new note
- **GIVEN** a new note titled "Shopping" with no body is open
- **WHEN** the empty body under the title is tapped and "milk" is typed and saved
- **THEN** the note shows "milk" on the first ruled line

### Requirement: Task categories
A task SHALL have at most one category, a name the user types. Details, Category SHALL offer the existing categories, "New category..." and "No category". The Tasks list's title bar SHALL hold a category filter offering All, each category and No category, in place of the notebook picker; the Tasks list SHALL show tasks from every notebook. A task created while a category is shown SHALL get that category.

#### Scenario: Filtering by category
- **GIVEN** "Fix fence" has the category "House" and "Renew passport" has "Admin"
- **WHEN** House is chosen in the Tasks title bar
- **THEN** "Fix fence" is listed and "Renew passport" is not

#### Scenario: New category
- **GIVEN** task "Book pitch" is open and no category "Football" exists
- **WHEN** Details, Category, New category... is chosen and "Football" is typed
- **THEN** "Book pitch" has the category "Football", and Football is offered in the Tasks filter from then on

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

### Requirement: Calendar views and the view row
The Calendar SHALL offer a Day view, a Week grid, Week boxes and a Month view. A 48 px row above the action bar SHALL hold Today and the view buttons; a view button SHALL switch to that view with one tap and mark the current one. The Calendar SHALL reopen in the last view used. The user SHALL choose which views appear in the row and in what order.

#### Scenario: One tap to month
- **GIVEN** the Day view for Sunday 6 December is shown
- **WHEN** the Month button in the view row is tapped
- **THEN** December is shown with the 6th marked, without any menu

#### Scenario: Reopening
- **GIVEN** the Calendar was left in Week boxes
- **WHEN** it is opened again
- **THEN** it opens in Week boxes

### Requirement: Calendar shows events or tasks
The Calendar SHALL show items from every notebook and SHALL NOT have a notebook picker. Its title bar SHALL hold an Events / Tasks switch in the notebook picker's place; one tap SHALL change the mode, and the Calendar SHALL reopen in the last mode used.

#### Scenario: Switching to tasks
- **GIVEN** the Calendar shows the Week grid in Events mode
- **WHEN** Events in the title bar is tapped
- **THEN** it reads Tasks and the Week grid shows the week's tasks

### Requirement: What each Calendar mode shows
In Events mode every view SHALL show events, birthdays and anniversaries and no tasks; an item that is both a task and an event SHALL show as an event. In Tasks mode every view SHALL show tasks by due date and no events, birthdays or anniversaries, and today SHALL also list each undone task due earlier, first (the oldest first) and marked with its due date; a repeating task SHALL instead show its latest missed date, as in `pim-recurrence`.

#### Scenario: No tasks among the events
- **GIVEN** a floating to-do from Monday is not done, and today is Wednesday
- **WHEN** Wednesday's Day view is shown in Events mode
- **THEN** the to-do is not shown

#### Scenario: Overdue tasks on today
- **GIVEN** task "Pay invoice" was due Monday and is not done, and today is Wednesday
- **WHEN** the Calendar is switched to Tasks and the Week boxes for this week are shown
- **THEN** "Pay invoice" is in Monday's box and first in Wednesday's box, marked Monday

### Requirement: Calendar action bar
The Calendar's action bar SHALL hold Back, New (a menu, see "New in the Calendar"), Go to (pick a date) and Show...; Today SHALL be the first button of the view row. Show... SHALL hold view options such as the day's hours, titles or marks in Month, and private records. Left and Right SHALL move by the current view's step: a day, a week or a month.

#### Scenario: Next week
- **GIVEN** the Week grid for week 49 is shown
- **WHEN** Right is tapped
- **THEN** week 50 is shown

### Requirement: Day view
The Day view SHALL show, top to bottom: a strip of the current week's days for one-tap moves within the week; in Events mode the day's untimed items (all-day and multi-day events, birthdays and anniversaries), then the day's hours with events in their slots; in Tasks mode the day's tasks as a list, without hours. Rows SHALL show a mark when the item has a body or links.

#### Scenario: Tasks of the day
- **GIVEN** a floating to-do from Monday is not done, and today is Wednesday
- **WHEN** Wednesday's Day view is shown in Tasks mode
- **THEN** the to-do is listed first, marked with its date, Monday, followed by Wednesday's tasks

#### Scenario: Weekday strip
- **GIVEN** the Day view for Monday 7 December
- **WHEN** Thursday is tapped in the weekday strip
- **THEN** the Day view shows Thursday 10 December

#### Scenario: Multi-day event
- **GIVEN** a holiday from 1 to 8 August
- **WHEN** the day view for 3 August is shown
- **THEN** the holiday appears at the top as an untimed event

### Requirement: Day view hours are a user setting
The Day view SHALL show the hours from a user-set start hour to end hour, defaulting to 08:00 to 18:00. Events outside those hours SHALL still be shown, before the start or after the end.

#### Scenario: Early event
- **GIVEN** the day starts at 08:00 and an event is at 06:30
- **WHEN** the Day view is shown
- **THEN** the 06:30 event is shown before 08:00

### Requirement: Week grid
The Week grid SHALL show seven day columns with the week number (in Tasks mode, in the title); in Events mode, timed events as blocks in their hours and untimed items above the grid; in Tasks mode, each day's tasks as lines in its column, without hours. Tapping a block SHALL open the event; tapping a day's header SHALL open that day.

#### Scenario: Week number
- **WHEN** the week of Monday 7 December 2026 is shown with weeks starting Monday
- **THEN** week 50 is shown

### Requirement: Week boxes
Week boxes SHALL show the week as seven boxes, each with its date and its items' times and titles in compact lines, with the week number in the title. In portrait the days SHALL be in two columns in date order, the first four days then the last three, the big day twice as tall as the other days in its column; in landscape, in two rows the same way, the big day twice as wide as the other days in its row. The big day SHALL be today when today is in the week, and otherwise the shown day. Tapping anywhere in a box SHALL open that day's Day view, from which its items are opened. The lines are too small to be tap targets.

#### Scenario: Busy Saturday
- **GIVEN** Saturday has three events
- **WHEN** Week boxes is shown
- **THEN** Saturday's box lists all three with times, or as many as fit and how many more

#### Scenario: Today is largest
- **GIVEN** today is Thursday and the screen is in portrait
- **WHEN** Week boxes for this week is shown
- **THEN** Thursday's box is twice as tall as the other boxes in its column, and no box holds only the week number

#### Scenario: Tapping a box
- **GIVEN** Saturday has an event
- **WHEN** its line in Saturday's box is tapped
- **THEN** Saturday's Day view is shown, not the event

### Requirement: Month view
The Month view SHALL show the month as a grid with week numbers, days from the neighbouring months greyed, and today marked. Each day SHALL show either marks for its items or the start of their titles, chosen in Show...; in portrait at most two titles SHALL be shown, with the number of the others. In landscape the whole month SHALL be shown with marks only; its days are too short for titles, and may be shorter than the 48 px minimum touch target (an exception to "Touch targets are finger-sized"). Tapping a day SHALL open its Day view.

#### Scenario: Titles in cells
- **GIVEN** Show... is set to titles and the screen is in portrait
- **WHEN** the Month view is shown
- **THEN** each day cell shows the beginning of its items' titles

#### Scenario: Landscape month
- **GIVEN** Show... is set to titles and the screen is in landscape
- **WHEN** the Month view is shown
- **THEN** the whole month is shown and each day shows marks for its items

### Requirement: New in the Calendar
New in the Calendar SHALL offer an Appointment in Events mode, and a To-do due on the shown day or a Floating to-do on the shown day in Tasks mode. Tapping an empty hour in the Events Day view SHALL start a new appointment at that hour. New items SHALL go into the default notebook. Templates SHALL be offered in Events mode only: a task template's copy has no due date, so it would not show on the day.

#### Scenario: Tap an empty hour
- **WHEN** the empty 14:00 line in Tuesday's Day view is tapped
- **THEN** a new appointment on Tuesday at 14:00 is opened for its title

#### Scenario: Floating to-do
- **WHEN** New, Floating to-do is chosen on Monday in Tasks mode and the to-do is left undone, and today is Wednesday
- **THEN** on Wednesday it appears first in the Tasks Day view, marked with its original date, Monday

### Requirement: Birthdays and anniversaries appear in the calendar
Contacts' birthdays and anniversaries SHALL appear every year as untimed entries in every calendar view in Events mode, without creating event items. Tapping one SHALL open the contact, except in Week boxes, where a tap opens the day.

#### Scenario: Birthday in the day view
- **GIVEN** Bob Smith's birthday is 14 March
- **WHEN** the day view for 14 March of any year is shown
- **THEN** "Bob Smith's birthday" appears at the top, and tapping it opens Bob's contact

### Requirement: Changing a repeating event asks what to change
Editing or deleting an occurrence of a repeating event SHALL ask whether to change this occurrence only or the whole series.

#### Scenario: Move one training
- **WHEN** one training occurrence's time is changed and "this one only" is chosen
- **THEN** only that date's training moves

### Requirement: Events with a time zone are shown in this device's time
A timed event whose time zone the device knows SHALL be shown in this device's time, on this device's dates, in every Calendar view, on Today and the timeline, in rain warnings and on the event view. All-day events and events with no or an unknown time zone SHALL be shown as stored. When the event's own time differs, the event view SHALL also show its start and end in its own zone with the zone's name, and the date when it differs. Dates and times SHALL be changed in the event's own zone, and the Date and Time choices SHALL name that zone.

#### Scenario: New York event on a London device
- **GIVEN** a London device and a 09:00-10:00 America/New_York event on 10 December
- **WHEN** that day is shown
- **THEN** the event is at 14:00-15:00, and its view also shows "09:00-10:00 New York / Toronto"

#### Scenario: Moving to the next day
- **GIVEN** a London device and a 21:00 New York event on Saturday
- **WHEN** the calendar is shown
- **THEN** the event is listed on Sunday at 02:00

#### Scenario: Editing in the event's zone
- **GIVEN** that 09:00 New York event viewed on a London device
- **WHEN** Time is chosen
- **THEN** the start offered is 09:00 and the title names New York

### Requirement: On-screen alarms
If the device can wake on a timer, an event alarm SHALL wake the device at the alarm time and show a notice with the event's start (in this device's time) and title, offering Done and Snooze. With no interaction, the device SHALL return to sleep after one minute with the alarm still listed on Today. If timer wake is not possible, alarms SHALL be shown when the device is next woken. Alarms on all-day events SHALL count from 00:00 on the event's day. An alarm set more than 28 days before its event SHALL ring 28 days before. Event alarms arrive by sync or import; this build has no screen for setting them.

#### Scenario: Alarm while asleep
- **GIVEN** an event at 10:00 with a 10-minute alarm and the device asleep
- **WHEN** it is 09:50
- **THEN** the device wakes and shows the alarm notice for the event

#### Scenario: Long lead
- **GIVEN** an event on 20 March with an alarm 6 weeks before
- **WHEN** it is 20 February
- **THEN** the alarm notice for the event shows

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
The user SHALL choose a notebook whose items act as templates. When there are templates for what New makes, New SHALL offer them after the usual new item, creating a copy of the chosen template's title, body, roles, priority and tags, with new copies of its subtasks, and linking the same attached items. Dates SHALL NOT be copied.

#### Scenario: Training session plan
- **GIVEN** a template task "Training session plan" with subtasks "Book pitch" and "Plan drills"
- **WHEN** New, then Training session plan, is chosen
- **THEN** a new task with two new subtasks is created in the current notebook, and the template is unchanged

### Requirement: Trash screen
A Trash screen SHALL list trashed items newest first with the date each was deleted, and offer Restore, Delete now and Empty Trash. The delete confirmation SHALL say the item can be restored from Trash for 30 days.

#### Scenario: Restoring
- **WHEN** a trashed note is chosen and Restore is tapped
- **THEN** the note is back in its notebook with its links
