# Spec Delta

## Purpose

Defines "Share to CrossPalm": getting emails, web pages and text from the
user's normal apps into CrossPalm as notes, instead of building an email client
into the device.

## ADDED Requirements

### Requirement: Shared content becomes a note with its source
Content shared to CrossPalm SHALL become a new note whose body is the content as plain text or Markdown, and whose source records the kind (email, web page or text), who it is from, the original date and a reference where available.

#### Scenario: Shared email
- **WHEN** an email from Bob Smith, subject "Fence quote", sent 3 December, is shared
- **THEN** a note titled "Fence quote" is created with the email text as its body and source: email, Bob Smith, 3 December, and the message ID

#### Scenario: Shared web page
- **WHEN** a web page is shared
- **THEN** a note is created with the page's main text and its web address as the source reference

### Requirement: HTML is converted to readable text
Shared HTML SHALL be converted to Markdown or plain text, keeping headings, paragraphs, lists and link text, and dropping scripts, styles and tracking images.

#### Scenario: Newsletter email
- **WHEN** an HTML email with images and styles is shared
- **THEN** the note shows its text and headings, with no style or script code

### Requirement: Attachments are not copied
Attachments of shared content SHALL NOT be copied into CrossPalm. The note SHALL list them by name.

#### Scenario: Email with a PDF
- **WHEN** an email with an attached "quote.pdf" is shared
- **THEN** the note says it had an attachment "quote.pdf" and the PDF is not stored

### Requirement: Choosing where it goes
When sharing, the user SHALL be able to pick a notebook and tick "Also a task" (with an optional due date) before saving. With no choice made, the note SHALL go to the default notebook.

#### Scenario: Straight to a task
- **WHEN** an email is shared with "Also a task" ticked and due Friday
- **THEN** the item is both a note and a task due Friday, in the chosen notebook

### Requirement: Desktop ways to share
On the desktop, content SHALL be shareable by dragging an email or `.eml` file, a web link or text onto the app, and by pasting.

#### Scenario: Drag an email
- **WHEN** an email is dragged from the user's mail program onto the desktop app
- **THEN** the share dialog opens with the email's subject, sender and date filled in

### Requirement: Optional capture mailbox
The user MAY configure a dedicated mailbox. The desktop app SHALL then collect emails forwarded to it as shared emails, using the original sender and date where the forward includes them, and SHALL remove them from that mailbox once saved.

#### Scenario: Forwarded email
- **GIVEN** a capture mailbox is configured
- **WHEN** the user forwards an email to it and the desktop app next checks
- **THEN** a note is created in the default notebook with the original sender as its source

### Requirement: Shared notes reach the device on the next sync
Notes created by sharing SHALL be ordinary items and SHALL appear on the device after its next sync.

#### Scenario: Shared at the desk, read on the device
- **GIVEN** an email was shared on the desktop
- **WHEN** the device next syncs
- **THEN** the note is on the device, can be linked to tasks and events, and shows its source header
