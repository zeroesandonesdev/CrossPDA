# Spec Delta

## Purpose

Defines the Agenda: one day per page, everything that happened or will happen
that day in time order, from the store, the clock and the reader.

## ADDED Requirements

### Requirement: One day per page, in time order
The Agenda SHALL show one day per page: the date, that day's weather under it, then the day's entries in time order, not grouped by kind, joined by a thin vertical line. Earlier and Later SHALL move one day back or forward. The Agenda SHALL NOT show the battery.

#### Scenario: Today at 11:30
- **GIVEN** it is 11:30 on Sunday 13 December
- **WHEN** the Agenda is opened
- **THEN** it shows "Sun 13 Dec 2026", the weather, then the 8:00 alarm, the 9:00 task, the note made at 10:00, the contact made at 10:30, the book read at 11:00, the floating tasks, the 12:30 event and the 21:00 event, in that order

#### Scenario: Later
- **GIVEN** today's page is shown
- **WHEN** Later is tapped
- **THEN** tomorrow's page is shown, with its weather, its alarm, its timed task and its events in time order

#### Scenario: Earlier
- **GIVEN** today's page is shown
- **WHEN** Earlier is tapped
- **THEN** yesterday's page is shown, with its tasks, notes and contacts made, reading and events in time order

### Requirement: Agenda entries
A day's page SHALL be able to show: alarms (with repeating ones on each day), tasks at their due time, events, birthdays and anniversaries, notes and contacts at the time they were created or edited, and reading at the time a book was read. Today's floating tasks (no time) SHALL be placed at the current time. Undone tasks with no due date SHALL be listed on today's page only, at the current time, after the overdue and dated ones. An event made for a later day SHALL appear only on that day.

#### Scenario: Event made for tomorrow
- **GIVEN** at 10:00 today the user creates an event for tomorrow at 12:00
- **WHEN** today's page is shown
- **THEN** the event is not on it; it is on tomorrow's page at 12:00

#### Scenario: Floating task
- **GIVEN** it is 11:30 and an undone task has no time
- **WHEN** today's page is shown
- **THEN** the task is listed after the 11:00 entries and before the 12:30 event

#### Scenario: Undated task on today
- **GIVEN** it is 11:30 and an undone task has no due date
- **WHEN** today's page is shown
- **THEN** the task is listed at the current time, after the tasks that are due or overdue
- **AND** it is not listed on any other day

### Requirement: Reading sessions are recorded
Opening a book SHALL record the time and the book's title, so the Agenda can show when a book was read.

#### Scenario: Read in the morning
- **GIVEN** the user opened "Persuasion" at 11:00 today
- **WHEN** today's page is shown
- **THEN** it lists reading "Persuasion" at 11:00

### Requirement: What the Agenda shows is configurable
In Settings, Organiser, Agenda view, the user SHALL set how many days back and forward the Agenda reaches (1 to 7 each, or None), which tasks it shows (All, Completed only, Due only), and whether it shows notes created or edited, birthdays and anniversaries, and weather, and from which notebooks (All, or ticked ones). Changes SHALL apply at once and persist.

#### Scenario: Three days back
- **GIVEN** past events are set to 3 days
- **WHEN** the user taps Earlier from today four times
- **THEN** the fourth tap does nothing: the page three days ago is the earliest

#### Scenario: Hide edited notes
- **WHEN** Notes created or edited is turned off
- **THEN** no note entries appear

### Requirement: Agenda by category
In Settings, Organiser, Agenda view, Categories, the user SHALL choose for tasks, events, notes and contacts whether the Agenda shows all of them or only those in ticked categories (None: no category). Entries SHALL be filtered by the kind they are listed as; birthdays and anniversaries SHALL follow contacts. Alarms, reading and weather SHALL NOT be filtered. Changes SHALL apply at once and persist.

#### Scenario: Tasks by Home and Work
- **GIVEN** tasks due today in Home, Work and Shopping, and one with no category
- **WHEN** Tasks is set to Home and Work
- **THEN** today's page lists the Home and Work tasks only, and events in Shopping still appear

#### Scenario: Contacts by Work only
- **GIVEN** contacts Ann (Work) and Bob (Home) were added today
- **WHEN** Contacts is set to Work
- **THEN** today's page lists Ann and not Bob

#### Scenario: Birthday of a filtered-out contact
- **GIVEN** Contacts is set to Work and Bob (Home) has a birthday tomorrow
- **WHEN** tomorrow's page is shown
- **THEN** Bob's birthday is not listed

#### Scenario: None shows uncategorised
- **GIVEN** Notes is set to None only
- **WHEN** a note with no category and a note in Work were edited today
- **THEN** today's page lists the note with no category only

#### Scenario: Ticked category deleted
- **GIVEN** Notes is set to Work only
- **WHEN** the Work category no longer exists
- **THEN** every note is listed again

### Requirement: Returning to today
The Agenda slot in the strip and the Agenda button action SHALL return to today's page.

#### Scenario: Back to today
- **GIVEN** the Agenda shows three days ahead
- **WHEN** Agenda is tapped in the strip
- **THEN** today's page is shown

### Requirement: Entries open their record
Tapping an entry SHALL open its record (or, for reading, the book), and Back SHALL return to the same Agenda page.

#### Scenario: Open and return
- **GIVEN** the Agenda shows next Saturday
- **WHEN** an event is opened and Back is pressed
- **THEN** next Saturday's page is shown again

### Requirement: Agenda pages appear quickly
Each day's page SHALL be worked out when needed, without loading the whole reach, so moving one day takes no longer than any other list page.

#### Scenario: Paging ahead
- **GIVEN** several repeating events
- **WHEN** the user taps Later seven times
- **THEN** each page appears as quickly as the first
