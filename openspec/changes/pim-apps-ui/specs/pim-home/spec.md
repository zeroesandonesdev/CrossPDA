# Spec Delta

## Purpose

Defines what the user sees when they go home: either a Today screen made of
widgets they choose and order, or a Palm-style launcher, including where the
weather widget gets its forecast.

## ADDED Requirements

### Requirement: The home screen is the user's choice
The user SHALL be able to choose the home screen: Today or Launcher. The choice SHALL persist across restarts. Today SHALL be the default.

#### Scenario: Choosing the launcher
- **WHEN** the user sets the home screen to Launcher and restarts the device
- **THEN** going home shows the Launcher

### Requirement: The launcher lists every app
The Launcher SHALL show Calendar, Contacts, Tasks, Notes, Weather, Clock, Calculator, Books, Trash, Settings, Sync and Files, each opening with one tap. Sync SHALL be shown but disabled until a sync partner exists.

#### Scenario: Opening the e-reader
- **WHEN** Books is tapped in the Launcher
- **THEN** CrossPoint's own home screen opens, with its recent books and library

### Requirement: Today is a timeline with a Now block
Today SHALL be the timeline defined in `pim-timeline`. Its Now block SHALL be made of user-chosen widgets in a user-chosen order; the user SHALL be able to turn each widget on or off and reorder them, and the choices SHALL persist.

#### Scenario: Reordering the Now block
- **WHEN** the user moves Due tasks above Weather
- **THEN** the Now block shows Due tasks first from then on

#### Scenario: Waking the device
- **WHEN** the device wakes with Today as the home screen
- **THEN** Today opens at the Now block

#### Scenario: Waking after reading
- **GIVEN** the device went to sleep on page 112 of a book
- **WHEN** it wakes with Today as the home screen
- **THEN** the book opens at page 112, as in CrossPoint; Home from the book opens Today at the Now block

### Requirement: Available widgets
The widgets SHALL include: date and battery (the time is in the status strip); today's schedule or the next N days; due tasks (today, overdue, or all open including undated); recent notes; pinned notebooks; birthdays this week; the book currently being read; a quick-note button; the last sync time; weather for the default place; rain warnings for outdoor events; and alarm and timer notices that have not been dismissed.

#### Scenario: Due tasks widget
- **GIVEN** a task due today and one overdue
- **WHEN** Today is shown with the due tasks widget set to "today and overdue"
- **THEN** both tasks are listed, the overdue one marked as overdue

#### Scenario: Tapping a widget entry
- **WHEN** an event in the schedule widget is tapped
- **THEN** that event's detail screen opens, and Back returns to Today

### Requirement: Reading widget is on by default
The widget for the book currently being read SHALL be on by default in the Now block. It SHALL show the book's title and reading progress, and tapping it SHALL reopen the book at the saved position. When no book has been opened, it SHALL offer to open the library.

#### Scenario: Resume from Today
- **GIVEN** a book was last read at 43%
- **WHEN** the reading widget is tapped
- **THEN** the book opens at the position where reading stopped

### Requirement: Today works offline
Every widget and timeline entry except weather SHALL be drawn from data on the device, without a network connection.

#### Scenario: No Wi-Fi
- **GIVEN** Wi-Fi is unavailable
- **WHEN** Today is shown
- **THEN** every widget except weather shows current data, and weather shows its last forecast or "no forecast"

### Requirement: Weather source is a user setting
The weather widget's source SHALL be one of Off, Device, Hub or Both. With Device, the device SHALL fetch the forecast from Open-Meteo for the saved places (see `pim-weather`). With Hub, it SHALL use a forecast delivered by a sync partner.

#### Scenario: Off
- **WHEN** the weather source is Off
- **THEN** the device makes no weather requests and the weather widget cannot be enabled

### Requirement: Device weather fetches only when stale
With the Device source, the device SHALL fetch a forecast only on its way into sleep, with a saved Wi-Fi network in range and the battery at 20% or more, when the last forecast is older than a user-set number of hours; or when the user asks for a refresh. The widget SHALL show the forecast's age.

#### Scenario: Recent forecast
- **GIVEN** the stale age is 3 hours and the last forecast is 1 hour old
- **WHEN** the device goes to sleep and wakes again
- **THEN** no request is made and the widget shows the forecast's age

### Requirement: Weather requests carry no personal data
A forecast request SHALL contain only the location coordinates, rounded to 2 decimal places, and the forecast fields wanted. A place search SHALL contain only the name the user typed. Neither SHALL include any PIM data or device identifier.

#### Scenario: Request contents
- **WHEN** the device fetches weather
- **THEN** the request URL contains only latitude, longitude and forecast parameters
