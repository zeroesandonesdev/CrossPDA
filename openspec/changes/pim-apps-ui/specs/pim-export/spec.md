# Spec Delta

## Purpose

Lets the user take notes off the device as ordinary files: plain text or
Markdown, for one note, a notebook or every note, written to the SD card where
USB Drive mode and Wi-Fi File Transfer can reach them.

## ADDED Requirements

### Requirement: Export one note, a notebook or all notes
The user SHALL be able to export a single note (from its view), a notebook including its sub-notebooks (Settings, Export, A notebook, then the notebook picker), or all notes (from Settings), choosing `.txt` or `.md`. Exports SHALL be written under `/CrossPDA/export/`, in a new folder named with the date and time (with " (2)" added if a folder of that name exists), and the device SHALL report how many notes were written and where.

#### Scenario: Export a notebook
- **WHEN** the notebook "Football Coaching" is exported as `.md` on 6 December 2026 at 14:32
- **THEN** its notes are written under `/CrossPDA/export/2026-12-06 1432/Football Coaching/`, and the device reports the count and folder

### Requirement: Folders mirror notebooks
A notebook or all-notes export SHALL write one file per note, in folders that mirror the notebook tree. File names SHALL be the note's title with characters not allowed in file names replaced, and a number added when two notes in the same folder have the same title.

#### Scenario: Same title twice
- **GIVEN** two notes titled "Session plan" in "U12"
- **WHEN** "U12" is exported
- **THEN** the files are `Session plan.md` and `Session plan (2).md`

### Requirement: Markdown export is plain Markdown
A `.md` file SHALL contain the note's title as a level-1 heading followed by its body exactly as stored, including `<u>` underline tags and attachment placeholders, with no front matter.

#### Scenario: Formatting kept
- **GIVEN** a note "Session plan" whose body has bold, italic and underlined text
- **WHEN** it is exported as `.md`
- **THEN** the file starts with "# Session plan" and keeps `**`, `*` and `<u>` around the same text

### Requirement: Text export is readable plain text
A `.txt` file SHALL contain the title, a blank line, then the body with formatting markers removed. Bulleted lists SHALL keep "- ", numbered lists their numbers, and checkboxes SHALL become "[ ]" or "[x]".

#### Scenario: Checklist as text
- **GIVEN** a body with "**Kit:**" and "- [x] Cones"
- **WHEN** it is exported as `.txt`
- **THEN** the file contains "Kit:" and "[x] Cones"

### Requirement: Private notes are exported only when shown
Private notes SHALL be included in an export only while private records are shown (after the PIN has been entered); otherwise they SHALL be skipped and the report SHALL say how many were skipped.

#### Scenario: Private hidden
- **GIVEN** a notebook with 10 notes, 2 of them private, and private records hidden
- **WHEN** the notebook is exported
- **THEN** 8 files are written and the report says 2 private notes were skipped
