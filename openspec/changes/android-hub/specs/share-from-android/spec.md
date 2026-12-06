# Spec Delta

## Purpose

Defines sharing into CrossPalm from any Android app through the share sheet, so
emails, web pages and text become CrossPalm notes without a built-in email
client.

## ADDED Requirements

### Requirement: CrossPalm is a share target
The Android app SHALL appear in the share sheet for text, web links and emails, and SHALL create notes from them following the same rules as sharing on the desktop: source recorded, HTML converted, attachments listed but not copied, notebook choice and "Also a task".

#### Scenario: Share from a mail app
- **WHEN** an email is shared from the phone's mail app to CrossPalm
- **THEN** the share dialog shows the subject, sender and date, and saving creates a note with an email source

#### Scenario: Share a web page
- **WHEN** a page is shared from the browser to CrossPalm
- **THEN** a note is created with the page text and its address as the source reference

### Requirement: Sharing works offline
Sharing SHALL work with no network, saving into the phone's copy for the next sync.

#### Scenario: Shared on a train
- **GIVEN** the phone has no signal
- **WHEN** an email already downloaded to the phone is shared to CrossPalm
- **THEN** the note is saved and reaches the device at its next sync with the phone
