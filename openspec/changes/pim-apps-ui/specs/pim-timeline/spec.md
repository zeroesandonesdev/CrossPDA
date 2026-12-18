# Spec Delta

## Purpose

Defines the Agenda: one timeline over the days around today, everything that
happened or will happen in time order, from the store, the clock and the
reader, paged around the current time.

## ADDED Requirements

### Requirement: One timeline around now, in time order
The Agenda SHALL show the days of its reach as one timeline in time order, not grouped by kind, joined by a thin vertical line, each day starting with its date line. It SHALL be cut into pages around the current time: the page it opens on starts at now (today's all-day entries, a Now line, then what comes next, running on into the following days), later pages follow on, and earlier pages hold what happened before now, back to the first day of the reach. Entries that don't fit SHALL move to the next or previous page; there SHALL be no Earlier or More lines. A page that starts inside a day SHALL repeat that day's date at its top. The action bar SHALL be Back, a left arrow (the previous page), Now (the page holding the current time) and a right arrow (the next page) (owner, 2026-12-18). The Agenda SHALL NOT show the battery.

#### Scenario: Today at 11:30
- **GIVEN** it is 11:30 on Sunday 13 December
- **WHEN** the Agenda is opened
- **THEN** it shows the weather line, "Sun 13 Dec 2026", Now, the floating tasks, the 12:30 event and the 21:00 event, in that order, then Monday's date and its entries as far as they fit

#### Scenario: Before now
- **GIVEN** the Agenda opened at 11:30 on Sunday 13 December
- **WHEN** the left arrow is tapped
- **THEN** the page shows "Sun 13 Dec 2026", the 8:00 alarm, the 9:00 task, the note made at 10:00, the contact made at 10:30 and the book read at 11:00, in that order, with Saturday's entries before them as far as they fit

#### Scenario: Busy day
- **GIVEN** Monday has more entries than a page holds
- **WHEN** the right arrow is tapped past Monday's date
- **THEN** the next page starts with Monday's date again and the rest of Monday's entries, without a More line

### Requirement: Weather ahead on the Agenda
The page holding now and every later page SHALL show a weather line at the top: the default place's forecast for the hour nearest the current time plus Weather ahead (Settings, Organiser, Agenda view: Now, 1, 2, 3, 6 or 12 hours; default 3 hours), with its symbol, hour and temperature (owner, 2026-12-18). Earlier pages SHALL NOT show it. With weather off or no forecast for that hour, there SHALL be no weather line.

#### Scenario: Three hours ahead
- **GIVEN** it is 11:30 and Weather ahead is 3 hours
- **WHEN** the Agenda is opened
- **THEN** the weather line shows the forecast for 14:00 or 15:00, whichever is nearer 14:30, and so does the next page

#### Scenario: No weather before now
- **WHEN** the left arrow is tapped from the now page
- **THEN** the earlier page has no weather line

### Requirement: Agenda entries
The Agenda SHALL be able to show for each day: alarms (with repeating ones on each day), tasks at their due time, events, birthdays and anniversaries, notes and contacts at the time they were created or edited, and reading at the time a book was read. Today's floating tasks (no time) SHALL be placed at the current time. Undone tasks with no due date SHALL be listed on today only, at the current time, after the overdue and dated ones. An event made for a later day SHALL appear only on that day.

#### Scenario: Event made for tomorrow
- **GIVEN** at 10:00 today the user creates an event for tomorrow at 12:00
- **WHEN** the Agenda is shown
- **THEN** the event is not among today's entries; it is under tomorrow's date at 12:00

#### Scenario: Floating task
- **GIVEN** it is 11:30 and an undone task has no time
- **WHEN** the Agenda is opened
- **THEN** the task is listed just after the Now line and before the 12:30 event

#### Scenario: Undated task on today
- **GIVEN** it is 11:30 and an undone task has no due date
- **WHEN** the Agenda is opened
- **THEN** the task is listed at the current time, after the tasks that are due or overdue
- **AND** it is not listed on any other day

### Requirement: Reading sessions are recorded
Opening a book SHALL record the time and the book's title, so the Agenda can show when a book was read.

#### Scenario: Read in the morning
- **GIVEN** the user opened "Persuasion" at 11:00 today and it is now 11:30
- **WHEN** the left arrow is tapped from the now page
- **THEN** it lists reading "Persuasion" at 11:00

### Requirement: What the Agenda shows is configurable
In Settings, Organiser, Agenda view, the user SHALL set how many days back and forward the Agenda reaches (1 to 7 each, or None), which tasks it shows (All, Completed only, Due only), and whether it shows notes created or edited, birthdays and anniversaries, and weather (and how many hours ahead, see "Weather ahead on the Agenda"), and from which notebooks (All, or ticked ones). Changes SHALL apply at once and persist.

#### Scenario: Three days back
- **GIVEN** past events are set to 3 days
- **WHEN** the user taps the left arrow until it is greyed
- **THEN** the earliest page starts with the date three days ago

#### Scenario: Hide edited notes
- **WHEN** Notes created or edited is turned off
- **THEN** no note entries appear

### Requirement: Agenda by category
In Settings, Organiser, Agenda view, Categories, the user SHALL choose for tasks, events, notes and contacts whether the Agenda shows all of them or only those in ticked categories (None: no category). Entries SHALL be filtered by the kind they are listed as; birthdays and anniversaries SHALL follow contacts. Alarms, reading and weather SHALL NOT be filtered. Changes SHALL apply at once and persist.

#### Scenario: Tasks by Home and Work
- **GIVEN** tasks due today in Home, Work and Shopping, and one with no category
- **WHEN** Tasks is set to Home and Work
- **THEN** today's entries list the Home and Work tasks only, and events in Shopping still appear

#### Scenario: Contacts by Work only
- **GIVEN** contacts Ann (Work) and Bob (Home) were added today
- **WHEN** Contacts is set to Work
- **THEN** today's entries list Ann and not Bob

#### Scenario: Birthday of a filtered-out contact
- **GIVEN** Contacts is set to Work and Bob (Home) has a birthday tomorrow
- **WHEN** tomorrow's page is shown
- **THEN** Bob's birthday is not listed

#### Scenario: None shows uncategorised
- **GIVEN** Notes is set to None only
- **WHEN** a note with no category and a note in Work were edited today
- **THEN** today's entries list the note with no category only

#### Scenario: Ticked category deleted
- **GIVEN** Notes is set to Work only
- **WHEN** the Work category no longer exists
- **THEN** every note is listed again

### Requirement: Returning to now
Now, the Agenda slot in the strip and the Agenda button action SHALL return to the page holding the current time, read again for that time.

#### Scenario: Back to now
- **GIVEN** the Agenda shows a page three days ahead
- **WHEN** Agenda is tapped in the strip
- **THEN** the page holding now is shown

### Requirement: Entries open their record
Tapping an entry SHALL open its record (or, for reading, the book), and Back SHALL return to the same Agenda page (on another day, the page holding now).

#### Scenario: Open and return
- **GIVEN** the Agenda shows a page of next Saturday
- **WHEN** an event is opened and Back is pressed
- **THEN** the same page is shown again

### Requirement: Agenda pages appear quickly
Each day SHALL be read only when a page reaches it, without loading the whole reach, so moving one page takes no longer than any other list page.

#### Scenario: Paging ahead
- **GIVEN** several repeating events
- **WHEN** the user taps the right arrow seven times
- **THEN** each page appears as quickly as the first
