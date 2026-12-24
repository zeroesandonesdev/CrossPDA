# Spec Delta

## Purpose

Defines the News SD-card plugin, which brings news to any CrossPoint firmware
(stock or CrossPDA), and the files it shares with the built-in News app.

## ADDED Requirements

### Requirement: Works on stock CrossPoint
The News plugin SHALL use only the plugin surfaces stock CrossPoint offers (a browser `plugin.js` and an on-device `device.json`), with no firmware change, so copying its folder to a plugin root on the SD card is enough to install it.

#### Scenario: Stock firmware
- **GIVEN** stock CrossPoint with plugins enabled and the News folder in `/plugins/news/`
- **WHEN** the user opens Home > Plugins
- **THEN** News is listed

### Requirement: Feeds and Refresh in the browser
From the device's web page, the user SHALL be able to add, edit and remove feeds, import an OPML file, and press Refresh, which fetches every feed and saves each new article as an EPUB in `/News/<feed name>/`, keeps the chosen number per feed and reports feeds that failed.

#### Scenario: Refresh from a phone
- **GIVEN** two feeds and the device's web page open on a phone
- **WHEN** the user presses Refresh
- **THEN** the new articles of both feeds are on the SD card as EPUB files and open in the reader

### Requirement: Feeds on the device
On the device, Home > Plugins > News SHALL open a page listing every feed with its latest article titles and the time of the last refresh, rewritten after each refresh and feed change (owner, 2026-12-24: one page rather than one entry per feed, as stock lists per feed are JSON-only). The articles themselves SHALL open from the Library under `/News`.

#### Scenario: Browsing a feed
- **GIVEN** a feed was added and refreshed in the browser
- **WHEN** the user opens Home > Plugins > News
- **THEN** the page lists the feed with its latest article titles

### Requirement: One set of files
The plugin and the built-in News app SHALL use the same feed file, article file names and contents, and per-feed index of read and kept marks, so an article fetched by either is not fetched again by the other and its read mark carries across, and SHALL refuse a file with a newer format version rather than change it.

#### Scenario: Back to stock firmware
- **GIVEN** the built-in app fetched articles and some were read
- **WHEN** the user installs stock CrossPoint and presses Refresh in the plugin
- **THEN** articles already saved are not saved again, and the feed list is the same
