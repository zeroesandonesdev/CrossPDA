# Spec Delta

## Purpose

Connects the e-reader to the organiser: highlights made while reading can be
sent to Notes, keeping the book as their source, so reading notes can be linked
to tasks, events and contacts like any other note.

## ADDED Requirements

### Requirement: Send a highlight to Notes
When text is selected in a book, Share, Note SHALL save the selected text in a note whose source is the book (title, author and chapter).

#### Scenario: Quote from a book
- **WHEN** a paragraph in a book is selected and Share, Note, New is chosen
- **THEN** a note containing that text exists, with a source header naming the book and chapter

### Requirement: New note or add to a note
Share, Note SHALL offer New, which creates a note holding the text, and Add to, which appends it to an existing note chosen with the link search. New notes SHALL go to a user-chosen notebook, by default the default notebook.

#### Scenario: Second passage into the same note
- **GIVEN** a note for this book exists
- **WHEN** another passage is shared with Add to and that note is chosen
- **THEN** it is appended to the existing note and no new note is created

### Requirement: Highlights to Notebook
With the Organiser setting Highlights to Notebook on, every highlight SHALL also be added to the book's note, one note per book named after it, in the user-chosen notebook. The highlight SHALL still be kept with the book (owner, 2026-12-14).

#### Scenario: Two highlights
- **GIVEN** Highlights to Notebook is on and "Persuasion" has no note yet
- **WHEN** two passages are highlighted
- **THEN** one note "Persuasion" holds both, in order, and both are in the book's Highlights

### Requirement: Reading continues where it was
Sharing or highlighting text SHALL return the user to the same place in the book.

#### Scenario: Back to the page
- **WHEN** Share, Note finishes
- **THEN** the reader shows the same page as before
