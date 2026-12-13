# Spec Delta

## Purpose

Defines the News app on the X4 Pro: browsing feeds and articles, read marks,
and reading articles with the same reader as books.

## ADDED Requirements

### Requirement: News app
The Launcher SHALL offer News, listing the feeds with their unread counts and an All articles entry. A feed's articles SHALL be listed newest first with title, date and an unread mark, with Refresh in the action bar.

#### Scenario: Unread count
- **GIVEN** a refresh brought three new articles to a feed
- **WHEN** the user opens News
- **THEN** that feed shows 3 unread

### Requirement: Reading an article
Opening an article SHALL show it in the reader, with the reader's fonts, progress, bookmarks, highlights and selection actions, and mark it read; Back SHALL return to the article list.

#### Scenario: Back to the list
- **WHEN** the user opens an article, reads it and presses Back
- **THEN** the article list is shown with that article marked read

### Requirement: Marks and keeping
An article's Details SHALL let the user mark it unread, keep it, or delete it.

#### Scenario: Marking unread
- **WHEN** the user marks a read article unread
- **THEN** it shows the unread mark and the feed's unread count goes up by one
