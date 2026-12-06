# Spec Delta

## Purpose

Defines the item, the single kind of record behind Notes, Tasks, Calendar and
Contacts, and the fields each of its four roles adds, so that one piece of
information can appear in several apps without being copied.

## ADDED Requirements

### Requirement: Items have a title and a Markdown body
Every item SHALL have a title (possibly empty) and a body of Markdown text (possibly empty). Every item SHALL record when it was created and when it was last changed.

#### Scenario: New item records its times
- **WHEN** an item is created with title "Fix fence"
- **THEN** the item has title "Fix fence", an empty body, and created and changed times equal to the current time

#### Scenario: Editing changes the changed time only
- **GIVEN** an item created yesterday
- **WHEN** its body is edited now
- **THEN** its changed time is now and its created time is still yesterday

### Requirement: Items carry any combination of four roles
An item SHALL carry zero or more of the roles note, task, event and contact, in any combination. Adding or removing a role SHALL change that item in place and SHALL NOT create, copy or delete any other item.

#### Scenario: A note becomes a task
- **GIVEN** a note "Fencing ideas"
- **WHEN** the task role is added
- **THEN** the same item, with the same ID and body, has both the note and task roles
- **AND** no other item has been created

#### Scenario: Scheduling a task keeps it one item
- **GIVEN** a task "Fix fence"
- **WHEN** the event role is added with start Saturday 10:00
- **THEN** the item appears in both the task and event sets and is still one item

#### Scenario: Removing a role keeps the item
- **GIVEN** an item with the task and event roles
- **WHEN** the event role is removed
- **THEN** the item still exists with the task role and its body unchanged

### Requirement: Removing a role discards that role's fields
When a role is removed, the fields belonging to that role SHALL be discarded. Fields of other roles, the title and the body SHALL be unchanged.

#### Scenario: Unscheduling forgets the time slot
- **GIVEN** a task with an event role starting Saturday 10:00
- **WHEN** the event role is removed and later added again
- **THEN** the event role has no start time until one is set

### Requirement: Note role keeps a manual position
An item with the note role SHALL have a sort position, so notes can be kept in a user-chosen order within a notebook. A note's title SHALL be the first line of what the user sees, and changing either SHALL keep them consistent.

#### Scenario: Moving a note up
- **GIVEN** notes A, B, C in that order in one notebook
- **WHEN** C is moved above A
- **THEN** listing that notebook's notes in manual order gives C, A, B

### Requirement: Task role fields
The task role SHALL have: an optional due date, a priority from 1 (highest) to 5, a done flag, the date it was completed, and a floating flag. A floating task with a due date that is not done SHALL count as due on every day from its due date until it is done. Marking a task done SHALL set its completion date; marking it not done SHALL clear it.

#### Scenario: Completing a task
- **GIVEN** an open task with priority 2 and due date Friday
- **WHEN** it is marked done on Thursday
- **THEN** it is done with completion date Thursday, and its priority and due date are unchanged

#### Scenario: Floating task carries forward
- **GIVEN** a floating task due Monday that is not done
- **WHEN** Wednesday's tasks are requested
- **THEN** it is included, with its due date still Monday

#### Scenario: Default priority
- **WHEN** a task role is added without a priority
- **THEN** its priority is 1

### Requirement: Event role fields
The event role SHALL have a start and an end. An all-day event SHALL use dates without times. A timed event SHALL use local date-times. The end SHALL NOT be before the start, and MAY be on a later day.

#### Scenario: Multi-day all-day event
- **WHEN** an all-day event is set from 1 August to 8 August
- **THEN** it is stored as all-day with those dates and is found by queries for any day from 1 to 8 August

#### Scenario: End before start is rejected
- **WHEN** an event end earlier than its start is saved
- **THEN** the save fails and the stored event is unchanged

### Requirement: Events can have a location
The event role SHALL have an optional location, stored as free text, which MAY also name one of the user's saved weather places.

#### Scenario: Training at the club
- **WHEN** an event's location is set to "Club"
- **THEN** the event is returned with location "Club"

### Requirement: Event times are local with an optional time zone
Event times SHALL be stored as local (floating) times. Each event SHALL have a time zone field that MAY be empty. An empty zone SHALL mean the times are shown as stored, whatever zone the device is in.

#### Scenario: Floating time
- **GIVEN** an event at 10:00 with an empty time zone
- **WHEN** the device clock's zone setting changes
- **THEN** the event still shows at 10:00

### Requirement: Events store alarm offsets
The event role SHALL hold zero or more alarm offsets, each a number of minutes before the start. This change stores alarms only; firing them is out of scope.

#### Scenario: Two alarms
- **WHEN** alarms of 10 minutes and 1 day (1,440 minutes) are set on an event
- **THEN** both offsets are stored and returned with the event

### Requirement: Contact role fields
The contact role SHALL have: first name, last name, company, job title, any number of phone numbers and email addresses each with a label (such as work, home, mobile, other), a postal address, an optional birthday, an optional anniversary, and four custom field values.

#### Scenario: Several labelled phone numbers
- **WHEN** a contact is given a mobile number and a work number
- **THEN** both are stored with their labels and returned in the order they were added

#### Scenario: Birthday without a year
- **WHEN** a birthday of 14 March with no year is stored
- **THEN** it is returned as 14 March with no year

### Requirement: Custom contact field labels are shared
The labels of the four custom contact fields SHALL be stored once for the whole store, not per contact. Renaming a label SHALL NOT change any contact's values.

#### Scenario: Renaming a custom label
- **GIVEN** contacts with values in custom field 1
- **WHEN** the label of custom field 1 is changed from "Custom 1" to "Club"
- **THEN** every contact's custom field 1 value is unchanged and is labelled "Club"

### Requirement: Items can be marked private
Every item SHALL have a private flag, off by default. The flag SHALL be stored and returned with the item and SHALL NOT change any query result in the store; hiding private items is the job of the screens.

#### Scenario: Marking private
- **WHEN** a contact is marked private
- **THEN** the item is returned with its private flag set, and still appears in store queries

### Requirement: Items can record their source
An item MAY record where it came from: a kind (email, web page, shared text, book, import or other), who it was from or written by, the original date, and a reference such as an email message ID or a web address. All parts SHALL be optional, and editing the item SHALL NOT change its source.

#### Scenario: Shared email
- **WHEN** an email from "Bob Smith" sent on 3 December is shared to CrossPDA as a note
- **THEN** the note's source has kind email, from "Bob Smith", date 3 December and the email's message ID

#### Scenario: Editing keeps the source
- **GIVEN** a note with an email source
- **WHEN** its body is edited
- **THEN** its source is unchanged
