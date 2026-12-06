# Spec Delta

## Purpose

Lets the user bring existing contacts, calendars and notes onto the device from
files on the SD card, so CrossPDA is useful before the desktop app and sync
exist.

## ADDED Requirements

### Requirement: Import from files on the SD card
The user SHALL be able to choose files or folders on the SD card to import. Supported sources SHALL be vCard (`.vcf`), iCalendar (`.ics`) and a Joplin "Markdown + Front Matter" export folder. The device SHALL show a summary of what was added, updated and skipped.

#### Scenario: Summary
- **WHEN** a `.vcf` file with 120 contacts is imported
- **THEN** the device reports 120 contacts added

### Requirement: vCard contacts
Each vCard SHALL become a contact item: names, company, job title, labelled phones and emails, address, birthday, anniversary and notes. Fields CrossPDA has no place for SHALL be added to the contact's body as text, not dropped.

#### Scenario: Unsupported field
- **GIVEN** a vCard with a nickname
- **WHEN** it is imported
- **THEN** the contact's body contains the nickname

### Requirement: iCalendar events and tasks
Each VEVENT SHALL become an event item and each VTODO a task item, with title, description, times, all-day, location, alarms and repeat rules. A repeat rule outside CrossPDA's supported patterns SHALL be imported as a single occurrence with the original rule written in the body.

#### Scenario: Unsupported repeat
- **GIVEN** an event repeating on the last Friday of each month
- **WHEN** it is imported
- **THEN** one event is created on its first date, and its body says the repeat rule could not be imported

### Requirement: Joplin Markdown export
A Joplin "Markdown + Front Matter" export SHALL become notes in a matching notebook tree, using front matter for title, times, tags, to-do status, due and completion dates. Attachment files SHALL NOT be imported; links to them SHALL be kept.

#### Scenario: Owner's export
- **GIVEN** an export of 360 notes in 112 notebooks
- **WHEN** it is imported
- **THEN** CrossPDA holds the 360 notes in the same notebook tree, with attachment links shown as placeholders

### Requirement: Re-importing does not duplicate
Imported items SHALL record their origin (such as a vCard or iCalendar UID, or the export file path) in their source. Importing the same item again SHALL update it instead of creating a duplicate.

#### Scenario: Importing twice
- **GIVEN** a `.vcf` file was imported last week
- **WHEN** the same file is imported again
- **THEN** no contact is duplicated, and contacts changed in the file are updated
