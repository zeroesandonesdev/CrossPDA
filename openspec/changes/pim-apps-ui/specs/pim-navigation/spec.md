# Spec Delta

## Purpose

Defines how the user moves around CrossPDA with few buttons: the app strip, the
remappable buttons, the notebook picker used as the category selector, following
links with Back, global search and quick capture.

## ADDED Requirements

### Requirement: Portrait is the main orientation
All PIM screens SHALL work in portrait. Week view, month view and text entry with a Bluetooth keyboard SHALL also offer landscape.

#### Scenario: Default orientation
- **WHEN** any PIM app is opened for the first time
- **THEN** it is shown in portrait

### Requirement: App strip on every PIM screen
Every PIM screen, including Today and the Launcher, SHALL show a strip with five slots: Home, Calendar, Contacts, Tasks and Notes. Home SHALL go to the chosen home screen; the others SHALL open that app's list.

#### Scenario: Home from the strip
- **GIVEN** the home screen is Today and a note is open
- **WHEN** Home is tapped in the strip
- **THEN** Today is shown

#### Scenario: Jumping between apps
- **GIVEN** a contact's detail screen is open
- **WHEN** Tasks is tapped in the strip
- **THEN** the Tasks list opens

### Requirement: Back on every screen
Every PIM screen SHALL have Back as the first action in its action bar. Back SHALL return to the previous screen in the history, at the same position. Where there is no previous screen, Back SHALL be shown greyed and do nothing.

#### Scenario: Back from a note to its list
- **GIVEN** the Notes list is shown and a note is opened from it
- **WHEN** Back is tapped
- **THEN** the Notes list is shown on the same page

#### Scenario: Nothing to go back to
- **GIVEN** the Launcher was reached with Home
- **WHEN** the action bar is shown
- **THEN** Back is greyed

### Requirement: Buttons map to actions chosen by the user
Each of Home, Left and Right SHALL have a tap action and a hold action chosen from a fixed list: Today, Launcher, Calendar, Contacts, Tasks, Notes, Quick note, Continue reading, Library, Previous, Next, Jump to today, Search, Sync and None. Mappings SHALL persist.

#### Scenario: Remapping
- **WHEN** the user maps Left-hold to Quick note
- **THEN** holding Left on any PIM screen opens a new quick note

### Requirement: Book actions for buttons
Continue reading SHALL reopen the book last read at its saved position, or open the library if no book has been read. Library SHALL open CrossPoint's library.

#### Scenario: Hold Right to read
- **GIVEN** Right hold is mapped to Continue reading
- **WHEN** Right is held on any PIM screen
- **THEN** the last book opens where reading stopped

### Requirement: Default button actions
By default, Home tap SHALL go to the chosen home screen and Home hold to the other one (Today or Launcher); because the strip also has Home, the Home key MAY be remapped to anything. Left and Right taps SHALL be Previous and Next: day in Calendar, page in lists, and in a detail screen, page through the body if it is longer than the screen, otherwise the previous or next item.

#### Scenario: Calendar day
- **GIVEN** the Calendar shows Saturday 2 January
- **WHEN** Right is tapped
- **THEN** the Calendar shows Sunday 3 January

#### Scenario: Long note
- **GIVEN** a note's body is three screens long and the first screen is shown
- **WHEN** Right is tapped
- **THEN** the second screen of the same note is shown

### Requirement: Notebook picker selects the category in every app
Each app except Tasks and Calendar SHALL show the current notebook in its title bar (Tasks shows its category filter instead, see `pim-item-screens` "Task categories"; Calendar shows its Events / Tasks switch, see `pim-item-screens` "Calendar shows events or tasks"). Tapping it SHALL open a picker listing All, recent notebooks, pinned notebooks, then the notebook tree one level at a time. Choosing a notebook SHALL include all notebooks below it.

#### Scenario: Deep notebook
- **WHEN** the user browses 02 LIFE, then Technology, then Servers & VPS, and picks VPS
- **THEN** the app shows only items in VPS, using one screen per level with no scrolling within a level

#### Scenario: Recent shortcut
- **GIVEN** Football Coaching was picked recently
- **WHEN** the picker opens
- **THEN** Football Coaching is listed under recent and can be chosen with one tap

### Requirement: New items go to the current notebook
An item created in an app SHALL go into the notebook the app is showing. If the app is showing All, or has no notebook picker (Calendar), it SHALL go into the default notebook.

#### Scenario: Creating inside a filter
- **GIVEN** Tasks is filtered to Football Coaching
- **WHEN** New is tapped and a task is saved
- **THEN** the task is in Football Coaching

### Requirement: One Settings screen
Builds with the organiser SHALL have one Settings screen, in the organiser's layout, listing General, Display, Reader, Controls, Library, Network and Organiser; every section SHALL be shown in the same layout. The Launcher's Settings and the reader's Settings SHALL both open it. Each setting SHALL be in the section of what it affects: the home screen, date order, first weekday and typing in General; the organiser's button actions in Controls beside the reader's; density, full refresh and templates in Organiser.

#### Scenario: From the reader
- **GIVEN** the reader's home screen is shown
- **WHEN** Settings is opened
- **THEN** the same Settings screen as from the Launcher is shown, with Organiser among its sections

#### Scenario: Organiser buttons in Controls
- **WHEN** Controls is opened in Settings
- **THEN** it lists the reader's button settings and Organiser buttons

### Requirement: Following a link and coming back
Opening a linked item from a detail screen SHALL push it onto the screen history, and Back SHALL return to the previous screen at the same position.

#### Scenario: Note from a task and back
- **GIVEN** task "Fix fence" is open with "Fencing ideas" linked
- **WHEN** "Fencing ideas" is opened and then Back is pressed
- **THEN** "Fix fence" is shown again

### Requirement: Global search
A single search SHALL find notes, tasks, events and contacts in which every searched word appears in the title or body, in any order, with results grouped by role. Search SHALL be reachable from the Launcher and a button action.

#### Scenario: Results across apps
- **GIVEN** a note mentioning "gravel" and a task titled "Gravel delivery"
- **WHEN** the user searches "gravel"
- **THEN** both appear, under Notes and Tasks, with title matches first

#### Scenario: Words in any order
- **GIVEN** a note containing "posts for the fence"
- **WHEN** the user searches "fence posts"
- **THEN** the note is found

### Requirement: Quick capture
A Quick note action SHALL open a new, empty note in the default notebook ready for typing, from any PIM screen or from Today.

#### Scenario: Capture to Inbox
- **GIVEN** the default notebook is 01 INBOX
- **WHEN** Quick note is used and some text is typed and saved
- **THEN** a note with that text is in 01 INBOX
