# Spec Delta

## Purpose

Defines the list and detail screens of Notes, Tasks, Calendar and Contacts: a
view for each item with its linked items and a Details menu of its settings and
links, plus each app's list and the calendar's views and alarms.

## ADDED Requirements

### Requirement: Opening a record shows its content first
Opening any item from any app SHALL show a view screen led by its content: title, body (or a contact's fields), the fields of its roles that matter for reading (such as due date or event time), and its linked items. Rarely changed settings SHALL NOT take space on this screen.

#### Scenario: Same item from two apps
- **GIVEN** "Fix fence" has the task and event roles
- **WHEN** it is opened from Tasks and then from Calendar
- **THEN** both show the same view, with its due date, event time and linked items

### Requirement: Details menu for settings and links
A Details action SHALL open a menu of the item's settings, saving each choice at once. Notes SHALL offer Move, Category, Link, Private and Copy; tasks Title, Due date, Priority, Repeat, Category, Move, Link, Private and Copy; events Title, Event time, Repeat, Location, Category, Move, Link, Private and Copy; contacts their fields, Move, Category, Link, Private and Copy (design D40, owner 2026-12-15), without "Also a".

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

#### Scenario: Copying a whole note
- **WHEN** Copy is chosen in a note's Details
- **THEN** the note's title and body are on the clipboard

#### Scenario: Contact phone
- **GIVEN** contact "Sam" is open
- **WHEN** Details, Phones, Work is chosen and a number is typed
- **THEN** Sam's view shows "Work:" with that number

### Requirement: Linked items are on the view, never in a menu
A record's view SHALL list every item linked to it in either direction, each marked with its main role and opening with one tap. When there are more than three, the view SHALL show the first two and a row "N more linked items" that opens a list of all of them. A long press on a linked item SHALL open a Modify link popup with Edit linked item, Edit link and Remove link. Edit link SHALL open the link search on the linked item's tab, and the item chosen SHALL be linked in place of the old one (owner, 2026-12-18).

#### Scenario: Seen from the note
- **GIVEN** "Fencing ideas" is attached to "Fix fence"
- **WHEN** "Fencing ideas" is opened
- **THEN** "Fix fence" is listed on the view and opens with one tap

#### Scenario: Removing a link
- **GIVEN** task "Fix fence" lists contact "Bob" as linked
- **WHEN** "Bob" is long-pressed and Remove link is chosen
- **THEN** "Bob" is no longer listed on the task, and the contact still exists

#### Scenario: Editing a linked item
- **GIVEN** task "Fix fence" lists event "Buy posts"
- **WHEN** "Buy posts" is long-pressed and Edit linked item is chosen
- **THEN** "Buy posts" opens for editing, and Back returns to the task

#### Scenario: Changing a link
- **GIVEN** task "Fix fence" lists event "Buy posts", and event "Buy paint" exists
- **WHEN** "Buy posts" is long-pressed, Edit link is chosen and "Buy paint" is tapped in the search
- **THEN** the task lists "Buy paint" instead of "Buy posts", and both events still exist

### Requirement: Record action bar
Every record view SHALL show an always-visible action bar with Back, New, Delete and Details. New SHALL create a new item in the app the record was opened from and in the record's notebook, except that New on a task opened from Tasks SHALL create a subtask of it. Delete SHALL ask for confirmation first (see "Deleting asks for confirmation and names the effect"). Link SHALL be in Details. While text is selected in the view (see pim-text-entry "Selecting text"), the bar SHALL show Back, Copy, Share and Look Up instead, and a tap on the view's content SHALL only end the selection, without acting on what was tapped (owner, 2026-12-15).

#### Scenario: Selection actions in a view
- **GIVEN** the word "Dentist" is selected in an event's view
- **WHEN** the user taps Copy in the action bar
- **THEN** "Dentist" is on the clipboard and the selection ends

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
- **THEN** New and Existing are offered for "Fix fence"

### Requirement: List action bar and row taps
Every record list SHALL show an always-visible action bar with Back, New, Search and Show... (the list's sort and display preferences). The Trash screen has Back and its own actions instead (see "Trash screen"). Tapping a row SHALL open that record. A long press MAY offer extra actions (such as deleting a bookmark), but nothing SHALL be reachable only by a long press.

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
While a PIN is set, private items SHALL be hidden from lists, search, the Agenda and linked-item lists until the PIN is entered, and SHALL be hidden again when the device sleeps. With no PIN set, private items SHALL be shown. The user SHALL be able to set, change and remove the PIN. Changed dates of a private repeating event SHALL be private with it, a new subtask of a private task SHALL be private, and a snoozed private alarm SHALL be labelled only "Private".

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

### Requirement: Link offers New and Existing
Details, Link SHALL offer New (New note, New task, New event) and Existing. New SHALL create that item, linked to the open record and in its notebook, and open it for editing. Existing SHALL open the link search with all four tabs. Link SHALL NOT list recent items or role changes such as Make it a task (owner, 2026-12-14).

#### Scenario: New task from a contact
- **GIVEN** contact "Bob Smith" is open
- **WHEN** Details, Link, New, New task is chosen and "Call Bob" is typed
- **THEN** task "Call Bob" exists, linked to Bob, and Bob's view lists it

#### Scenario: Existing on a note
- **GIVEN** note "Fencing ideas" is open and there are 300 notes
- **WHEN** Details, Link, Existing is chosen, the Tasks tab is tapped and "fen" is typed
- **THEN** only tasks matching "fen" are listed, and one tap links one

### Requirement: Choosing an item to link is a search
Choosing an existing item to link SHALL open a screen with a search row and the tabs Notes, Tasks, Events and Contacts, instead of a list of every item. Before anything is typed, the tab SHALL list its items that can be linked, most recently changed first; typing SHALL narrow the list. Tapping an item SHALL link it and return to the record.

#### Scenario: Picking a found item
- **GIVEN** the search screen lists "Fencing ideas"
- **WHEN** it is tapped
- **THEN** it is linked and the record is shown again with it among its linked items

### Requirement: Notes are edited where they are shown
A note's view SHALL show its title above its body, with the body on faint ruled lines like lined paper. Tapping the title SHALL edit the title, and tapping the body SHALL edit the body with the caret at the tapped place, without an Edit action. A task's title SHALL be edited by tapping it in the same way.

#### Scenario: Adding text to a new note
- **GIVEN** a new note titled "Shopping" with no body is open
- **WHEN** the empty body under the title is tapped and "milk" is typed and saved
- **THEN** the note shows "milk" on the first ruled line

#### Scenario: Editing from the middle
- **GIVEN** a note's view shows "Paint the red fence"
- **WHEN** the user taps just before "fence"
- **THEN** the editor opens with the caret before "fence"

### Requirement: Fields are edited by tapping them
In task, event and contact views, each field SHALL be shown with its label, and tapping a field SHALL open its editor straight away, the same screen Details would open.

#### Scenario: Changing a due date
- **GIVEN** task "Bins" shows "Due: Mon 21 Dec"
- **WHEN** that line is tapped
- **THEN** the due date choices open at once, without the Details menu

### Requirement: Task view layout
A task's view SHALL show, each with its label: Title; Due (or Next, when the task repeats); Repeat; Category; Priority, as 1 2 3 4 5 with the task's priority marked; then its subtasks and linked items. It SHALL NOT show Done or Skip buttons beside Repeat. While a repeating task has a missed date, its Details SHALL offer Skip missed date, which passes that date over without completing it (owner, 2026-12-15).

#### Scenario: Repeating task
- **GIVEN** task "Bins" repeats every Tuesday and the next one is Tuesday 15 December
- **WHEN** it is opened
- **THEN** it shows "Next: Tue 15 Dec" and "Repeat: Every week", with no Done or Skip buttons

#### Scenario: Skipping a missed date from Details
- **GIVEN** task "Bins" missed Tuesday 8 December and is next due Tuesday 15 December
- **WHEN** Skip missed date is chosen in its Details
- **THEN** 8 December is no longer missed, it is not marked done, and Next stays Tue 15 Dec

### Requirement: Event view layout
An event's view SHALL show its fields with their labels (Title, Event time, Repeat, Location, Category), then its linked items. Details, Event time SHALL open a popup with the date (chosen with the date picker), the start and the end time.

#### Scenario: Changing the end time
- **GIVEN** event "Dentist" from 10:00 to 10:30 is open
- **WHEN** its Event time line is tapped and the end is set to 11:00
- **THEN** the view shows "Event time: 10:00 - 11:00"

#### Scenario: Moving an event to another day
- **GIVEN** event "Dentist" on Monday is open
- **WHEN** its Event time line is tapped, the date is tapped and Thursday is picked in the date picker
- **THEN** "Dentist" is on Thursday at the same times

### Requirement: Categories in every app
Notes, tasks, events and contacts SHALL share one list of categories, and an item SHALL have at most one. Each list's category filter SHALL offer All, None and each category, paged with Previous and Next when longer than the popup. A subtask SHALL take its parent's category. A Category screen SHALL list the categories with a search row.

#### Scenario: Filtering by category
- **GIVEN** "Fix fence" has the category "House" and "Renew passport" has "Admin"
- **WHEN** House is chosen in the Tasks title bar
- **THEN** "Fix fence" is listed and "Renew passport" is not

#### Scenario: New category
- **GIVEN** task "Book pitch" is open and no category "Football" exists
- **WHEN** Details, Category, New category is chosen and "Football" is typed
- **THEN** "Book pitch" has the category "Football", and Football is offered in every app's filter from then on

#### Scenario: Subtask takes the category
- **GIVEN** task "Fix fence" has the category "House"
- **WHEN** a subtask "Buy posts" is added
- **THEN** "Buy posts" has the category "House"

#### Scenario: Many categories
- **GIVEN** there are 30 categories
- **WHEN** the filter is opened
- **THEN** it lists All, None and the first categories, with Next to see the rest

### Requirement: Notes list in Memo style
The Notes list SHALL show each note's first line in a manual order that the user can change by moving notes up and down.

#### Scenario: Reordering
- **WHEN** a note is moved to the top of its notebook
- **THEN** it is listed first from then on

### Requirement: Tasks list shows priority, due date and progress
The Tasks list SHALL show each task's done box, title, priority, due date, and done/total subtasks when it has subtasks. It SHALL offer showing open tasks, completed tasks or all tasks, and, set separately, tasks due on any date, in the last 30 days (up to today) or in the next 30 days (from today), and sorting by priority or due date (owner, 2026-12-18). Completed SHALL mirror open: a done subtask of an open task is listed at the top level. Tasks with no due date SHALL stay listed whatever the date range; a repeating task's missed and next rows are each kept only when inside the range, except that a missed row stays whenever the next row it holds back is shown.

#### Scenario: Parent progress
- **GIVEN** "Fix fence" has 3 subtasks, 1 done
- **WHEN** the Tasks list is shown
- **THEN** "Fix fence" shows 1/3

#### Scenario: Completed in the last 30 days
- **GIVEN** today is 15 January, "Paint" was due 8 January and is done, "Tidy" (no due date) is done, and "Bins" is open
- **WHEN** Show, "Showing: Open tasks", Completed tasks is chosen, then Show, "Due: Any date", Last 30 days
- **THEN** "Paint" and "Tidy" are listed, and "Bins" is not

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
A repeating task SHALL appear with at most one missed occurrence, marked as missed, and its next occurrence. Each SHALL be completed with its tick box.

#### Scenario: Away for three weeks
- **GIVEN** "Bins" every Tuesday was last handled three weeks ago
- **WHEN** the Tasks list is shown
- **THEN** one missed "Bins" and the next "Bins" are shown, and nothing older

### Requirement: New in Tasks starts with the title
New in Tasks SHALL open a new task with the keyboard for its title at once, without a menu.

#### Scenario: Quick task
- **WHEN** New is tapped in Tasks and "Call the bank" is typed and OK is tapped
- **THEN** task "Call the bank" is created and its view is shown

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
The Calendar's action bar SHALL hold Back, Previous, New and Next. Previous and Next SHALL move by the current view's step, as many times as needed: a day in the Day view, a week in the week views, a month in the Month view. Today SHALL stay the first button of the view row, and tapping the date in the title SHALL open the date picker to go to a date. There SHALL be no Show... button; its options move to Settings (owner, 2026-12-14).

#### Scenario: Going to a date
- **WHEN** the date in the Calendar's title is tapped and 14 March is picked
- **THEN** the current view shows 14 March

#### Scenario: Two days ahead
- **GIVEN** the Day view for Monday is shown
- **WHEN** Next is tapped twice
- **THEN** Wednesday is shown

#### Scenario: Next week
- **GIVEN** the Week grid for week 49 is shown
- **WHEN** Next is tapped
- **THEN** week 50 is shown

### Requirement: Day view
The Day view SHALL show, top to bottom: a strip of the current week's days for one-tap moves within the week; in Events mode the day's untimed items (all-day and multi-day events, birthdays and anniversaries), then the day's hours with events in their slots, the hours separated by the faint dotted lines used in note bodies; in Tasks mode the day's tasks as a list, without hours. Rows SHALL show a mark when the item has a body or links.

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
The Week grid SHALL show the week number. In Events mode it SHALL show seven day columns with timed events as blocks in their hours, untimed items above the grid, and hours separated by the faint dotted lines used in note bodies. In Tasks mode it SHALL be a list: each date on the left with that day's tasks grouped under it. Tapping a block or a task SHALL open it; tapping a day's header SHALL open that day.

#### Scenario: Week number
- **WHEN** the week of Monday 7 December 2026 is shown with weeks starting Monday
- **THEN** week 50 is shown

#### Scenario: Tasks by day
- **GIVEN** Tuesday has two tasks and Friday one
- **WHEN** the Week grid is shown in Tasks mode
- **THEN** Tuesday is listed with its two tasks under it, then Friday with its task, each date on the left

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
The Month view SHALL show the month as a grid with week numbers, days from the neighbouring months greyed, and today marked. Each day SHALL show either marks for its items or the start of their titles, chosen in Settings, Organiser; in portrait at most two titles SHALL be shown, with the number of the others. In landscape the whole month SHALL be shown with marks only; its days are too short for titles, and may be shorter than the 48 px minimum touch target (an exception to "Touch targets are finger-sized"). Tapping a day SHALL open its Day view.

#### Scenario: Titles in cells
- **GIVEN** Month titles are chosen in Settings and the screen is in portrait
- **WHEN** the Month view is shown
- **THEN** each day cell shows the beginning of its items' titles

#### Scenario: Landscape month
- **GIVEN** Month titles are chosen in Settings and the screen is in landscape
- **WHEN** the Month view is shown
- **THEN** the whole month is shown and each day shows marks for its items

### Requirement: New in the Calendar
New in the Calendar SHALL offer an Appointment in Events mode, and a To-do due on the shown day or a Floating to-do on the shown day in Tasks mode. Tapping an empty hour in the Events Day view SHALL start a new appointment at that hour. New items SHALL go into the default notebook.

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
A timed event whose time zone the device knows SHALL be shown in this device's time, on this device's dates, in every Calendar view, on the Agenda and the timeline, in rain warnings and on the event view. All-day events and events with no or an unknown time zone SHALL be shown as stored. When the event's own time differs, the event view SHALL also show its start and end in its own zone with the zone's name, and the date when it differs. Dates and times SHALL be changed in the event's own zone, and the Date and Time choices SHALL name that zone.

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
If the device can wake on a timer, an event alarm SHALL wake the device at the alarm time and show a notice with the event's start (in this device's time) and title, offering Done and Snooze. With no interaction, the device SHALL return to sleep after one minute with the alarm still listed on the Agenda. If timer wake is not possible, alarms SHALL be shown when the device is next woken. Alarms on all-day events SHALL count from 00:00 on the event's day. An alarm set more than 28 days before its event SHALL ring 28 days before. Event alarms arrive by sync or import; this build has no screen for setting them.

#### Scenario: Alarm while asleep
- **GIVEN** an event at 10:00 with a 10-minute alarm and the device asleep
- **WHEN** it is 09:50
- **THEN** the device wakes and shows the alarm notice for the event

#### Scenario: Long lead
- **GIVEN** an event on 20 March with an alarm 6 weeks before
- **WHEN** it is 20 February
- **THEN** the alarm notice for the event shows

### Requirement: Contacts list
The Contacts list SHALL show contacts sorted by last name, then first name, with company. An index on the right SHALL list 13 letter groups, AB to WX, then "YZ#", which also holds names starting with a digit, a symbol or a letter from a non-Latin script; an accented Latin initial SHALL count as its letter (É as E, Ø as O, ß as S; owner, 2026-12-15). Tapping a group SHALL list only that group's contacts and split the index into the group's letters; tapping a letter SHALL list only that letter.

#### Scenario: Choosing a group
- **GIVEN** contacts Ming, Rob; Mullet, Jane; Norbet, Ben; Ning, Ag and others
- **WHEN** the MN group is tapped
- **THEN** only those four are listed, and the index shows M and N

#### Scenario: Numbers and symbols
- **GIVEN** a contact named "3D Printing Ltd"
- **WHEN** the YZ# group is tapped
- **THEN** "3D Printing Ltd" is listed, and the index shows Y, Z and #

#### Scenario: Accented initial
- **GIVEN** a contact named "Emile Étienne"
- **WHEN** the EF group is tapped
- **THEN** "Étienne, Emile" is listed

### Requirement: Contact view shows labels
A contact's view SHALL show every field that has a value, each with its label: Company, Job Title, Mobile, Work, Home, Main, Fax, Phone, Email, Work Email, Home Email, Address, Postcode, Birthday, Anniversary and custom fields under their own labels.

#### Scenario: Work number
- **GIVEN** Sam has a work number and no mobile
- **WHEN** Sam is opened
- **THEN** "Work:" and the number are shown, and no Mobile line

### Requirement: Deleting asks for confirmation and names the effect
Deleting an item SHALL ask for confirmation, and SHALL say how many links will be removed and that linked items will be kept.

#### Scenario: Deleting a shared note
- **GIVEN** "Fencing ideas" is attached to two tasks
- **WHEN** delete is chosen
- **THEN** the confirmation says the note will be removed from 2 tasks and the tasks kept

### Requirement: Trash screen
A Trash screen SHALL list trashed items newest first with the date each was deleted, and offer Restore, Delete now and Empty Trash. The delete confirmation SHALL say the item can be restored from Trash for 30 days.

#### Scenario: Restoring
- **WHEN** a trashed note is chosen and Restore is tapped
- **THEN** the note is back in its notebook with its links
