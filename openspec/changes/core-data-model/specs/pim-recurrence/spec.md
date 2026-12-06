# Spec Delta

## Purpose

Defines repeating events and repeating tasks: the Palm-level repeat patterns,
deleting or changing a single occurrence, and how missed occurrences of a
fixed-schedule task are handled. Rules follow a subset of iCalendar so later
calendar sync needs no translation.

## ADDED Requirements

### Requirement: Supported repeat patterns
An event or task MAY have one repeat rule. The supported patterns SHALL be: every N days; every N weeks on one or more chosen weekdays; every N months on a day of the month; every N months on the 1st, 2nd, 3rd or 4th of a chosen weekday; every N years on a date. N SHALL be from 1 to 99.

#### Scenario: Alternate Saturdays
- **GIVEN** an event starting Saturday 2 January 2027 at 13:00 repeating every 2 weeks on Saturday
- **WHEN** occurrences in January 2027 are requested
- **THEN** the occurrences are 2, 16 and 30 January at 13:00

#### Scenario: Second Tuesday of the month
- **GIVEN** an event repeating every month on the 2nd Tuesday, starting January 2027
- **WHEN** occurrences in the first three months of 2027 are requested
- **THEN** the occurrences are 12 January, 9 February and 9 March

#### Scenario: Unsupported pattern is rejected
- **WHEN** a rule for the last Friday of each month is saved
- **THEN** the save fails and the item is unchanged

### Requirement: Repeat rules end on a date or never
A repeat rule SHALL either repeat for ever or until an end date. The end date SHALL be included.

#### Scenario: Until a date
- **GIVEN** a daily event from 1 March until 3 March
- **WHEN** occurrences in March are requested
- **THEN** exactly 1, 2 and 3 March are returned

### Requirement: Repeat rules use iCalendar form
Repeat rules SHALL be stored and exchanged as iCalendar RRULE text using only FREQ, INTERVAL, BYDAY, BYMONTHDAY and UNTIL. A rule using anything else SHALL be rejected when imported.

#### Scenario: Round trip
- **WHEN** a rule "every 2 weeks on Saturday until 31 July 2027" is saved and read back
- **THEN** its text is FREQ=WEEKLY;INTERVAL=2;BYDAY=SA;UNTIL=20270731

### Requirement: Occurrences are worked out for a date range
The store SHALL return the occurrences of repeating events that overlap a requested date range, each with its date and times, without storing occurrences one by one. Multi-day events SHALL be returned for every day they overlap.

#### Scenario: Weekly event in a week view
- **GIVEN** a weekly Saturday event
- **WHEN** occurrences for Monday to Sunday of one week are requested
- **THEN** exactly one occurrence, on that Saturday, is returned

### Requirement: Deleting one occurrence
Deleting a single occurrence of a repeating event SHALL exclude that date from the series. Other occurrences SHALL be unchanged.

#### Scenario: Training cancelled once
- **GIVEN** weekly Saturday training
- **WHEN** the occurrence on 16 January is deleted
- **THEN** occurrences for January omit 16 January and include the other Saturdays

### Requirement: Changing one occurrence
Changing a single occurrence SHALL create a separate event item for it, linked to the series as a changed occurrence and recording the original date. That date SHALL no longer produce an occurrence from the series. Deleting the series SHALL also delete its changed occurrences.

#### Scenario: Training moved once
- **GIVEN** weekly Saturday training at 13:00
- **WHEN** the 16 January occurrence is changed to 15:00
- **THEN** 16 January shows one training at 15:00 and other Saturdays still show 13:00

#### Scenario: Deleting the series
- **GIVEN** the series has a changed occurrence on 16 January
- **WHEN** the series is deleted
- **THEN** neither the series nor the 16 January item exists

### Requirement: Repeating tasks follow a fixed schedule
A repeating task SHALL be due on the dates its rule produces, whether or not earlier occurrences were completed. The store SHALL remember the latest occurrence date that has been completed or skipped.

#### Scenario: Next due date after completion
- **GIVEN** "Bins" repeats every Tuesday and is due Tuesday 5 January
- **WHEN** it is completed on Monday 4 January
- **THEN** its next due occurrence is Tuesday 12 January

### Requirement: Only the latest missed occurrence is reported
For a repeating task, the store SHALL report at most one missed occurrence: the latest due date before today that is after the last completed or skipped one. It SHALL also report the next occurrence due today or later. Completing or skipping the missed occurrence SHALL also discard earlier ones.

#### Scenario: Three weeks away
- **GIVEN** "Bins" every Tuesday, last completed Tuesday 29 December 2026, and today is Thursday 21 January 2027
- **WHEN** the task is queried
- **THEN** the missed occurrence is 19 January, the next is 26 January, and 5 and 12 January are not reported

#### Scenario: Skipping
- **GIVEN** the missed occurrence is 19 January
- **WHEN** it is skipped
- **THEN** no missed occurrence is reported and the next is 26 January
