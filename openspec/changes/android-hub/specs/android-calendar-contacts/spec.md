# Spec Delta

## Purpose

Defines syncing CrossPalm events and contacts with the phone's own calendars and
address book, so they reach Google, Outlook/Exchange or any other account
Android already syncs.

## ADDED Requirements

### Requirement: The user picks calendars and accounts
The user SHALL choose which phone calendars sync with CrossPalm events, which one receives events created in CrossPalm, and which contacts account syncs with CrossPalm contacts.

#### Scenario: Work calendar left out
- **GIVEN** the phone has "Personal" and "Work" calendars
- **WHEN** only "Personal" is chosen
- **THEN** only "Personal" events appear in CrossPalm, and new CrossPalm events go to "Personal"

### Requirement: Events map to calendar events
Event items SHALL sync two ways with the chosen calendars: title, times, all-day, multi-day, alarms, repeat rules, excluded dates and changed occurrences. An event's body SHALL map to the calendar event's description. When the phone supplies a time zone, it SHALL fill the event's time zone field.

#### Scenario: Repeating training
- **GIVEN** weekly Saturday training in CrossPalm
- **WHEN** the plugin runs
- **THEN** the phone calendar has one repeating event with the same rule and exceptions

#### Scenario: Event from Google Calendar
- **WHEN** an event added in Google Calendar reaches the phone and the plugin runs
- **THEN** CrossPalm has the event in the default notebook, and it reaches the device on the next sync

### Requirement: Contacts map to the address book
Contact items SHALL sync two ways with the chosen contacts account: names, company, job title, labelled phones and emails, address, birthday, anniversary and the four custom fields (as custom fields or notes where the account lacks them). A contact's body SHALL map to the contact's notes.

#### Scenario: Phone number changed on the phone
- **WHEN** Bob Smith's mobile number is changed in the phone's contacts app and the plugin runs
- **THEN** the CrossPalm contact has the new number

### Requirement: CrossPalm extras are kept
Links, notebooks, task roles and attached notes SHALL be kept in CrossPalm when the matching calendar event or contact is changed on the phone. An attached note's title SHALL be listed in the calendar event's description so it is visible on the phone.

#### Scenario: Event edited on the phone
- **GIVEN** "Fix fence" (task and event) has "Fencing ideas" attached
- **WHEN** its time is changed in the phone's calendar app and the plugin runs
- **THEN** CrossPalm has the new time, and "Fix fence" is still a task with "Fencing ideas" attached

### Requirement: Private items stay off the phone's accounts
Private events and contacts SHALL NOT be written to phone calendars or accounts.

#### Scenario: Private appointment
- **WHEN** a private event is created in CrossPalm
- **THEN** it does not appear in any phone calendar
