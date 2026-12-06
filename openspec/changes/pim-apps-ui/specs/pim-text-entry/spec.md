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
Bodies SHALL be stored as Markdown and shown with headings, bold, italic, bulleted and numbered lists, and checkboxes formatted, rather than as raw symbols. Other Markdown SHALL be shown as plain text.

#### Scenario: Checklist
- **GIVEN** a body containing "- [ ] Buy posts"
- **WHEN** it is viewed
- **THEN** an empty tick box followed by "Buy posts" is shown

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
