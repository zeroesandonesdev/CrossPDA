# Spec Delta

## Purpose

Defines projects: items outside notebooks that collect tasks, events, notes
and contacts under one view, with a status, a priority, dates and plain
member counts, and a target date shown on the calendar.

## ADDED Requirements

### Requirement: A project is an item with the project role
A project SHALL be an item with the project role (design D1). It SHALL have a title, a Markdown description (the body), tags and the private flag, and SHALL go to the trash and come back as other items do. The apps SHALL NOT add the project role to an item with another role, nor another role to a project.

#### Scenario: Making a project
- **WHEN** the user makes a project "Bathroom renovation"
- **THEN** an item with only the project role, titled "Bathroom renovation", exists

#### Scenario: A project in the trash comes back
- **GIVEN** project "Bathroom renovation" is moved to the trash
- **WHEN** it is restored
- **THEN** it is a project again with the same members

### Requirement: Projects are in no notebook
A project SHALL be in no notebook: its notebook field SHALL be written as the all-zero ID, and readers SHALL ignore the notebook field of any project. Projects SHALL NOT appear in notebook views, notebook pickers, notebook counts or the Notes, Tasks, Calendar and Contacts lists. They SHALL appear in the Projects app and in global search.

#### Scenario: Not in the Notes list
- **GIVEN** project "Bathroom renovation" exists
- **WHEN** the Notes list is shown for any notebook
- **THEN** the project is not listed and is not counted

#### Scenario: A notebook value written by older firmware
- **GIVEN** older firmware saved project "Garden" with the default notebook in its notebook field
- **WHEN** a new copy shows its notebooks
- **THEN** "Garden" is in no notebook and appears only in the Projects app

### Requirement: Project fields
A project SHALL have a status (Not started, In progress or Done; Not started when not set), a priority (High, Medium or Low; Medium when not set), an optional start date and an optional target date not before the start date. Setting the status to Done SHALL record when; setting it back SHALL clear that time.

#### Scenario: A new project
- **WHEN** a project is made without choosing a status or priority
- **THEN** it is Not started with priority Medium

#### Scenario: Target before start is refused
- **GIVEN** a project starts on 12 January 2027
- **WHEN** its target date is set to 5 January 2027
- **THEN** the change is refused with a message and the target date is unchanged

### Requirement: Items belong to projects through "in project" links
Any task, event, note or contact SHALL be able to belong to any number of projects. Membership SHALL be an "in project" link from the item to the project, at most one per pair. A project SHALL NOT be a member of a project, and a file SHALL NOT be a member of a project.

#### Scenario: One task in two projects
- **GIVEN** projects "Bathroom renovation" and "House sale" exist
- **WHEN** task "Get quotes" is added to both
- **THEN** both projects list "Get quotes", and the task's view lists both projects

#### Scenario: No sub-projects
- **WHEN** project "Garden" is added to project "House sale"
- **THEN** the store refuses it

### Requirement: Membership added on two copies is kept
When two copies add the same item to different projects before they sync, the item SHALL belong to both projects after the sync.

#### Scenario: Added on the device and the hub
- **GIVEN** task "Order tiles" is in no project on either copy
- **WHEN** the device adds it to "Bathroom renovation", the hub adds it to "Kitchen", and they sync
- **THEN** on both copies "Order tiles" is in both projects

### Requirement: Deleting a project keeps its members
Deleting a project for good SHALL remove its memberships and SHALL NOT delete or change any member. Moving a project to the trash SHALL keep its memberships.

#### Scenario: Members stay
- **GIVEN** project "Bathroom renovation" holds task "Fit shower" and note "Tile sizes"
- **WHEN** the project is deleted for good
- **THEN** "Fit shower" and "Tile sizes" still exist and belong to no project

#### Scenario: Restored from the Trash
- **GIVEN** project "Bathroom renovation" holding task "Fit shower" was moved to the Trash
- **WHEN** it is restored
- **THEN** "Fit shower" is in the project again

### Requirement: Projects show counts, not progress
A project SHALL show how many members each group holds, such as "Open tasks (4)". It SHALL NOT show a progress bar, a percentage or "done of total", and SHALL NOT store any count (owner, 2026-12-28).

#### Scenario: Counts in headings
- **GIVEN** a project holds 6 open tasks, 4 done tasks and 2 notes
- **WHEN** its Overview is shown
- **THEN** the headings read "Open tasks (6)" and "Notes (2)", and no progress bar is shown

### Requirement: A project shows its members in groups
A project SHALL show its members in four groups in this order: open tasks (by due date, then priority), events (upcoming first, by next date), notes (newest change first) and contacts (by last name). An item with two roles SHALL appear in each matching group. Only explicit members SHALL be shown.

#### Scenario: A task that is also an event
- **GIVEN** "Plumber visit" is a task and an event and belongs to the project
- **WHEN** the project is shown
- **THEN** "Plumber visit" is in both Open tasks and Events

#### Scenario: A note attached to a member is not a member
- **GIVEN** note "Pipe sizes" is attached to member task "Fit shower" but is not in the project
- **WHEN** the project's notes are shown
- **THEN** "Pipe sizes" is not listed

### Requirement: Private projects and members follow their own flag
A private project SHALL be hidden until the PIN is entered, as other private items are, and so SHALL its target marker. Its members SHALL follow their own private flag. A private member of a shown project SHALL be hidden until the PIN is entered.

#### Scenario: Private note in a project
- **GIVEN** a project holds private note "Budget" and the PIN has not been entered
- **WHEN** the project is shown
- **THEN** "Budget" is not listed and the Notes count leaves it out

### Requirement: A project's target date is marked on its day
A project that is not Done and not in the trash, and has a target date, SHALL show a target marker ("Target:" and its name) on that day in the Agenda and in every Calendar view and mode, on the device and in the hub. Opening the marker SHALL open the project. The marker SHALL NOT be stored as an item.

#### Scenario: Marker in the Agenda
- **GIVEN** project "Bathroom renovation" is In progress with target date Friday 29 January 2027
- **WHEN** the Agenda shows 29 January 2027
- **THEN** it shows "Target: Bathroom renovation" with the all-day items

#### Scenario: A done project has no marker
- **GIVEN** the same project is set to Done
- **WHEN** the Calendar shows 29 January 2027
- **THEN** no target marker is shown

#### Scenario: Moving the target date
- **WHEN** the project's target date is changed to 5 February 2027
- **THEN** the marker shows on 5 February and no longer on 29 January
