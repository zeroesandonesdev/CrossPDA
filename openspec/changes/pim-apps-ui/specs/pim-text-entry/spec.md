# Spec Delta

## Purpose

Defines how text is typed and edited on the device, with the on-screen keyboard
and a Bluetooth keyboard both supported as first-class options, and how
Markdown bodies are shown and edited.

## ADDED Requirements

### Requirement: On-screen keyboard for all text fields
Every editable text field SHALL accept input from the on-screen keyboard, including titles, bodies, contact fields and search.

#### Scenario: Editing a title
- **WHEN** a title field is tapped
- **THEN** the on-screen keyboard opens and typed text appears in the field

### Requirement: Bluetooth keyboard input
If a Bluetooth keyboard can be paired, every editable text field SHALL accept its input, including letters, digits, punctuation, Shift, Backspace, Enter and arrow keys. While a keyboard is connected, the on-screen keyboard SHALL stay hidden unless asked for.

#### Scenario: Typing a note
- **GIVEN** a paired Bluetooth keyboard
- **WHEN** a note body is edited and text is typed
- **THEN** the text appears in the body and the on-screen keyboard is not shown

### Requirement: Landscape for keyboard typing
While editing a body with a Bluetooth keyboard connected, the user SHALL be able to switch the editor to landscape.

#### Scenario: Switch to landscape
- **GIVEN** a body is being edited with a Bluetooth keyboard
- **WHEN** the user switches to landscape
- **THEN** the editor is shown in landscape with the cursor in the same place

### Requirement: Markdown is shown lightly formatted
Bodies SHALL be stored as Markdown and shown with headings, bold, italic, underline, bulleted and numbered lists, and checkboxes formatted, rather than as raw symbols. Underline SHALL be stored as `<u>text</u>`, which Joplin also shows as underline. Other Markdown SHALL be shown as plain text.

#### Scenario: Checklist
- **GIVEN** a body containing "- [ ] Buy posts"
- **WHEN** it is viewed
- **THEN** an empty tick box followed by "Buy posts" is shown

#### Scenario: Underline
- **GIVEN** a body containing "<u>Keep it short</u>"
- **WHEN** it is viewed in Notes
- **THEN** "Keep it short" is shown underlined, without the tags

### Requirement: Bodies are formatted while editing
While a body is being edited, bold, italic, underline, headings, lists and checkboxes SHALL be shown formatted, with their Markdown markers hidden. The caret SHALL move over the visible text only, and text typed inside formatted text SHALL take that formatting.

#### Scenario: Typing inside bold
- **GIVEN** the body shows "Warm-up" in bold while editing
- **WHEN** the caret is placed after "Warm" and "ing" is typed
- **THEN** "Warming-up" is shown in bold and no markers are visible

### Requirement: Formatting row in the editor
While editing, a formatting row SHALL be shown above the word suggestions, with Bold, Italic, Underline, Bulleted list, Checkbox and Heading. Bold, Italic and Underline SHALL apply to the selected text; with no selection, to the word at the caret; otherwise they SHALL switch that style on or off for the text typed next, and the button SHALL show whether the style is on. Applying a style to text that already has it SHALL remove it.

#### Scenario: Bold a word
- **GIVEN** the caret is inside the word "Rondo" and nothing is selected
- **WHEN** Bold is tapped
- **THEN** "Rondo" is bold and the body stores "**Rondo**"

#### Scenario: Bold as you type
- **GIVEN** the caret is after a space
- **WHEN** Bold is tapped, "Note" is typed, and Bold is tapped again
- **THEN** only "Note" is bold

#### Scenario: Removing underline
- **GIVEN** "Keep it short" is underlined and selected
- **WHEN** Underline is tapped
- **THEN** it is no longer underlined and the `<u>` tags are removed

### Requirement: One note screen for title and body
New and existing notes SHALL be typed on one screen with a Title line above a Body area, divided by a line, with the keyboard below (owner, 2026-12-18; design D42). While empty, each field SHALL show a grey guide, "Title" and "Body". Tapping a field SHALL put the caret there, and typing SHALL go into it. Enter in the title SHALL move to the body. OK SHALL save the title and the body; Back SHALL leave the note as it was. A new note's title SHALL NOT be taken from its first line. A note with neither a title nor body text SHALL NOT be made; a note with a body and no title SHALL be saved untitled.

#### Scenario: New note
- **WHEN** New is tapped in Notes
- **THEN** the note screen opens with the caret in the empty Title line, showing the grey guides "Title" and "Body"
- **WHEN** "Shopping" is typed, the Body guide is tapped and "milk" is typed, then OK
- **THEN** a note titled "Shopping" with the body "milk" is made

#### Scenario: Editing a note's title from its view
- **GIVEN** a note titled "Fencing plan" is open in its view
- **WHEN** its title is tapped
- **THEN** the note screen opens with the caret in the title and the body below it

#### Scenario: Nothing typed
- **WHEN** a new note is opened and OK is tapped without typing
- **THEN** no note is made

### Requirement: Selecting text
In the editor and in item views, a long press on a word SHALL highlight it with a handle at each end, and dragging either handle SHALL extend the selection. The selection and its handles SHALL look as they do in a book: a light grey band that keeps the text black, and a drop-shaped handle under each end. In an item view a long press on another word of the same block SHALL also extend the selection to it; a selection SHALL stay within one block: the title, one labelled value, or the notes. With a Bluetooth keyboard, Shift with the arrow keys SHALL select, and Ctrl+B, Ctrl+I and Ctrl+U SHALL apply Bold, Italic and Underline.

#### Scenario: Extending a selection
- **GIVEN** the word "fence" is selected in the editor
- **WHEN** the right handle is dragged to the end of the line
- **THEN** the text from "fence" to the end of the line is selected

#### Scenario: Same selection look as a book
- **WHEN** a word is long-pressed in a note's view
- **THEN** the word is marked grey with black text and has the book's handles under its ends

#### Scenario: Extending a selection in a view with long presses
- **GIVEN** a note's view shows "Call **Sam** today"
- **WHEN** the user long-presses "Call" and then "today"
- **THEN** "Call Sam today" is selected, with a handle at each end

#### Scenario: A tap only ends the selection
- **GIVEN** a word is selected in a task's view
- **WHEN** the user taps the task's Due line
- **THEN** the selection ends and the due date is not opened

#### Scenario: Keyboard shortcut
- **GIVEN** a Bluetooth keyboard and a selected phrase
- **WHEN** Ctrl+I is pressed
- **THEN** the phrase is italic

### Requirement: Tapping text places the caret
In the editor, tapping anywhere in the text SHALL put the caret at the tapped place. Tapping an empty ruled line below the text SHALL put the caret on that line, adding empty lines up to it (owner, 2026-12-14).

#### Scenario: Editing in the middle
- **GIVEN** a note is being edited with the caret at the end
- **WHEN** the user taps between "red" and "fence" on the second line
- **THEN** the caret moves there and typed text goes in at that place

#### Scenario: Writing further down
- **GIVEN** a note with two lines of text is being edited
- **WHEN** the user taps the fifth ruled line
- **THEN** the caret is on the fifth line and the lines in between are empty

### Requirement: Checkboxes in bodies can be ticked while viewing
Tapping a Markdown checkbox while viewing a body SHALL toggle it and save the body, without entering edit mode.

#### Scenario: Ticking a line
- **WHEN** the tick box before "Buy posts" is tapped
- **THEN** the body now contains "- [x] Buy posts"

### Requirement: Attachment placeholders are kept
Links to attachments in a body (for example images from Joplin) SHALL be shown as a placeholder naming the file, and SHALL be preserved unchanged when the body is edited.

#### Scenario: Editing around an image
- **GIVEN** a body containing a link to an attachment "receipt.jpg"
- **WHEN** text is added before it and the body saved
- **THEN** the placeholder "[image: receipt.jpg]" is shown and the original link text is unchanged

### Requirement: Long bodies remain editable
Bodies of any size the store accepts SHALL be viewable. Editing a long body SHALL keep typing responsive by not redrawing the whole body on every key press.

#### Scenario: Typing in a long note
- **GIVEN** a 100 KB note
- **WHEN** text is typed at its end
- **THEN** each key press appears without the screen fully refreshing

### Requirement: Word suggestions while typing
While typing a word with the on-screen keyboard or a Bluetooth keyboard, a bar of up to three suggestions SHALL show words starting with the letters typed so far. Tapping a suggestion SHALL replace the partial word with it followed by a space. With a Bluetooth keyboard, Tab SHALL accept the first suggestion.

#### Scenario: Gravel
- **WHEN** "grav" is typed
- **THEN** the bar offers words such as "gravel", and tapping it gives "gravel " in the text

#### Scenario: Tab on a Bluetooth keyboard
- **WHEN** "grav" is typed on a Bluetooth keyboard and Tab is pressed
- **THEN** the first suggestion is inserted

### Requirement: Suggestions are ranked from three sources
Suggestions SHALL come, in order of preference, from the user's own words, a common-words list with word frequencies, and the headwords of an installed StarDict dictionary. Within each source, more frequent words SHALL rank first.

#### Scenario: A player's name
- **GIVEN** the user's notes often mention "Kieran"
- **WHEN** "Ki" is typed
- **THEN** "Kieran" is the first suggestion

### Requirement: Text is never changed automatically
The keyboard SHALL NOT auto-correct. Typed words SHALL change only when the user picks a suggestion.

#### Scenario: Unknown word
- **WHEN** a word not in any list is typed and followed by a space
- **THEN** it stays exactly as typed

### Requirement: The user's words are learned, except private ones
Words the user types and saves, and words in contacts and notebook names, SHALL be added to the user's own word list with use counts. Text in private items SHALL NOT be learned. The user's word list SHALL be kept in `/CrossPDA/`, included in backups, and the user SHALL be able to remove a word from it.

#### Scenario: Private text
- **WHEN** a word appears only in a private note
- **THEN** it is never offered as a suggestion

### Requirement: Installable word lists for English (UK), English (US) and more
Common-word lists SHALL be files on the SD card, one per language. English (UK) and English (US) SHALL be provided, more SHALL be installable by copying files, and the user SHALL choose the active list. English (UK) SHALL be the default.

#### Scenario: US spelling
- **GIVEN** the active list is English (US)
- **WHEN** "colo" is typed
- **THEN** "color" is suggested before "colour"

### Requirement: Auto-capitalise and double-space full stop
The keyboard SHALL capitalise the first letter of a field, a note and each sentence, and tapping space twice SHALL insert a full stop and a space. Each SHALL be a setting that is on by default.

#### Scenario: New sentence
- **WHEN** "done." followed by a space is typed and then "next"
- **THEN** the text reads "done. Next"

#### Scenario: Double space
- **WHEN** "done" is typed followed by two spaces
- **THEN** the text reads "done. "

### Requirement: Copy and paste
The organiser SHALL keep one clipboard of copied text in memory, cleared when the reader sleeps or restarts. Text selected in a book, in the note editor or in an item view SHALL be copyable, and Details, Copy SHALL copy a note's, task's, event's or contact's whole text; the editor SHALL also offer Cut. Paste SHALL insert the clipboard at the caret in the note editor and in single-line text fields.

#### Scenario: Book to note
- **GIVEN** a sentence is selected in a book
- **WHEN** Copy is chosen, a note is opened for editing and Paste is chosen
- **THEN** the sentence is inserted at the caret

#### Scenario: Copying a whole contact
- **WHEN** Copy is chosen in contact Sam's Details
- **THEN** Sam's name and fields, one per line, are on the clipboard

#### Scenario: Paste icon in the word strip
- **GIVEN** text was copied
- **WHEN** the user is typing a note
- **THEN** a small clipboard icon shows in the word-suggestion strip beside the suggestions, and tapping it pastes at the caret

#### Scenario: Long press on a space
- **GIVEN** text was copied
- **WHEN** the user long-presses a space in the editor
- **THEN** Paste is shown in the word-suggestion strip

#### Scenario: Paste into a title
- **GIVEN** text is on the clipboard
- **WHEN** a task's title is being typed and Paste is chosen
- **THEN** the text is inserted at the caret, cut to fit the field's limit

#### Scenario: After sleep
- **GIVEN** text was copied
- **WHEN** the reader sleeps and wakes
- **THEN** Paste is not offered

### Requirement: Selection actions
While text is selected in the editor, and after a long press in a single-line field (where Cut, Copy and Share take the whole field and Look Up the word at the press), the word-suggestion strip SHALL show Cut, Copy, Paste, Share and Look Up instead of suggestions; an item view SHALL show Copy, Share and Look Up in its action bar. In books a popup at the selection SHALL offer Copy, Share, Highlight and Look Up. Look Up SHALL be left out when no dictionary is installed.

#### Scenario: Actions in the strip
- **GIVEN** the word "Rondo" is selected in the note editor
- **WHEN** the user looks at the strip above the keys
- **THEN** it shows Cut, Copy, Paste, Share and Look Up, and the suggestions come back when the selection ends

#### Scenario: Looking up a word in a note
- **GIVEN** a dictionary is installed
- **WHEN** the user long-presses "ephemeral" in a note view and chooses Look Up
- **THEN** the definition of "ephemeral" is shown, and Back returns to the note

#### Scenario: Looking up a word in a private note
- **GIVEN** a dictionary is installed, vocabulary history is on, and the note is private
- **WHEN** the user looks up a word in the note
- **THEN** the definition is shown, and the word is not added to the vocabulary history (owner, 2026-12-15)

#### Scenario: Selecting in a book
- **WHEN** the user long-presses a word in a book
- **THEN** a popup at the word offers Copy, Share, Highlight and Look Up, and no Clip or Bookmark

### Requirement: Share
Share SHALL offer Note, Task, Event and Contact, then New or Add to. New SHALL make that kind of item from the selected text; Add to SHALL add the text to an existing item chosen with the link search, which SHALL offer any item of that kind but the one the text came from, even when that one is private. Share SHALL be offered only where item text is edited or shown: note bodies and titles, task, event and contact fields, and item views; not in search boxes, names of notebooks, categories or places, alarm labels or owner info. A new note or task SHALL be saved without leaving the screen; a new event or contact SHALL open in its view, where each line is edited with a tap, and Back SHALL return to the same place, in a book the same page. From a book, every New and Add to SHALL open the item for editing (owner, 2026-12-19): a note in the note screen with the caret after a blank line below the shared text, a task, event or contact in its view; Back from it (and OK in the note screen) SHALL return to the same page of the book.

#### Scenario: A task from a book
- **GIVEN** a sentence is selected in a book
- **WHEN** the user chooses Share, Task, New
- **THEN** a new task is created with the sentence as its title and opens in its view, and Back returns to the same page of the book

#### Scenario: A note from a book
- **GIVEN** a sentence is selected in a book
- **WHEN** the user chooses Share, Note, New (or Add to and a note)
- **THEN** the note screen opens on the note holding the sentence, with the caret after a blank line below it, and Back or OK returns to the same page of the book

#### Scenario: An event from a book
- **GIVEN** "Book club" is selected in a book
- **WHEN** the user chooses Share, Event, New
- **THEN** a new event "Book club" opens in its view, and Back returns to the same page of the book

#### Scenario: An event from a note
- **GIVEN** "Dentist" is selected in a note
- **WHEN** the user chooses Share, Event, New
- **THEN** a new event titled "Dentist" opens in its view, and Back returns to the note

#### Scenario: No Share in a search box
- **GIVEN** text is selected in the search box
- **THEN** the strip offers Cut, Copy, Paste and Look Up, and no Share

#### Scenario: Adding to a contact
- **GIVEN** a phone number is selected in a note
- **WHEN** the user chooses Share, Contact, Add to and picks "Sam" in the search
- **THEN** the number is added to Sam's notes

### Requirement: Email addresses are suggested piece by piece
While an email address is typed, the word-suggestion strip SHALL offer "@" after the first part, nothing just after "@", and common endings such as ".com", ".co.uk" and ".mail" once a "." follows the "@", narrowed by the letters typed after it.

#### Scenario: Typing an address
- **WHEN** the user types "ben" in an email field
- **THEN** "@" is offered
- **WHEN** the user then types "@gmail."
- **THEN** ".com", ".co.uk" and ".mail" are offered
- **WHEN** the user then types "c"
- **THEN** only the endings starting with "c", such as ".com" and ".co.uk", are offered

### Requirement: Phone numbers on a number pad
A phone number field SHALL show a number pad with the digits, "+", a space and OK instead of the keyboard.

#### Scenario: Mobile number
- **WHEN** the user chooses Phones, Mobile in a contact's Details
- **THEN** a number pad is shown, not the keyboard

### Requirement: Dates typed on a number pad
A field that takes a typed date SHALL show a number pad and the date pattern chosen in Settings (such as DD/MM/YYYY), which the digits fill in. A contact's birthday or anniversary pad SHALL have a No year key that leaves the year out (owner, 2026-12-15).

#### Scenario: Birthday
- **GIVEN** the date order in Settings is day, month, year
- **WHEN** the user types 2, 4, 0, 3, 1, 9, 8, 0 in a contact's Birthday
- **THEN** the field reads 24/03/1980

#### Scenario: Birthday without a year
- **GIVEN** the date order in Settings is year, month, day
- **WHEN** the user taps No year on a contact's Birthday pad and types 0, 3, 2, 4
- **THEN** the field reads 03-24, OK saves it, and the birthday is kept without a year

### Requirement: Date picker
Choosing a date from a list (such as a task's Other date...) SHALL open a date picker made for fingers: a row of years (this year, next year and Other..., which opens a list of years), a grid of the twelve months, and a grid of the chosen month's days. Tapping a day SHALL choose the date.

#### Scenario: Picking a date next year
- **WHEN** the user taps 2027, then Mar, then 14
- **THEN** 14 March 2027 is chosen and the picker closes
