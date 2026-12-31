# Spec Delta

## Purpose

Adds the device's Projects list, Project view and New project screen, the
Projects row on item views, and target markers in the Calendar.

## ADDED Requirements

### Requirement: Tasks filtered by project
The Tasks list's Show... SHALL have a Project row offering All projects (the default), No project and every project by name. With a project chosen, the list SHALL show only tasks that are in the project or are subtasks of a task in it, combined with the title bar's category filter, and the title SHALL show the category label and the project name. A task made with New while a project is chosen SHALL join that project.

#### Scenario: Category and project together
- **GIVEN** tasks "Order tiles" (category Work, in project Kitchen), "Paint door" (category Home, in Kitchen) and "Send invoice" (category Work, no project)
- **WHEN** Work is chosen in the title bar and Show..., Project, Kitchen is chosen
- **THEN** only "Order tiles" is listed, and the title reads "Work · Kitchen"

#### Scenario: Subtasks follow their parent
- **GIVEN** task "Order tiles" is in Kitchen and has subtask "Measure floor", which is in no project
- **WHEN** the Tasks list is filtered to Kitchen
- **THEN** "Measure floor" is listed with "Order tiles"

#### Scenario: No project
- **WHEN** Show..., Project, No project is chosen
- **THEN** "Send invoice" is listed and "Order tiles" is not


### Requirement: Projects list
The Projects list SHALL show one row per project: its name, then its target date, or "No target". With no projects it SHALL say "No projects yet". It SHALL use the action bar Back, New and Search, with no Show... filter, because projects have no status. Rows SHALL be sorted by target date, projects without one last, then by name. Every project not in the trash SHALL be listed until it is deleted.

#### Scenario: Every project is listed
- **GIVEN** projects "Bathroom" (target 29 January 2027), "Kitchen" (no target) and "Old flat" (target 3 March 2026)
- **WHEN** the Projects list opens
- **THEN** it lists "Old flat", "Bathroom", then "Kitchen" with "No target"

### Requirement: New project
New in the Projects list SHALL ask for the project's title and then open the new project's view, with no dates. Its other fields SHALL be set through Details.

#### Scenario: Making a project on the device
- **WHEN** New is tapped in the Projects list and "Garden shed" is typed
- **THEN** the Project view of "Garden shed" opens and it is listed in the Projects list

### Requirement: Project view is one list
The Project view SHALL be laid out as the other record views, with no tabs, and SHALL use the record action bar Back, Link, Delete and Details. Its first page SHALL start with a header: the project's name (a tap renames it), its start and target dates (a tap changes them) and its description. Then SHALL come the sections Tasks, Events, Notes and Contacts, in that order. Sections with no items SHALL be left out.

#### Scenario: Empty sections are left out
- **GIVEN** a project holds two notes and nothing else
- **WHEN** the project is shown
- **THEN** only the Notes section is shown, headed "Notes (2)"

#### Scenario: Empty project
- **GIVEN** project "Garden shed" has no members
- **WHEN** its view is shown
- **THEN** it shows the header and "Nothing in this project yet"

### Requirement: Project view rows are clearly marked
Each section heading of the Project view SHALL show the type's icon, the name and the count. Every row SHALL show its type's mark (the tick box for a task, the type icon for an event, note or contact) and SHALL be separated from the next by a dividing line. The Tasks section SHALL list open tasks with their tick boxes and their subtasks nested under them.

#### Scenario: Ticking a task in the project
- **GIVEN** the Tasks section of a project lists open task "Order tiles"
- **WHEN** its tick box is tapped
- **THEN** "Order tiles" is done and leaves the Tasks section, whose count goes down by one

#### Scenario: Rows are clearly marked
- **GIVEN** a project holds task "Order tiles", event "Plumber visit" and note "Tile sizes"
- **WHEN** the project is shown
- **THEN** each row starts with its tick box or type icon and has a dividing line under it, under the headings "Tasks (1)", "Events (1)" and "Notes (1)"

### Requirement: A long Project view pages
A long Project view SHALL page with Left and Right, show the page beside the page arrows and repeat a continuing heading with "(continued)", and a page SHALL NOT end with a heading alone. Left on the first page and Right on the last SHALL open the previous or next project in the Projects list's order.

#### Scenario: Second page
- **GIVEN** a Project view of three pages shows page 1, which ends inside the Tasks section
- **WHEN** Right is tapped
- **THEN** page 2 shows, starting with "Tasks (continued)", and "2/3" shows beside the page arrows

#### Scenario: Past the last page
- **GIVEN** the view of "Bathroom renovation" shows its last page and "Kitchen" is next in the Projects list
- **WHEN** Right is tapped
- **THEN** the view of "Kitchen" opens on its first page

### Requirement: Removing an item from a project
A long press on a row in the Project view SHALL open a popup with Open and Remove from project. Remove from project SHALL ask first, naming the item and the project and saying the item is kept, and SHALL then remove only the membership.

#### Scenario: Removing a task
- **GIVEN** the Tasks section of "Bathroom renovation" lists "Pick grout colour"
- **WHEN** it is long-pressed, Remove from project is chosen and the confirmation is accepted
- **THEN** "Pick grout colour" leaves the project and still exists in Tasks

### Requirement: Deleting a project names what is kept
Delete in the Project view SHALL ask first. The confirmation SHALL say the project goes to the Trash, give the number of tasks, events, notes and contacts it holds, and say they are kept and leave the project only when it is deleted for good.

#### Scenario: Deleting a project
- **GIVEN** "Bathroom renovation" holds 6 tasks, 3 events, 3 notes and 2 contacts
- **WHEN** Delete is tapped and the confirmation is accepted
- **THEN** the project is in the Trash and all 14 items still exist

### Requirement: Link in a project
Link in the Project view SHALL offer New and Existing, as Link does on task, event and note views. New SHALL offer Note, Task, Event and Contact; the new item SHALL be made in the project without asking for a notebook: a task in no notebook, and an event, note or contact in the default notebook. Existing SHALL open the link search with its Notes, Tasks, Events and Contacts tabs, and the chosen item SHALL join the project. The project's own members SHALL NOT be offered.

#### Scenario: New task from a project
- **GIVEN** project "Bathroom renovation" is open
- **WHEN** Link, New, Task is chosen and "Buy grout" is typed
- **THEN** task "Buy grout" is in the project and in no notebook

#### Scenario: New note from a project
- **GIVEN** project "Bathroom renovation" is open and the default notebook is "Inbox"
- **WHEN** Link, New, Note is chosen and "Tile ideas" is typed
- **THEN** note "Tile ideas" is in "Inbox" and in the project

#### Scenario: Adding an existing contact
- **WHEN** Link, Existing is chosen, the Contacts tab is picked and "Dan Hughes" is tapped
- **THEN** "Dan Hughes" is in the project's Contacts section

### Requirement: Project Details
Details in the Project view SHALL offer Title, Start date, Target date, Description, Category, Private and Copy, each saved at once as other Details choices are. It SHALL NOT offer Status or Priority, which projects do not have, nor Move, because projects are in no notebook.

#### Scenario: Setting the target date
- **WHEN** Details, Target date, Other date... is chosen and 2027, Jan, 29 are tapped in the date picker
- **THEN** the project's target date is Friday 29 January 2027

### Requirement: Global search finds projects
Global search SHALL list matching projects in a Projects group after the Contacts group, each with its target date. Tapping one SHALL open the Project view.

#### Scenario: Searching for a project
- **GIVEN** project "Bathroom renovation" and a note mentioning "bathroom"
- **WHEN** the user searches "bathroom"
- **THEN** the note is under Notes and the project is under Projects, after Contacts

### Requirement: Items show their projects
The view of a task, event, note or contact SHALL show a Projects row naming its projects when it is in any; tapping the row SHALL open its project, or with several a list of them to choose from. Details SHALL offer Projects: every project, the item's own first, with tick boxes, and New project....

#### Scenario: Adding a note to a project from the note
- **GIVEN** note "Tile sizes" is in no project
- **WHEN** Details, Projects is chosen and "Bathroom renovation" is ticked
- **THEN** the note's view shows "Projects: Bathroom renovation"

### Requirement: The Calendar shows target markers
Every Calendar view and both Calendar modes SHALL show target markers (pim-projects): a row in the Day view's all-day strip, a line in the Week box after all-day events, and the day marked in the Month view. Tapping a marker SHALL open the project.

#### Scenario: Day view
- **GIVEN** project "Bathroom renovation" has target date Friday 29 January 2027
- **WHEN** the Day view shows 29 January 2027
- **THEN** its all-day strip shows "Target: Bathroom renovation"
