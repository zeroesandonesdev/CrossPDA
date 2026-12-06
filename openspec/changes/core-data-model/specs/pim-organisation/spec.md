# Spec Delta

## Purpose

Defines how items are organised: a nested notebook tree shared by all four apps
and used as their categories, a default notebook for new items, and tags kept
for later use and for Joplin compatibility.

## ADDED Requirements

### Requirement: Notebooks form a nested tree
Notebooks SHALL have a name and an optional parent notebook, forming a tree of any depth. A notebook SHALL NOT be its own ancestor. Sibling notebooks SHALL have a sort position.

#### Scenario: Four-level path
- **WHEN** notebooks "02 LIFE" > "Technology" > "Servers & VPS" > "VPS" are created
- **THEN** "VPS" reports its path as those four names in order

#### Scenario: Cycles are rejected
- **GIVEN** "Technology" is the parent of "Computers"
- **WHEN** "Technology" is moved inside "Computers"
- **THEN** the move fails and the tree is unchanged

### Requirement: Every item is in exactly one notebook
Every item SHALL belong to exactly one notebook, whatever its roles. Moving an item to another notebook SHALL NOT change its roles, body or links.

#### Scenario: Moving an item
- **GIVEN** a task in "01 INBOX" with an attached note
- **WHEN** the task is moved to "02 LIFE / Home"
- **THEN** it is in "02 LIFE / Home" only, and still has its attached note

### Requirement: A notebook query includes all notebooks below it
Asking for the items in a notebook SHALL return the items in that notebook and in all notebooks below it, unless the caller asks for that notebook only. The result SHALL be filterable by role.

#### Scenario: Parent includes children
- **GIVEN** a note in "Technology" and a task in "Technology / Computers / Server"
- **WHEN** items in "Technology" are requested
- **THEN** both are returned

#### Scenario: Role filter within a subtree
- **GIVEN** the same items
- **WHEN** tasks in "Technology" are requested
- **THEN** only the task is returned

### Requirement: A default notebook receives new items
The store SHALL have a configurable default notebook. An item created without a notebook SHALL be placed in the default notebook. On a new store, a notebook named "Inbox" SHALL be created and set as the default.

#### Scenario: New store
- **WHEN** a store is created for the first time
- **THEN** it contains a notebook "Inbox" which is the default notebook

#### Scenario: Quick capture without a notebook
- **GIVEN** the default notebook is "01 INBOX"
- **WHEN** an item is created without naming a notebook
- **THEN** it is in "01 INBOX"

### Requirement: Deleting a notebook requires it to be empty
A notebook SHALL only be deletable when it holds no items and no child notebooks. The default notebook SHALL NOT be deletable while it is the default.

#### Scenario: Non-empty notebook
- **GIVEN** "Kids" holds one note
- **WHEN** deleting "Kids" is requested
- **THEN** the deletion fails and "Kids" and its note are unchanged

### Requirement: Items can carry any number of tags
Tags SHALL be named records shared by the whole store. An item SHALL have zero or more tags, and a tag SHALL apply to any number of items. Tag names SHALL be unique, ignoring case.

#### Scenario: Tagging
- **WHEN** tags "Urgent" and "Weekend" are added to "Fix fence"
- **THEN** "Fix fence" has both tags, and the items tagged "Urgent" include "Fix fence"

#### Scenario: Duplicate tag name
- **GIVEN** a tag "Urgent"
- **WHEN** a tag "urgent" is created
- **THEN** the existing "Urgent" tag is used and no new tag is created
