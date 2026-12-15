# Spec Delta

## Purpose

Defines how CrossPDA looks and how it suits fingers on e-ink: a simple,
Palm-inspired layout with finger-sized targets, a user density setting, and a
user setting for how the screen clears ghosting.

## ADDED Requirements

### Requirement: Palm-inspired screen layout
Every PIM screen SHALL have the same layout: a title tab at top left, the notebook picker (in Tasks, the category filter; in Calendar, the Events / Tasks switch) at top right, the screen's content separated by ruled lines, an action bar of that screen's main actions, and the app strip at the bottom. Screens SHALL use black and white only. The design SHALL NOT use Palm's own fonts, icons or artwork.

#### Scenario: Same layout in every app
- **WHEN** Notes, Tasks, Calendar and Contacts are opened in turn
- **THEN** each shows its title tab top left, notebook top right, and action bar and app strip at the bottom in the same places

### Requirement: Fixed screen frame
In portrait, the status strip SHALL be 32 px tall, the title tab row below it 56 px, the action bar 64 px and the app strip 64 px, in the same place on every PIM screen; the content area SHALL use the rest. An action bar SHALL hold at most four actions, the first being Back.

#### Scenario: Content area
- **WHEN** any PIM screen is shown in portrait
- **THEN** the content area is 584 px tall between the title row and the action bar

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

#### Scenario: Contacts index
- **WHEN** the Contacts list is shown in portrait
- **THEN** its index has 13 cells (AB to WX, then YZ#), each at least 48 px high

### Requirement: Ghosting refresh is a user setting
The user SHALL choose when PIM screens do a cleaning (flashing) refresh: on app switch (default), every N screen changes, or only when asked. Other redraws SHALL use fast refresh, except that after an hour of status strip updates the next screen redraw also cleans, unless the setting is only when asked.

#### Scenario: Default
- **GIVEN** the refresh setting is on app switch
- **WHEN** the user moves from Tasks to Calendar
- **THEN** one cleaning refresh happens, and changes within Calendar use fast refresh

### Requirement: Date and time formats are user settings
The user SHALL choose 24-hour or 12-hour time, the first day of the week, and the date order. The defaults SHALL be 24-hour time, weeks starting on Monday, and day-month-year order (for example "Sat 6 Dec"). Every PIM screen SHALL follow these settings. 12-hour or 24-hour time SHALL use CrossPoint's clock format setting, so the device has one switch for it.

#### Scenario: Defaults
- **WHEN** the week view is shown for the first time
- **THEN** it starts on Monday and shows times such as 13:00

### Requirement: Status strip with date, time and battery on every screen
Every CrossPDA screen SHALL show a status strip in its own row above the title row with the date and time (in the user's date and time formats) and the battery level as an icon with a percentage: the date on the left, the time in the centre and the battery on the right, with any marks to the left of the battery. It SHALL be in the same place on every screen and SHALL NOT be possible to turn off on PIM screens; the battery percentage MAY be hidden by CrossPoint's battery percentage setting, leaving the icon.

#### Scenario: Any screen
- **WHEN** Tasks, a note, the Calendar or Settings is shown at 14:32 on Saturday 6 December with the battery at 82%
- **THEN** the strip shows "Sat 6 Dec" on the left, "14:32" in the centre, and the battery icon with 82% on the right

### Requirement: Status marks show only when they apply
The status strip SHALL show a small mark when, and only when: an alarm or timer is set, a sync is waiting or last failed, the device is offline while a network feature is waiting, or private records are shown.

#### Scenario: Timer running
- **GIVEN** a countdown timer is running
- **WHEN** any screen is shown
- **THEN** the strip shows the timer mark, and no mark once the timer ends and is dismissed

### Requirement: Status strip stays current without flashing
The status strip SHALL be updated on every redraw and at least once a minute while the device is awake, using a partial refresh of the strip alone.

#### Scenario: Minute change
- **GIVEN** a note is open at 14:32 and nothing is touched
- **WHEN** the time reaches 14:33
- **THEN** the strip shows 14:33 without a full-screen refresh

### Requirement: One status bar while reading, at the top or bottom
While reading, the book's own status bar SHALL be the only status bar. The user SHALL be able to place it at the bottom (default) or the top of the page. The bar SHALL take its space from the page, so it never covers text. When the bar shows the clock, the time SHALL update every minute even when no page is turned.

#### Scenario: Bar at the top
- **GIVEN** the reading status bar is set to the top
- **WHEN** a book page is shown
- **THEN** the bar's items are shown at the top of the page, above the text, and nothing is shown at the bottom

#### Scenario: Clock without a page turn
- **GIVEN** the reading status bar shows the clock
- **WHEN** a page stays open across a minute change
- **THEN** the time shown changes to the new minute

### Requirement: Tapping the status strip opens the control centre
Tapping the status strip SHALL open the existing control centre (frontlight and quick settings), as in CrossPoint. Taps on the title row below it SHALL NOT open the control centre.

#### Scenario: Frontlight
- **WHEN** the status strip is tapped
- **THEN** the control centre opens
