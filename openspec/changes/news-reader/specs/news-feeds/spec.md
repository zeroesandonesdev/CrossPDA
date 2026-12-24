# Spec Delta

## Purpose

Defines the user's news feeds on the X4 Pro (the built-in app; the shared files are in `news-plugin`): how they are added and stored,
how articles are fetched and saved as files, and how many are kept.

## ADDED Requirements

### Requirement: Feed list
The user SHALL be able to add, rename and remove feeds by URL, with an optional user name and password, on the device, from the News plugin's web page, and by importing an OPML file. The list SHALL be one file shared with the News plugin, and the feed editors SHALL say that passwords are stored unencrypted on the SD card.

#### Scenario: Importing an OPML file
- **GIVEN** an OPML file with five feeds is on the SD card
- **WHEN** the user imports it
- **THEN** the five feeds are in the feed list, and feeds already there are not added twice

### Requirement: Articles are saved as books
Each fetched article SHALL be saved as an EPUB file in a folder named after its feed, holding the article's title, feed, author, date, link and text, so it opens in the reader and stays readable offline.

#### Scenario: Reading offline
- **GIVEN** a feed was refreshed earlier
- **WHEN** the device has no Wi-Fi and the user opens one of its articles
- **THEN** the article opens in the reader

### Requirement: Full text when the feed has only a summary
For a feed set to fetch full articles, an item without its full text SHALL be completed by downloading the linked page and keeping its readable text.

#### Scenario: Summary-only feed
- **GIVEN** a feed set to fetch full articles whose items carry only a summary
- **WHEN** it is refreshed
- **THEN** each new article holds the page's article text, not just the summary

### Requirement: Fetching stays within limits
A refresh SHALL skip a feed or page that is too large, stop when its time limit passes, not start below 20% battery, and report feeds that failed, without losing articles already saved. An article SHALL NOT be saved twice.

#### Scenario: A feed fails
- **GIVEN** three feeds, one of which is unreachable
- **WHEN** the user refreshes
- **THEN** the other two get their new articles and the failed feed is named

### Requirement: Old articles are removed
After a refresh, each feed SHALL keep only its newest articles up to the chosen number (50 by default), never removing an article the user chose to keep.

#### Scenario: Keeping an article
- **GIVEN** a feed keeps 10 articles and the user kept an older one
- **WHEN** a refresh brings 10 new articles
- **THEN** the kept article is still there and the other older ones are removed
