# Spec Delta

## Purpose

Adds the hub's Projects screen, the Project dialog, project chips on items,
attachments on notes, and target markers.

## ADDED Requirements

### Requirement: Tasks filtered by project in the hub
The hub's Tasks filter row SHALL have a Project drop-down beside Category, offering All projects, No project and every project by name, with the same rule as the device: a task is shown when it, or the task it is a subtask of, is in the chosen project.

#### Scenario: Filtering by project
- **WHEN** Project, Kitchen is chosen in the Tasks filter row
- **THEN** the table lists Kitchen's tasks and their subtasks, still filtered by the chosen category


### Requirement: Projects screen
The hub SHALL have a Projects screen in the rail between Notes and Sync, with the project list on the left (Look up, Show: Open, All, Done, and New project) and the chosen project's page on the right. The divider between them SHALL be draggable as other pane dividers are.

#### Scenario: Choosing a project
- **WHEN** "Bathroom renovation" is clicked in the project list
- **THEN** its page shows on the right with the Overview tab

### Requirement: Project page
A project page SHALL show a header with the name, status, priority, target date and Edit..., and no progress bar. Under it SHALL be the tabs Overview, Tasks, Events, Notes and Contacts. The Overview SHALL show a card per group and one for the description, each with a count, up to five rows, Show all and Add.

#### Scenario: Show all
- **WHEN** Show all is clicked on the Notes card
- **THEN** the Notes tab opens

#### Scenario: Opening a member
- **WHEN** a task row is double-clicked on the Open tasks card
- **THEN** the Task dialog opens for it

### Requirement: Project dialog
Making or editing a project SHALL open the Project dialog on the item dialog card, with the tabs Project, Description and Links, and the groups Status, Priority (High, Medium, Low), Dates and Organise (tags and private, no notebook). It SHALL save with Save and follow the item dialog rules for Cancel and unsaved changes.

#### Scenario: Target date before start
- **WHEN** a target date before the start date is entered and Save is clicked
- **THEN** the dialog stays open with the problem shown on the target date

### Requirement: Project chips on items
Every task, event, note and contact dialog's Organise group SHALL have a Projects row with a chip per project and "+ Project", which opens a search with New project.... The Notes info strip SHALL show project chips after the link chips. In a dialog the chips SHALL be part of the draft; in the Notes strip they SHALL save at once. A project's tabs SHALL offer Add existing..., a search of items of that tab's kind.

#### Scenario: Cancel drops a project added in a dialog
- **GIVEN** the Task dialog for "Order tiles" is open
- **WHEN** "+ Project" adds "Kitchen" and Cancel is clicked
- **THEN** "Order tiles" is not in "Kitchen"

### Requirement: Attachments on notes in the hub
A note SHALL show its attachments as a row of chips (name and size) under the info strip, each offering Open, Save a copy..., Rename and Remove. Files SHALL be attached with Attach file... or by dropping them on the note, with no size limit.

#### Scenario: Dropping a PDF on a note
- **WHEN** "Quote - tiler.pdf" is dropped on note "Tile sizes"
- **THEN** the note shows an attachment chip "Quote - tiler.pdf 1.2 MB"

### Requirement: Target markers in the hub's Calendar and Agenda
The hub's Agenda and every Calendar view SHALL show target markers (pim-projects) with the all-day items, and double-clicking one SHALL open the project.

#### Scenario: Month view
- **GIVEN** project "Bathroom renovation" has target date 29 January 2027 and is not Done
- **WHEN** the Month view shows January 2027
- **THEN** the cell for 29 January shows "Target: Bathroom renovation"
