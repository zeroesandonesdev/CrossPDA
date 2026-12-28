# Spec Delta: hub-app

## ADDED Requirements

### Requirement: The desktop window has an icon bar, menus, a toolbar and a status bar
The desktop app SHALL use a classic desktop-organiser frame (owner, 2026-12-26): an icon bar with Agenda, Calendar, Contacts, Tasks and Notes, then Sync; menus; a toolbar with the common actions and Sync now; and a status bar with the state, the selected item's details, the list position, the sync state and today's date. It SHALL use CrossPDA's own names, icons and colours, and show only fields the record format has.

#### Scenario: Switching apps
- **GIVEN** the desktop app is open on the Agenda
- **WHEN** the Tasks icon is clicked, or `Ctrl+4` is pressed
- **THEN** the Tasks screen is shown and the status bar shows how many tasks are listed

#### Scenario: Sync badge
- **GIVEN** the desktop app is open
- **WHEN** a paired device starts waiting for the computer
- **THEN** the Sync icon shows a badge and the toolbar's Sync now names the device

### Requirement: The menus work from the keyboard
The desktop app's menus SHALL work from the keyboard as desktop menus do (owner, 2026-12-27): Alt or F10 moves to the menu bar, Alt with a menu's underlined letter opens it, the arrow keys move between menus and entries, Enter runs an entry and Esc closes the menu.

#### Scenario: Menus by keyboard
- **GIVEN** the desktop app is open
- **WHEN** the user presses `Alt+F`, then the Down arrow and Enter
- **THEN** the File menu opens and its second entry runs

### Requirement: The app opens on the Agenda unless the user chooses another start screen
The desktop app SHALL open on the Agenda by default. The user SHALL be able to choose Agenda, Calendar, Contacts, Tasks or Notes as the start screen; the choice SHALL be kept on the desktop only and not synced.

#### Scenario: Default start
- **GIVEN** a new installation
- **WHEN** the app starts
- **THEN** the Agenda is shown with the current time in view

#### Scenario: Chosen start screen
- **GIVEN** the start screen is set to Tasks
- **WHEN** the app starts
- **THEN** the Tasks screen is shown

### Requirement: The Agenda is one scrolling timeline
The Agenda SHALL show one continuous timeline of the days in its reach, opening with now in view, each day starting with a date line, with controls to move a day back, return to now and move a day forward. It SHALL list events, birthdays and anniversaries, timed tasks, today's undated tasks under a "now" line, and notes and contacts at the time they were created or edited, each with its time, kind, title and a short detail. Private items SHALL be hidden whenever private items are hidden. Past days SHALL be shown muted. Clock alarms, books read and the weather line SHALL NOT be shown, because they do not sync. Reach and category filters SHALL be desktop settings.

#### Scenario: Now in view
- **GIVEN** events earlier and later today
- **WHEN** the Agenda opens
- **THEN** the "now" line is in view with today's undated tasks under it, earlier entries above and later entries below

#### Scenario: Moving a day
- **GIVEN** the Agenda shows today
- **WHEN** the forward control is used and then Now
- **THEN** the timeline shows tomorrow's date line at the top, then returns to the current time

#### Scenario: Private entry hidden
- **GIVEN** a private event today and private items hidden
- **WHEN** the Agenda is shown
- **THEN** the event is not listed

### Requirement: A single click selects and a double-click opens
In every list, table and timeline, a single click SHALL select an item and show its details in the status bar, with Delete, Copy and the right-click menu acting on the selection; a double-click or Enter SHALL open it (events, tasks and contacts in their edit window, notes in the Notes screen); a task's checkbox SHALL tick the task off at once.

#### Scenario: Selecting without opening
- **GIVEN** the Agenda lists an event
- **WHEN** the event is clicked once
- **THEN** it is selected, its time, place and category show in the status bar, and no window opens

#### Scenario: Ticking off from the Agenda
- **GIVEN** an undated task under the "now" line
- **WHEN** its checkbox is clicked and the copies sync
- **THEN** the task is done on the device too

### Requirement: The look comes from a skin that the user can change without a rebuild
The desktop app SHALL take every colour, font, text size, spacing, corner and icon from the chosen skin. It SHALL offer built-in Light and Dark skins and one that follows the system. It SHALL read user skin files from the skins folder; a skin file SHALL name a built-in base and change only what it lists, and SHALL change the look only, never which panels a screen shows or their arrangement. A skin file that cannot be read SHALL fall back to its base skin with a notice, and a bad value SHALL fall back to the base's value for that setting, so the app always opens.

#### Scenario: User skin changes colours
- **GIVEN** a skin file that changes only the accent colour and the font size
- **WHEN** it is picked in Options
- **THEN** the app shows the new accent and size, with every other colour and size from its base

#### Scenario: Broken skin file
- **GIVEN** the chosen skin file is not valid JSON
- **WHEN** the app starts
- **THEN** it opens with the base skin and the status bar says the skin could not be read

### Requirement: On Windows the app offers a Native skin that follows Windows
On Windows the desktop app SHALL offer a built-in Native skin (owner, 2026-12-27) that uses the system font, the user's Windows accent colour and light or dark setting, Windows 11-style controls, scrollbars and menus, and Windows' modern file dialogs. Native SHALL be used on Windows until the user picks another skin; a picked skin SHALL be kept. A Windows value that cannot be read SHALL fall back to a fixed value without an error.

#### Scenario: Native skin by default on Windows
- **GIVEN** the desktop app has never had a skin picked, on Windows with a green accent colour and dark mode
- **WHEN** the app starts
- **THEN** it opens in the Native skin, dark, with green as the accent colour

#### Scenario: A picked skin is kept
- **GIVEN** the user picked the Light skin in Options
- **WHEN** the app starts on Windows
- **THEN** it opens in the Light skin, and Options still lists Native, Light, Dark, System and the user skins

#### Scenario: Accent change shows on return
- **GIVEN** the app is open in the Native skin
- **WHEN** the user changes the Windows accent colour and switches back to the app
- **THEN** the app shows the new accent colour

### Requirement: On Windows 11 the Native skin shows Mica behind the whole window
In the Native skin on Windows 11 the desktop app SHALL show the Mica material behind the whole window with its own title bar (owner, 2026-12-27). The title bar SHALL keep Windows' dragging, double-click to maximise, snapping, Snap Layouts, resizing and system menu. Where Mica cannot be used, or when the user turns it off in Options, the window SHALL be a normal window in the Native skin's solid colours.

#### Scenario: Mica window with Snap Layouts
- **GIVEN** the app is open in the Native skin on Windows 11 with transparency effects on
- **WHEN** the user hovers over the title bar's maximise button
- **THEN** the window shows Mica behind its content and Windows offers Snap Layouts

#### Scenario: Normal window without Mica
- **GIVEN** transparency effects are off in Windows, or Mica is turned off in the app's options
- **WHEN** the app starts in the Native skin
- **THEN** it opens in a normal window with Windows' own title bar and the Native skin's solid colours

### Requirement: The Calendar day view shows small months and a side list
The Calendar SHALL offer Day, Week, Month and Year views, Year being desktop-only, and SHALL keep the device's Events / Tasks switch. The Day view SHALL show an all-day row and an hour grid with the day's events, two small months with days that have items marked, and a list switchable between Tasks (due on the shown day and overdue) and Contacts (all, filtered by Look up), with a category filter. In Week, Month and Year a click SHALL pick a day and a double-click SHALL open it in Day.

#### Scenario: Picking a day
- **GIVEN** the Calendar is in Day view
- **WHEN** a day is clicked in one of the small months
- **THEN** the hour grid shows that day's events, and the Tasks list shows the tasks due that day and the overdue ones

#### Scenario: Year view
- **GIVEN** the Calendar is in Year view
- **WHEN** a day marked as having items is double-clicked
- **THEN** the Day view opens on that day

### Requirement: Tasks are shown in a table with an optional details pane
Tasks SHALL be shown in a table with done, priority, title, due date, category and private columns, subtasks indented under their parent and collapsible, a category filter, the device's Show filter, a sort choice, sorting by column header, and a right-click menu that acts on every selected task where it makes sense. A details pane SHALL be shown by default; the user SHALL be able to turn it off and the choice SHALL be remembered.

#### Scenario: Hiding the details pane
- **GIVEN** the Tasks screen with its details pane
- **WHEN** Hide details is chosen and the app is restarted
- **THEN** the Tasks screen opens without the details pane

#### Scenario: Changing the category of several tasks
- **GIVEN** three tasks selected in the table
- **WHEN** Change category is chosen from the right-click menu with Home
- **THEN** all three tasks have the Home category

### Requirement: Contacts are shown in a sortable table with an alphabet strip
Contacts SHALL be shown in a table with name (last name first), primary (the first phone, or the first email when there is no phone) and category, sortable by any column in either direction, with a Look up field, a category filter and an optional details pane like the Tasks one. An alphabet strip beside the table SHALL jump to the first listed contact starting with the chosen letter, or group of letters when the window is too short for every letter, greying letters with no contact and switching back to the name sort when another column is sorted. Typing letters while the table has focus SHALL jump the same way.

#### Scenario: Jumping with the alphabet strip
- **GIVEN** all contacts listed, sorted by name
- **WHEN** S is clicked in the alphabet strip
- **THEN** the first contact whose last name starts with S is selected and scrolled into view

#### Scenario: Strip while sorted by category
- **GIVEN** the contacts are sorted by category
- **WHEN** a letter is clicked in the alphabet strip
- **THEN** the table is sorted by name again and the first contact with that letter is selected

#### Scenario: Making a phone primary
- **GIVEN** a contact whose first phone is Work and second is Mobile
- **WHEN** Mobile is made primary in the edit window and the copies sync
- **THEN** the table shows Mobile as primary and the device lists Mobile first

### Requirement: Notes use three columns and can be read rendered
Notes SHALL show three columns: a notebook tree (all notes first, then the store's nested notebooks), the notes of the selected notebook and the notebooks below it, and the selected note. The note SHALL open in Edit, showing editable Markdown, and SHALL offer a View that renders the Markdown (bold as bold, headings, lists, checkboxes, links and attachment links). Checkboxes ticked in View SHALL be saved at once. Notes SHALL be movable to another notebook by dragging them onto it.

#### Scenario: Rendered view
- **GIVEN** a note whose body contains `**boiler**`
- **WHEN** the note is switched to View
- **THEN** the word boiler is shown in bold without the asterisks

#### Scenario: Ticking a checkbox in View
- **GIVEN** a note in View with an unticked checkbox
- **WHEN** the checkbox is clicked and the copies sync
- **THEN** the note on the device shows the item ticked and the rest of the body unchanged

#### Scenario: Opens in Edit
- **GIVEN** the Notes screen
- **WHEN** a note is selected
- **THEN** it is shown in Edit

### Requirement: Events, tasks and contacts edit in a window
Events, tasks and contacts SHALL open in an edit window with OK and Cancel; notes SHALL edit in place. OK SHALL save only the fields changed since the window opened, with the same sync safety as the other editors: short fields are newest-wins, and a body changed by a sync while the window was open keeps the synced text with the typed text kept in a conflict note. Closing a window with changes SHALL ask whether to save them.

#### Scenario: Cancel keeps the item unchanged
- **GIVEN** a contact's edit window with a changed phone number
- **WHEN** Cancel is chosen
- **THEN** nothing is saved and the contact is unchanged

#### Scenario: A sync changes the contact while its window is open
- **GIVEN** a contact's edit window is open and its job title has been changed
- **WHEN** a sync brings a new company for the same contact and then OK is chosen
- **THEN** the contact keeps the synced company and the typed job title

### Requirement: Item edit windows are centred dialog cards
The task, event and contact edit windows SHALL be centred dialog cards about 640 dp wide over the dimmed screen (owner, 2026-12-27): the item's type and title at the top, its tabs under them, the fields in labelled groups with one aligned label column, and a footer with Move to Trash on the left and Cancel and Save on the right. Only the body SHALL scroll. Classic skins SHALL keep the same structure with square corners.

#### Scenario: Subtasks are not cut off
- **GIVEN** a task with twelve subtasks
- **WHEN** its window is opened in a 1280 x 800 window
- **THEN** the window is a centred card, the last subtask can be reached by scrolling the card's body, and Cancel and Save stay visible

#### Scenario: A new task can be saved without a title
- **GIVEN** New task was chosen
- **WHEN** the window opens and Save is clicked with the title left empty
- **THEN** the title box had the focus, there was no Move to Trash, and the task is saved as "(untitled)"

#### Scenario: Same structure in a Classic skin
- **GIVEN** the Light skin is chosen
- **WHEN** a task's window is opened
- **THEN** it has the same header, tabs, groups and footer as in Native, drawn with square corners

### Requirement: Item edit windows use pickers instead of rows of buttons
In the item edit windows, dates SHALL be typed or picked from a small month, with Today, Tomorrow, Week today and No date as quick choices. Priority SHALL be a segmented control. Repeat SHALL be a dropdown; Every week SHALL show weekday toggles, starting with the due date's weekday. Subtasks SHALL be a checklist with Add subtask; its ticks and new rows SHALL be kept until Save, discarded by Cancel, and counted as unsaved changes.

#### Scenario: Weekly on chosen days
- **GIVEN** a task due Tuesday 30 December 2026 is open
- **WHEN** Every week is chosen in the Repeat dropdown and Thu is turned on
- **THEN** the weekday chips show Tue and Thu on, and Save stores the task repeating on Tuesdays and Thursdays

#### Scenario: Subtask changes wait for Save
- **GIVEN** a task's window is open
- **WHEN** one subtask is ticked, "Order posts" is added with Add subtask, and Cancel is clicked
- **THEN** no subtask is ticked and no subtask is added in the store

#### Scenario: A subtask tick counts as a change
- **GIVEN** a task's window is open with nothing changed
- **WHEN** one subtask is ticked and Esc is pressed
- **THEN** the window asks Save, Discard or Keep editing

### Requirement: Item edit windows work from the keyboard
When an item edit window opens, its title SHALL have the focus. Ctrl+Enter SHALL save. Esc SHALL close the window when nothing changed and ask Save, Discard or Keep editing when something did. A problem found on Save SHALL be shown at its field.

#### Scenario: Saving from the keyboard
- **GIVEN** a task's window is open with the priority changed
- **WHEN** the user presses `Ctrl+Enter` while typing in the Note tab
- **THEN** the task is saved with the new priority and the window closes

#### Scenario: A bad date is shown at its field
- **GIVEN** a task's window is open
- **WHEN** the due date "2026-13-40" is typed and Save is clicked
- **THEN** nothing is saved, the Task tab is shown, and "Type the due date as YYYY-MM-DD" is shown under the Due field, which has the focus

#### Scenario: Esc with changes asks first
- **GIVEN** a task's window is open and its title has been changed
- **WHEN** the user presses Esc
- **THEN** the window asks Save, Discard or Keep editing, and Esc again keeps editing

### Requirement: The Notes screen shows the note's details in a strip above the title
The note pane SHALL always show a compact strip above the title (owner, 2026-12-27): the notebook as a dropdown, the tags and links as chips each with a + to add, a private toggle, a More menu, and the made and changed times in small text; the View | Edit switch SHALL sit on the title line. The note's body SHALL fill the rest of the pane's height. Changes in the strip SHALL save at once, as notes do.

#### Scenario: Tall note body
- **GIVEN** a note is selected in a 1280 x 800 window
- **WHEN** the Notes screen is shown in Edit
- **THEN** the notebook, tags, links and private toggle are above the title, and the body below fills the rest of the pane

#### Scenario: Adding a link from the strip
- **GIVEN** a note is selected
- **WHEN** the user clicks "+ Link", chooses New task, types "Buy timber" and presses Enter
- **THEN** a task "Buy timber" is made, linked to the note, and shown as a chip in the strip

### Requirement: The Tasks details pane opens the task's dialog
The Tasks details pane SHALL show the picked task's details in the same groups as its dialog and SHALL offer an Edit... button that opens the dialog.

#### Scenario: Editing from the details pane
- **GIVEN** a task is picked on the Tasks screen with the details pane shown
- **WHEN** the pane's Edit... button is clicked
- **THEN** the task's dialog opens over the dimmed screen

### Requirement: The status bar and toolbar name the waiting device
While a paired device waits for the computer, the toolbar's Sync now SHALL be the accent button and name the device, and the status bar SHALL name it with a waiting mark. While a sync runs, the status bar SHALL name the device it is syncing with. When no device waits, Sync now SHALL be greyed with the hint as its tooltip.

#### Scenario: Device waiting in the frame
- **GIVEN** the X4 Pro waits for the computer and last synced at 09:12
- **WHEN** the desktop window is shown
- **THEN** the toolbar shows "Sync now · X4 Pro waiting" in the accent colour and the status bar shows "X4 Pro waiting · last sync 09:12"

### Requirement: The Calendar's Go to picks a day from a small month
The Calendar's Go to... SHALL open a small month to pick a day, where a date can also be typed.

#### Scenario: Going to a day
- **GIVEN** the Calendar shows Monday 28 December 2026
- **WHEN** the user clicks Go to..., moves to January 2027 and clicks 15
- **THEN** the Calendar shows Friday 15 January 2027 and the small month closes

### Requirement: The Calendar side list is a table
The Calendar's side list SHALL show tasks as a table with done, priority, title and due date (overdue dates in the today colour) and contacts with name and primary phone or email, beside two small months.

#### Scenario: Overdue task in the side list
- **GIVEN** a task due 24 December 2026 is not done
- **WHEN** the Calendar shows 28 December 2026 with the Tasks list
- **THEN** the task is listed with its priority and its due date in the today colour

### Requirement: Pane dividers can be dragged and remember their place
Every divider beside a fixed-width pane SHALL be draggable with a resize cursor between the pane's minimum and maximum width, SHALL return to the default width on double-click, and the width SHALL be kept for the next start.

#### Scenario: Widening the Calendar side panel
- **GIVEN** the Calendar shows the side panel at its default width
- **WHEN** the user drags the divider 60 dp to the left and restarts the app
- **THEN** the side panel is 60 dp wider, and double-clicking the divider returns it to the default

### Requirement: Cut and Paste act on items as Copy does
The toolbar and Edit menu SHALL offer Cut and Paste. Cut SHALL copy the selected items' text and move them to the Trash under the same rules as Delete. Paste SHALL make one task per line in Tasks and one note from the text in Notes. In a text box the keys SHALL keep acting on text.

#### Scenario: Pasting a note
- **GIVEN** the clipboard holds "Shopping" and "- eggs" on two lines and the Notes screen is shown
- **WHEN** Paste is clicked on the toolbar
- **THEN** a note "Shopping" with the body "- eggs" is made in the selected notebook and opened in Edit

### Requirement: Find moves to the screen's search
Ctrl+F, the toolbar's Find and Edit > Find... SHALL move the keyboard to the current screen's search box. Tasks SHALL have a Look up box; the Agenda SHALL open a find bar that jumps between matching rows.

#### Scenario: Finding on the Agenda
- **GIVEN** the Agenda is shown and "Lunch with Mum and Dad" is in the loaded days
- **WHEN** the user presses `Ctrl+F` and types "lunch"
- **THEN** that row is selected and in view, and Esc closes the find bar with the row still selected

### Requirement: The Sync page keeps a sync log
The Sync page SHALL list paired devices with their state (waiting, live, syncing or not connected), last result and a Sync now button each, and SHALL keep a log of the last 100 syncs on the desktop with date, device, how the sync started, records sent and received, conflicts and any error in plain words. Choosing a log entry SHALL list the conflict notes that sync made.

#### Scenario: Log entry after a sync
- **GIVEN** a sync that sent 3 records, received 1 and made one conflict note
- **WHEN** the Sync page is opened
- **THEN** the log's newest entry shows the device, sent 3, received 1 and 1 conflict, and choosing it lists that conflict note

#### Scenario: Log keeps 100 entries
- **GIVEN** the log holds 100 entries
- **WHEN** another sync ends
- **THEN** the oldest entry is dropped and the new one is first

### Requirement: Sync now on the desktop syncs a waiting device
The desktop SHALL show paired devices that are waiting on the Sync page, the toolbar and the status bar, and Sync now SHALL sync them, one after another when several are waiting. When no device is waiting, Sync now SHALL be unavailable and SHALL explain how to make the device wait.

#### Scenario: Desktop-started sync
- **GIVEN** the device is waiting for the computer
- **WHEN** Sync now is clicked on the desktop
- **THEN** the copies sync, both show the result, the sync log records it, and the device waits again

#### Scenario: No device waiting
- **GIVEN** no paired device is waiting
- **WHEN** the pointer rests on Sync now
- **THEN** the desktop says to open Sync on the device and choose Wait for computer

### Requirement: The desktop pushes changes to a connected device automatically
With Sync automatically on (the default), the desktop SHALL start a sync with every paired device that is connected live a few seconds after the last change made on the desktop. With it off, changes SHALL wait for a sync started by hand or by the device.

#### Scenario: Edit reaches a live device
- **GIVEN** a device connected live and Sync automatically on
- **WHEN** a task is edited on the desktop and editing stops
- **THEN** within about ten seconds the change is on the device without pressing Sync now
