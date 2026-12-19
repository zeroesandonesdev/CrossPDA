# Spec Delta

## Purpose

Defines how the user moves around CrossPDA with few buttons: the app strip, the
remappable buttons, the notebook picker and the category filters, following
links with Back, global search and quick capture.

## ADDED Requirements

### Requirement: Portrait is the main orientation
All PIM screens SHALL work in portrait. Week view, month view and text entry with a Bluetooth keyboard SHALL also offer landscape.

#### Scenario: Default orientation
- **WHEN** any PIM app is opened for the first time
- **THEN** it is shown in portrait

### Requirement: App strip on every PIM screen
Every PIM screen, including the Agenda and the Launcher, SHALL show a strip with five slots: Agenda, Calendar, Contacts, Tasks and Notes (owner, 2026-12-14: Today renamed Agenda). Agenda SHALL open today's Agenda page; the others SHALL open that app's list. Home is the device's Home button, not a strip slot. The five labels SHALL be equally spaced across the strip on every screen that shows it, each centred in its own tap area, at the same height everywhere (owner, 2026-12-19); if the labels are too long for that, the slots SHALL be equal.

#### Scenario: Labels equally spaced
- **WHEN** any screen with the app strip is shown (organiser apps, the reading bar, Files, Font)
- **THEN** the gaps between neighbouring labels are the same width, each label's tap area and current-app highlight are centred on it, and the labels sit at the same height on every screen

#### Scenario: Agenda from the strip
- **GIVEN** a note is open
- **WHEN** Agenda is tapped in the strip
- **THEN** today's Agenda page is shown

#### Scenario: Jumping between apps
- **GIVEN** a contact's detail screen is open
- **WHEN** Tasks is tapped in the strip
- **THEN** the Tasks list opens

### Requirement: Back on every screen
Every PIM screen except the Launcher SHALL have Back as the first action in its action bar, always in the left quarter of the bar, also when it is the only action; the other actions SHALL share the remaining three quarters equally. The Back row at the bottom of settings screens SHALL also put Back in its left quarter. Back SHALL return to the previous screen in the history, at the same position. The Launcher is the root of the history: it has no Back action, and a Back gesture or button there does nothing.

#### Scenario: Back on the left
- **GIVEN** a screen whose action bar has only Back
- **WHEN** it is shown
- **THEN** Back is in the left quarter of the action bar, where it is on every other screen

#### Scenario: Back from a note to its list
- **GIVEN** the Notes list is shown and a note is opened from it
- **WHEN** Back is tapped
- **THEN** the Notes list is shown on the same page

#### Scenario: Back to the Launcher
- **GIVEN** the Agenda was opened from the app strip
- **WHEN** Back is tapped
- **THEN** the Launcher is shown

### Requirement: Buttons map to actions chosen by the user
Each button gesture SHALL have an action chosen from the fixed lists in design D40: Home tap, double tap and long press; Left and Right tap and hold; the Power button's short and double click. Screen gestures SHALL be On or Off, with Next and Previous page each set to Tap, Swipe, Tap or swipe, or None. Choices SHALL persist.

#### Scenario: Remapping
- **WHEN** the user sets Left hold to New note
- **THEN** holding Left on any PIM screen opens a new note

#### Scenario: Double tap
- **WHEN** the user sets Home double tap to Toggle frontlight
- **THEN** a quick double tap on Home turns the frontlight on or off

#### Scenario: Dropped action
- **GIVEN** older firmware saved Left hold as Jump to today, which the D40 lists no longer offer
- **WHEN** Left is held on a PIM screen
- **THEN** it does what Left hold does by default (nothing), and its row shows None

### Requirement: Book actions for buttons
Open Reader SHALL reopen the book last read at its saved position, or open the Library if no book has been read. On X4 Pro builds the Library is the one in `pim-books`.

#### Scenario: Hold Right to read
- **GIVEN** Right hold is mapped to Open Reader
- **WHEN** Right is held on any PIM screen
- **THEN** the last book opens where reading stopped

### Requirement: Default button actions
By default, Home tap SHALL go to the Launcher and Home hold to the Agenda; both MAY be remapped. Left and Right taps SHALL be Previous and Next: day in Calendar, page in lists, and in a detail screen, page through the body if it is longer than the screen, otherwise the previous or next item.

#### Scenario: Calendar day
- **GIVEN** the Calendar shows Saturday 2 January
- **WHEN** Right is tapped
- **THEN** the Calendar shows Sunday 3 January

#### Scenario: Long note
- **GIVEN** a note's body is three screens long and the first screen is shown
- **WHEN** Right is tapped
- **THEN** the second screen of the same note is shown

### Requirement: Notebooks button and category filter
Notes SHALL have a Notebooks button at the left of its title bar, opening the notebook picker (All, recent and pinned notebooks, then the tree one level at a time; a notebook includes all notebooks below it), and the category filter at the right. Tasks and Contacts SHALL show the category filter; Calendar its Events / Tasks switch.

#### Scenario: Deep notebook
- **WHEN** the user taps Notebooks, browses 02 LIFE, then Technology, then Servers & VPS, and picks VPS
- **THEN** Notes shows only notes in VPS, using one screen per level with no scrolling within a level

#### Scenario: Notes by category
- **GIVEN** two notes have the category "House"
- **WHEN** House is chosen in the filter at the right of the Notes title bar
- **THEN** only those two notes are listed

### Requirement: New items go to the current notebook and category
A note created in Notes SHALL go into the notebook Notes is showing, or the default notebook when it shows All; other new items SHALL go into the default notebook. A new item SHALL take the category its list is filtered to.

#### Scenario: Creating inside a filter
- **GIVEN** Tasks is filtered to the category Football
- **WHEN** New is tapped and a task is saved
- **THEN** the task has the category Football

### Requirement: One Settings screen
Builds with the organiser SHALL have one Settings screen, in the organiser's layout, listing System, Device Display, Reader, Controls, Library, Organiser, Weather, Security and Connectivity, with each setting where design D40 puts it. The Launcher's Settings and the reader's Settings SHALL both open it. The Agenda's options SHALL be a fixed list that does not reorder when one is turned off.

#### Scenario: From the reader
- **GIVEN** the reader's home screen is shown
- **WHEN** Settings is opened
- **THEN** the same Settings screen as from the Launcher is shown, with Organiser among its sections

#### Scenario: Button gestures in Controls
- **WHEN** Controls is opened in Settings
- **THEN** it lists Home, Left and Right button gestures, Power button and Screen gestures

#### Scenario: Agenda options stay put
- **GIVEN** Settings, Organiser, Agenda view is open
- **WHEN** Birthdays is turned Off
- **THEN** every option stays in the same place in the list

### Requirement: Settings screens look the same
Every settings screen, including those CrossPoint draws (Language, Clock, Check for updates, Home button gestures, CrossPoint sync), SHALL use the organiser's font and have a Back row at the bottom, with no "<" at the top.

#### Scenario: Language
- **WHEN** Settings, System, Language is opened
- **THEN** it uses the same font as the other settings and has Back at the bottom

### Requirement: Long screens page with Previous and Next
Every screen whose content runs over SHALL offer Previous and Next to page through it.

#### Scenario: Long category list
- **GIVEN** a list longer than the screen
- **WHEN** Next is tapped
- **THEN** the next page of the list is shown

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
A New note action, offered for the Left and Right buttons' tap and hold, SHALL open a new, empty note in the default notebook ready for typing, from any PIM screen.

#### Scenario: Capture to Inbox
- **GIVEN** the default notebook is 01 INBOX and Left hold is set to New note
- **WHEN** Left is held, some text is typed and saved
- **THEN** a note with that text is in 01 INBOX

### Requirement: Moving files
On X4 Pro builds the file manager SHALL be able to move a file to another folder, chosen by browsing folders, keeping the book's reading position, bookmarks and highlights. A file SHALL never overwrite one of the same name in the target.

#### Scenario: Into a folder
- **WHEN** "Welcome.epub" is long-pressed, Move is chosen, the folder "Archive" is opened and Move here is tapped
- **THEN** it is in "Archive", no longer where it was, and opens at the page it was left at

#### Scenario: Name already taken
- **GIVEN** "Archive" already holds a file "Welcome.epub"
- **WHEN** another "Welcome.epub" is moved to "Archive"
- **THEN** a message says the name is taken, and both files stay where they were

### Requirement: Copying files
On X4 Pro builds the file manager's long-press menu SHALL offer Copy for a file. Copy SHALL choose a folder as Move does, with a Copy here row that is also allowed in the file's own folder, and copy the file alone there: the copy is a new book with no reading position, bookmarks or highlights. A copy SHALL never overwrite: when the name is taken, the copy SHALL be named "name (2).ext", then "(3)" and so on. A failed copy SHALL leave no partial file and say so.

#### Scenario: Copying a file
- **WHEN** "Welcome.epub" is long-pressed, Copy is chosen, the folder "Archive" is opened and Copy here is tapped
- **THEN** "Archive" holds "Welcome.epub" and the original is still where it was

#### Scenario: Copy into the same folder
- **WHEN** "Welcome.epub" is copied into its own folder
- **THEN** the folder holds "Welcome.epub" and "Welcome (2).epub"

### Requirement: Files in the organiser look
On X4 Pro builds the file manager, and the folder chooser for Move and Copy, SHALL have the organiser's bottom: a Back row with Back in its left quarter, above the app strip, and no back button in the header. Back SHALL go up one folder, and at the top folder leave the file manager (the chooser: cancel). Tapping an app in the strip SHALL open that app.

#### Scenario: Files bottom
- **WHEN** Files is opened from the Launcher
- **THEN** the header has no back button, a Back row is at the bottom left above the app strip, and Back in a folder goes up to its parent
