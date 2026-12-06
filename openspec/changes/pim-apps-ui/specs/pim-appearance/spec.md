# Spec Delta

## Purpose

Defines how CrossPDA looks and how it suits fingers on e-ink: a simple,
Palm-inspired layout with finger-sized targets, a user density setting, and a
user setting for how the screen clears ghosting.

## ADDED Requirements

### Requirement: Palm-inspired screen layout
Every PIM screen SHALL have the same layout: a title tab at top left, the notebook picker at top right, the screen's content separated by ruled lines, an action bar of that screen's main actions, and the app strip at the bottom. Screens SHALL use black and white only. The design SHALL NOT use Palm's own fonts, icons or artwork.

#### Scenario: Same layout in every app
- **WHEN** Notes, Tasks, Calendar and Contacts are opened in turn
- **THEN** each shows its title tab top left, notebook top right, and action bar and app strip at the bottom in the same places

### Requirement: Fixed screen frame
In portrait, the title tab row SHALL be 56 px tall, the action bar 64 px and the app strip 64 px, in the same place on every PIM screen; the content area SHALL use the rest. An action bar SHALL hold at most four actions.

#### Scenario: Content area
- **WHEN** any PIM screen is shown in portrait
- **THEN** the content area is 616 px tall between the title row and the action bar

### Requirement: Density is a user setting
Lists SHALL offer three densities: Small (48 px rows, about 5 mm), Medium (64 px rows, about 7 mm) and Large (80 px rows, about 9 mm). Medium SHALL be the default. Every PIM screen SHALL work at all three without overlapping or clipped text.

#### Scenario: Changing density
- **WHEN** density is changed from Medium to Large
- **THEN** every PIM list shows fewer, taller rows and nothing overlaps

### Requirement: Touch targets are finger-sized
Every tappable control SHALL have a touch area at least 48 px in each direction, even when it is drawn smaller. A task's tick box SHALL respond to taps anywhere in the left part of its row.

#### Scenario: Ticking a task
- **WHEN** a finger taps beside, not on, a task's tick box within the left part of the row
- **THEN** the task is ticked and its detail view does not open

### Requirement: Ghosting refresh is a user setting
The user SHALL choose when PIM screens do a full (flashing) refresh: on app switch (default), every N screen changes, or only when asked. Other redraws SHALL use fast refresh.

#### Scenario: Default
- **GIVEN** the refresh setting is on app switch
- **WHEN** the user moves from Tasks to Calendar
- **THEN** one full refresh happens, and changes within Calendar use fast refresh

### Requirement: Date and time formats are user settings
The user SHALL choose 24-hour or 12-hour time, the first day of the week, and the date order. The defaults SHALL be 24-hour time, weeks starting on Monday, and day-month-year order (for example "Sat 6 Dec"). Every PIM screen SHALL follow these settings.

#### Scenario: Defaults
- **WHEN** the week view is shown for the first time
- **THEN** it starts on Monday and shows times such as 13:00
