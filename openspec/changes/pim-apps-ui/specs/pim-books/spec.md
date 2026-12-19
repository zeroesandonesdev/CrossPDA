# Spec Delta

## Purpose

Gives the e-reader's own screens (Books, Library, Bookmarks, Highlights and the
reading menus) the organiser's layout on X4 Pro builds, so the whole device
works one way. Builds without the organiser keep CrossPoint's screens.

## ADDED Requirements

### Requirement: Only builds with the organiser change
Builds without the organiser (X4, X3) SHALL keep CrossPoint's own Books, Library, bookmark, clipping and reading-menu screens unchanged.

#### Scenario: X4 build
- **WHEN** the X4 firmware is built
- **THEN** its reader screens are CrossPoint's, and it carries none of this capability's code

### Requirement: Books screen
Books SHALL be an organiser screen with the rows Continue Reading, Library, Bookmarks, Highlights and Transfer, Back in the action bar and the app strip below, with no cover or title box above the rows. Continue Reading SHALL show the last book's title under it in a smaller, regular font, and SHALL resume that book.

#### Scenario: Resuming
- **GIVEN** "Persuasion" was last read at 43%
- **WHEN** Books is opened
- **THEN** the first row is Continue Reading with "Persuasion" under it
- **WHEN** Continue Reading is tapped
- **THEN** "Persuasion" opens where reading stopped

### Requirement: Library in the organiser layout
The Library SHALL use the organiser's status strip, a view row of Recent, Title, Author and Read (like the Calendar's views), an action bar of Back, Sync and Search without their icons, and the app strip.

#### Scenario: By author
- **WHEN** Author is tapped in the Library's view row
- **THEN** the books are listed by author

### Requirement: Library covers view
The Library's title row SHALL have a chip at the right, like the category chip in other apps, reading List or Covers. One tap SHALL switch between the list and a grid of covers, and the choice SHALL be kept. The grid SHALL show each book's cover with its title under it. A book without a cover yet SHALL show a box with its title. Covers missing from the cache SHALL be made one at a time after the page is shown, and cached as the reader's covers are. The view row, the action bar and paging SHALL work the same in both views.

#### Scenario: Covers view
- **WHEN** the user taps List in the Library's title row
- **THEN** the chip reads Covers and the page shows a grid of covers with titles, three across in portrait
- **AND** a book never opened shows a box with its title until its cover is made, then its cover
- **AND** the Library opens in Covers the next time

### Requirement: Bookmarks screen
Bookmarks SHALL list bookmarks grouped by book title, newest first, each with its page ("Pg. 12") and date, with Back, Previous and Next and the app strip. A long press on a bookmark SHALL offer Delete. From a book's menu, it SHALL list that book's bookmarks only.

#### Scenario: Deleting a bookmark
- **WHEN** a bookmark is long-pressed and Delete is chosen
- **THEN** it is removed from the list and from the book

### Requirement: Highlights replace clippings
Highlights SHALL replace CrossPoint's clippings. The Highlights screen SHALL list books with highlights, and a book's highlights with the start of each and its date, with Back, Previous and Next and the app strip. A long press on a highlight SHALL open it on its own screen with Back and Delete. Only books still in the library SHALL be listed.

#### Scenario: Reading one highlight
- **GIVEN** "Persuasion" has three highlights
- **WHEN** "Persuasion" is tapped and the second highlight is long-pressed
- **THEN** that highlight is shown in full with Back and Delete

#### Scenario: Book removed
- **GIVEN** a book with highlights is deleted from the library
- **WHEN** Highlights is opened
- **THEN** that book is not listed

### Requirement: Selecting text in a book
A long press on a word in a book SHALL select it with handles to extend the selection. On touch boards the actions SHALL be in the organiser's action bar at the bottom of the screen, not in a popup by the words: Back, Copy, Share and Highlight (see `pim-text-entry`). When exactly one word is selected and a dictionary is installed, Share SHALL be replaced by Look Up. Back SHALL end the selection and return to the page. Highlight SHALL save the selection as a highlight of the book.

#### Scenario: Highlighting a passage
- **WHEN** a word is long-pressed, the selection is extended to the end of the sentence and Highlight is chosen
- **THEN** the sentence is saved in the book's Highlights and the page stays

#### Scenario: Selecting in a book
- **GIVEN** a dictionary is installed
- **WHEN** a word is long-pressed in a book
- **THEN** the word is selected with a handle at each end and the action bar shows Back, Copy, Look Up and Highlight
- **WHEN** the end handle is dragged over the next word
- **THEN** the action bar shows Back, Copy, Share and Highlight

### Requirement: Reading bar
Tapping the middle of a page SHALL show the position slider with an action bar of Back, Bookmark, Font and Menu, and the app strip below. Bookmark SHALL add a bookmark for the page at once. Font SHALL open the font choices in the organiser's layout with Back and the app strip.

#### Scenario: Quick bookmark
- **WHEN** the middle of page 40 is tapped and Bookmark is tapped
- **THEN** page 40 is in the book's bookmarks

### Requirement: Reading menu
Menu SHALL open a popup with Index (the book's chapters), Bookmarks and Highlights (for this book), Night mode, Front light, Display (Orientation, Frontlight, Night mode) and Pages (Go to %, Auto turn Off, 1, 3, 6 or 12 pages a minute). Bookmarks and Highlights SHALL show only when the book has some, Front light only on a device with a frontlight, and Night mode not while the slide switch controls it.

#### Scenario: Chapter list
- **WHEN** Menu is tapped
- **THEN** Index is the first entry, and choosing it lists the book's chapters

#### Scenario: Auto turn
- **WHEN** Menu, Pages, Auto turn, 3 is chosen
- **THEN** the page turns by itself three times a minute
