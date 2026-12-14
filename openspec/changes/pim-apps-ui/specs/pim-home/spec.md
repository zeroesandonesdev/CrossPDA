# Spec Delta

## Purpose

Defines what the user sees when they go home: a Palm-style launcher, the
Agenda reached from the app strip, and where the Agenda's weather gets its
forecast.

## ADDED Requirements

### Requirement: The Launcher is the home screen
The organiser's home screen SHALL be the Launcher; there is no setting for it. Going home (the Home button by default) SHALL show the Launcher, the root of the history: Back from any screen eventually returns to it, and does nothing on it. The Agenda SHALL be reached from the app strip.

#### Scenario: Going home
- **GIVEN** a note is open
- **WHEN** the Home button is pressed
- **THEN** the Launcher is shown

#### Scenario: Waking the device
- **WHEN** the device wakes and no book was open
- **THEN** the Launcher is shown

#### Scenario: Waking after reading
- **GIVEN** the device went to sleep on page 112 of a book
- **WHEN** it wakes
- **THEN** the book opens at page 112, as in CrossPoint; Home from the book opens the Launcher

### Requirement: The Launcher's pages of apps
The Launcher SHALL show the apps on one or more pages, each opening with one tap. The user SHALL choose which apps appear and in what order, and an app added later (such as a plugin or News) SHALL be put on a page. Its action bar SHALL hold Previous, Resume, Search and Next; Previous and Next SHALL move between pages. The Sync app tile SHALL be shown disabled until a sync partner exists.

#### Scenario: Opening Books
- **WHEN** Books is tapped in the Launcher
- **THEN** the Books screen opens (see `pim-books`)

#### Scenario: Second page
- **GIVEN** the user has put 16 apps on the Launcher, 12 to a page
- **WHEN** Next is tapped
- **THEN** the page with the last four apps is shown

#### Scenario: Hiding an app
- **WHEN** the user turns Trash off in the Launcher's choices
- **THEN** Trash is no longer on any Launcher page

### Requirement: The Agenda replaces Today
The Agenda SHALL be the day-by-day timeline defined in `pim-timeline`. It replaces Today and its Now block of widgets (owner, 2026-12-14).

#### Scenario: Opening the Agenda
- **WHEN** Agenda is tapped in the app strip
- **THEN** today's Agenda page is shown

### Requirement: The Agenda works offline
Every Agenda entry except weather SHALL be drawn from data on the device, without a network connection.

#### Scenario: No Wi-Fi
- **GIVEN** Wi-Fi is unavailable
- **WHEN** the Agenda is shown
- **THEN** every entry except weather is current, and weather shows its last forecast or nothing

### Requirement: Weather source is a user setting
The weather source SHALL be one of Off, Device, Hub or Both. With Device, the device SHALL fetch the forecast from Open-Meteo for the saved places (see `pim-weather`). With Hub, it SHALL use a forecast delivered by a sync partner.

#### Scenario: Off
- **WHEN** the weather source is Off
- **THEN** the device makes no weather requests and the Agenda shows no weather

### Requirement: Device weather fetches only when stale
With the Device source, the device SHALL fetch a forecast only on its way into sleep, with a saved Wi-Fi network in range and the battery at 20% or more, when the last forecast is older than a user-set number of hours; or when the user asks for a refresh. The Agenda and Weather SHALL show the forecast's age.

#### Scenario: Recent forecast
- **GIVEN** the stale age is 3 hours and the last forecast is 1 hour old
- **WHEN** the device goes to sleep and wakes again
- **THEN** no request is made and the forecast's age is shown

### Requirement: Weather requests carry no personal data
A forecast request SHALL contain only the location coordinates, rounded to 2 decimal places, and the forecast fields wanted. A place search SHALL contain only the name the user typed. Neither SHALL include any PIM data or device identifier.

#### Scenario: Request contents
- **WHEN** the device fetches weather
- **THEN** the request URL contains only latitude, longitude and forecast parameters
