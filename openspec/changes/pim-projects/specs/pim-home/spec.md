# Spec Delta

## Purpose

Adds the Projects app to the device's Launcher and target markers to the
Agenda.

## ADDED Requirements

### Requirement: Projects is a Launcher app
The Launcher SHALL offer a Projects app that opens the Projects list. It SHALL be placed right after Notes, unless the user has already moved or hidden Launcher apps, in which case it SHALL go at the end. It SHALL be shown, hidden and moved in Settings > Launcher like the other apps, and that list SHALL page when its rows don't fit on one screen.

#### Scenario: Opening Projects
- **WHEN** the Projects tile is tapped on the Launcher
- **THEN** the Projects list opens

#### Scenario: Untouched Launcher
- **GIVEN** the user never changed the Launcher order
- **WHEN** firmware with Projects starts
- **THEN** Projects is on page 1, right after Notes

#### Scenario: Rearranged Launcher
- **GIVEN** the user moved Books to the first place
- **WHEN** firmware with Projects starts
- **THEN** the user's order is kept and Projects is last

#### Scenario: More rows than fit
- **WHEN** Settings > Launcher is opened
- **THEN** its rows are on two pages and Projects is in the list

### Requirement: The Agenda shows target markers
The Agenda SHALL show each target marker (pim-projects) in the all-day part of its day, before timed items. Tapping it SHALL open the project.

#### Scenario: Tapping a marker
- **GIVEN** the Agenda shows "Target: Bathroom renovation" on Friday 29 January
- **WHEN** it is tapped
- **THEN** the Project view of "Bathroom renovation" opens
