# Spec Delta

## Purpose

Defines the Today timeline: one screen that merges dated things from all four
apps around a "Now" block, with the past above and the future below, paged on
e-ink and configurable by the user.

## ADDED Requirements

### Requirement: Past above, Now in the middle, future below
The timeline SHALL show entries in time order, with the Now block (see `pim-home`) between past and future entries. The Now block SHALL be a page of its own; the next page SHALL start with today's later entries and the previous page SHALL end with today's earlier ones. Entries SHALL be grouped under day headers, and days with no entries SHALL be skipped. Each entry SHALL show an icon for its kind (event, task to do, overdue task, done task, note, birthday, anniversary) and its time or date.

#### Scenario: Opening Today
- **WHEN** Today is opened at 11:40
- **THEN** the Now block is shown, and the next page shows later entries for today, then tomorrow's

#### Scenario: Empty day
- **GIVEN** nothing is on Sunday
- **WHEN** the user pages from Saturday into the future
- **THEN** the next day header shown is Monday

### Requirement: Past entries
Above Now, the timeline SHALL be able to show: events that have ended or started, tasks at the time they were completed, notes at their latest creation or change (one entry per note), and items shared in or sent from book highlights at the time they arrived.

#### Scenario: Busy note
- **GIVEN** "Session plan" was edited five times yesterday
- **WHEN** the past is shown
- **THEN** "Session plan" appears once, at its last edit

#### Scenario: Completed task
- **GIVEN** "Order cones" was completed yesterday at 18:30
- **WHEN** the past is shown
- **THEN** "Order cones" appears under Yesterday at 18:30 marked done

### Requirement: Future entries
Below Now, the timeline SHALL be able to show: events (every occurrence of repeating events within reach), open tasks at their due date (the next occurrence only for repeating tasks), and contacts' birthdays and anniversaries as all-day entries. Tasks with no due date SHALL NOT appear as timeline entries.

#### Scenario: Weekly training
- **GIVEN** weekly Saturday training and a 90-day reach
- **WHEN** the user pages through the future
- **THEN** every Saturday training within 90 days appears

#### Scenario: Undated task
- **GIVEN** an open task with no due date
- **WHEN** the future is shown
- **THEN** it does not appear as an entry

### Requirement: Weather on day headers
When forecasts are available, the headers of the next 7 days SHALL show that day's condition, high and low, and rain chance for the default place, and outdoor events SHALL carry their rain warning.

#### Scenario: Tomorrow's header
- **WHEN** the future is shown and tomorrow has an 80% rain chance
- **THEN** the "Tomorrow" header shows rain 80% with the high and low

### Requirement: What the timeline shows is configurable
The user SHALL be able to turn each kind of past and future entry on or off, turn weather on day headers on or off, and limit the timeline to chosen notebooks. Changes SHALL apply immediately and persist.

#### Scenario: Coaching only
- **WHEN** the timeline is limited to "Football Coaching"
- **THEN** only entries from that notebook and those below it are shown, and the Now block is unchanged

#### Scenario: Hide edited notes
- **WHEN** "Notes created or edited" is turned off
- **THEN** no note entries appear in the past

### Requirement: Reach is a user setting
The user SHALL set how far back and how far ahead the timeline reaches, defaulting to 30 days back and 90 days ahead. Paging SHALL stop at those limits.

#### Scenario: Default reach
- **GIVEN** the default settings
- **WHEN** the user pages into the past
- **THEN** paging stops at entries 30 days ago

### Requirement: Paging and returning to Now
The timeline SHALL move one page at a time towards the past or the future with the Previous and Next actions (Left and Right by default) or a swipe. A Today action in the action bar, the Today slot, and the Jump to today button action SHALL return to the Now block.

#### Scenario: Back to now
- **GIVEN** the user has paged three pages into the past
- **WHEN** Today is tapped
- **THEN** the Now block is shown

### Requirement: Entries open their record
Tapping an entry SHALL open its record, and Back SHALL return to the same place in the timeline.

#### Scenario: Open and return
- **GIVEN** the timeline shows next Saturday
- **WHEN** an event is opened and Back is pressed
- **THEN** the timeline shows next Saturday again

### Requirement: Timeline pages appear quickly
Each page SHALL be worked out when needed, without loading the whole reach, so moving one page takes no longer than any other list page.

#### Scenario: Paging far ahead
- **GIVEN** a 365-day reach and several repeating events
- **WHEN** the user pages 10 times into the future
- **THEN** each page appears as quickly as the first
