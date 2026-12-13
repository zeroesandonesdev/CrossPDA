# Spec Delta

## Purpose

Connects the e-reader to the organiser: highlights made while reading can be
sent to Notes, keeping the book as their source, so reading notes can be linked
to tasks, events and contacts like any other note.

## ADDED Requirements

### Requirement: Send a highlight to Notes
When text is highlighted in the reader, the highlight menu SHALL offer "Send to Notes". The highlighted text SHALL be saved in a note whose source is the book (title, author, and chapter).

#### Scenario: Quote from a book
- **WHEN** a paragraph in a book is highlighted and Send to Notes is chosen
- **THEN** a note containing that text exists, with a source header naming the book and chapter

### Requirement: New note or add to a note
Sending a highlight to Notes SHALL offer New, which creates a note holding the highlight, and Add to, which appends it to an existing note chosen with the link search (owner, 2026-12-13, replacing a one-note-per-book setting). New notes SHALL go to a user-chosen notebook, by default the default notebook.

#### Scenario: Second highlight into the same note
- **GIVEN** a note for this book exists
- **WHEN** another passage is sent with Add to and that note is chosen
- **THEN** it is appended to the existing note and no new note is created

### Requirement: Reading continues where it was
Sending a highlight to Notes SHALL return the user to the same place in the book.

#### Scenario: Back to the page
- **WHEN** Send to Notes finishes
- **THEN** the reader shows the same page as before
