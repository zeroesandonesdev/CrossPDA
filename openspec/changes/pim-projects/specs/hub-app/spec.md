# Spec Delta

## Purpose

Adds the hub's Projects screen, the Project dialog, project chips on items,
attachments on notes, and target markers.

## ADDED Requirements

### Requirement: Tasks filtered by project in the hub
The hub's Tasks filter row SHALL have a Project drop-down (after Sort by, so the other filters keep their places), offering All projects, No project and every project by name, with the same rule as the device: a task is shown when it, or any task above it (up to the subtask depth limit), is in the chosen project; No project leaves out those tasks.

#### Scenario: Filtering by project
- **WHEN** Project, Kitchen is chosen in the Tasks filter row
- **THEN** the table lists Kitchen's tasks and their subtasks, still filtered by the chosen category


### Requirement: Projects screen
The hub SHALL have a Projects screen in the rail between Notes and Sync, with the project list on the left (Look up and New project, with no Show filter, because projects have no status) and the chosen project's page on the right. The divider between them SHALL be draggable as other pane dividers are.

#### Scenario: Choosing a project
- **WHEN** "Bathroom renovation" is clicked in the project list
- **THEN** its page shows on the right, starting with its header

### Requirement: Project page
A project page SHALL be one list with no tabs: a header with the name, the start and target dates, Link and Edit..., and the description, with no status, priority or progress bar; then the sections Tasks, Events, Notes and Contacts, each heading with its count, every row with its type's mark (a tick box for a task, the type icon otherwise) and a dividing line. Sections with no items SHALL be left out.

#### Scenario: Opening a member
- **WHEN** a task row is clicked once in the Tasks section
- **THEN** the Task dialog opens for it

#### Scenario: An empty project
- **GIVEN** project "Garden shed" has no members
- **WHEN** its page is shown
- **THEN** it shows the header and "Nothing in this project yet", with no empty sections

### Requirement: Link on a project page
A project page's Link SHALL offer New (Note, Task, Event, Contact) and Existing (a search of tasks, events, notes and contacts), and either SHALL make the item join the project.

#### Scenario: Linking an existing note
- **WHEN** Link, Existing is clicked and note "Tile sizes" is chosen
- **THEN** "Tile sizes" is in the project and listed in its Notes section

#### Scenario: A new task from the project page
- **WHEN** Link, New, Task is clicked and the Task dialog is saved as "Buy grout"
- **THEN** "Buy grout" is in the project and listed in its Tasks section

### Requirement: Project dialog
Making or editing a project SHALL open the Project dialog on the item dialog card, with the tabs Project, Description and Links, and the groups Dates and Organise (tags and private, no notebook). It SHALL have no Status and no Priority. It SHALL save with Save and follow the item dialog rules for Cancel and unsaved changes.

#### Scenario: Target date before start
- **WHEN** a target date before the start date is entered and Save is clicked
- **THEN** the dialog stays open with the problem shown on the target date

### Requirement: Project chips on items
Every task, event, note and contact dialog's Organise group SHALL have a Projects row with a chip per project and "+ Project", which opens a search with New project.... The Notes info strip SHALL show project chips after the link chips. In a dialog the chips SHALL be part of the draft; in the Notes strip they SHALL save at once. Items are added from the project page with Link (Project page).

#### Scenario: Cancel drops a project added in a dialog
- **GIVEN** the Task dialog for "Order tiles" is open
- **WHEN** "+ Project" adds "Kitchen" and Cancel is clicked
- **THEN** "Order tiles" is not in "Kitchen"

### Requirement: Attachments on notes in the hub
A note SHALL show its attachments as a row of chips (name and size) under the info strip, each offering Open, Save a copy..., Rename, Replace... and Remove; Open opens a read-only copy named by the file's title and original extension. Files SHALL be attached with Attach file... or by dropping them on the note, with no size limit.

#### Scenario: Dropping a PDF on a note
- **WHEN** "Quote - tiler.pdf" is dropped on note "Tile sizes"
- **THEN** the note shows an attachment chip "Quote - tiler.pdf 1.2 MB"

### Requirement: Target markers in the hub's Calendar and Agenda
The hub's Agenda and every Calendar view SHALL show target markers (pim-projects) with the all-day items, and double-clicking one SHALL open the project.

#### Scenario: Month view
- **GIVEN** project "Bathroom renovation" has target date 29 January 2027
- **WHEN** the Month view shows January 2027
- **THEN** the cell for 29 January shows "Target: Bathroom renovation"
