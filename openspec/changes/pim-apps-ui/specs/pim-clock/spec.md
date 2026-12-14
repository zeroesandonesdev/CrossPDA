# Spec Delta

## Purpose

Defines the Clock app: world clock, stopwatch, countdown timer and alarm clock,
all silent because the X4 Pro has no speaker or buzzer, notifying on screen and
with the frontlight instead.

## ADDED Requirements

### Requirement: World clock
The Clock app SHALL show local time and date and the time in user-chosen places, each with its difference from local time, correct across daylight-saving changes.

#### Scenario: New York
- **GIVEN** New York is added and local time is 14:32 in London in December
- **WHEN** the world clock is shown
- **THEN** New York shows 09:32, 5 hours behind

### Requirement: Stopwatch keeps counting while asleep
The stopwatch SHALL start, stop, take laps and reset, and SHALL keep counting while the device sleeps, measured from the clock.

#### Scenario: Sleeping during a drill
- **GIVEN** the stopwatch was started at 10:00:00 and the device then slept
- **WHEN** the device is woken at 10:12:30
- **THEN** the stopwatch shows 12:30 and is still running

### Requirement: Countdown timer
The user SHALL be able to set, start, pause and cancel a countdown timer, with recent durations offered for one-tap reuse.

#### Scenario: Half-time
- **WHEN** a 25-minute timer is started from the recent list
- **THEN** it counts down from 25:00

### Requirement: Alarm clock
The user SHALL be able to set alarms with a time, repeat days and a label, and turn each on or off.

#### Scenario: Weekday alarm
- **WHEN** an alarm at 07:00 Monday to Friday is turned on
- **THEN** it is due at 07:00 on the next weekday

### Requirement: Alarms and timers notify on screen
When an alarm or timer is due, the device SHALL wake and show a notice over the current screen with Done and Snooze (or +5 minutes for timers), on any organiser screen, never replacing a popup the user has open, and flash the frontlight if the user has enabled flashing. The notice SHALL stay until dismissed or, after one minute with no interaction, the device SHALL sleep and the notice SHALL appear on the Agenda. One snooze SHALL wait at a time; a new snooze replaces it.

#### Scenario: Missed timer
- **GIVEN** a timer ends while nobody is looking
- **WHEN** the user wakes the device ten minutes later
- **THEN** the Agenda shows the timer ended at its time

### Requirement: Late notices if the device cannot wake itself
If the hardware cannot wake on a timer, due alarms and timers SHALL be shown when the device is next woken, marked with how late they are.

#### Scenario: No timer wake
- **GIVEN** timer wake is unavailable and an alarm was due at 07:00
- **WHEN** the device is woken at 07:20
- **THEN** the alarm notice shows, marked 20 minutes late

### Requirement: Clock screens are titled by function
Each Clock screen SHALL show its function as its title: World clock, Timer, Alarm or Stopwatch.

#### Scenario: Timer title
- **WHEN** the countdown timer is opened
- **THEN** the title reads Timer, not Clock
