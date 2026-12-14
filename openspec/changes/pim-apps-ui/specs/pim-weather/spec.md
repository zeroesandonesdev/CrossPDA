# Spec Delta

## Purpose

Defines the CrossPDA weather app, modelled on the owner's BigWeather Pebble app:
current conditions with plain-language answers, hourly and multi-day forecasts
for saved places from Open-Meteo, and weather shown where it matters in the
calendar and on the Agenda.

## ADDED Requirements

### Requirement: Now screen with quick answers
The weather app SHALL open on a Now screen for the selected place: temperature, condition, feels-like temperature, and plain-language answers for the next 24 hours, such as when rain starts or stops, "dry until" a time, and the day's high with its time.

#### Scenario: Rain this afternoon
- **GIVEN** the forecast has no rain until 15:00 and rain from 15:00 to 19:00
- **WHEN** the Now screen is shown at 10:00
- **THEN** it says rain from 3pm until 7pm (in the user's time format)

### Requirement: "Now" uses the nearest hourly reading
Values described as current or "next" SHALL use the hourly reading nearest to the moment described, so the Agenda, the app and the calendar never disagree for the same time.

#### Scenario: Agenda and app agree
- **WHEN** the Agenda's weather and the Now screen are viewed at 10:40
- **THEN** both show the 11:00 reading's temperature

### Requirement: Hourly forecast
The app SHALL show the next 48 hours, one row per hour, with temperature, feels-like temperature, condition, rain chance and rain amount in millimetres, a page at a time with Next and Previous.

#### Scenario: Paging
- **WHEN** Next is pressed on the first hourly page
- **THEN** the following hours are shown

### Requirement: Seven-day forecast
The app SHALL show 7 days with high and low, condition, rain chance, total rain in millimetres and wind. Tapping a day SHALL show that day's hourly forecast.

#### Scenario: Saturday detail
- **WHEN** Saturday is tapped in the 7-day view
- **THEN** Saturday's hourly forecast is shown

### Requirement: Extra details
For the selected place, the app SHALL show sunrise and sunset, wind speed, direction and gusts, UV index, pressure, humidity, dew point, visibility and cloud cover.

#### Scenario: Sunset
- **WHEN** the details are shown
- **THEN** today's sunrise and sunset times are listed

#### Scenario: Fog
- **GIVEN** visibility is forecast at 200 m at 08:00
- **WHEN** the details for 08:00 are shown
- **THEN** visibility 200 m and the cloud cover are listed

### Requirement: Saved places
The user SHALL be able to search places by name, save several, rename and reorder them, and choose a default. The default place SHALL be used by the Agenda and the calendar. Saved places SHALL be kept in the store so they sync.

#### Scenario: Adding the club
- **WHEN** the user searches "Riverside Park", picks the right result and saves it as "Club"
- **THEN** "Club" appears in the place list with its forecast

### Requirement: Current location comes from the phone
When the Android hub delivers the phone's location on sync, the app SHALL offer a "Current" place using it, marked with the time it was received. Without a hub, there SHALL be no Current place.

#### Scenario: After a phone sync
- **GIVEN** the phone synced its location at 09:00
- **WHEN** the place list is opened
- **THEN** "Current (09:00)" is listed

### Requirement: Coordinates are rounded before requests
Coordinates SHALL be rounded to 2 decimal places before every forecast request, so small location changes do not flip between forecast grid cells.

#### Scenario: Rounded request
- **WHEN** a forecast is requested for 52.76543, -1.21987
- **THEN** the request uses 52.77 and -1.22

### Requirement: Units are user settings
Temperature SHALL be shown in °C or °F and wind in mph, km/h or m/s, as the user chooses. The defaults SHALL be °C and mph.

#### Scenario: Defaults
- **WHEN** the app is used for the first time
- **THEN** temperatures are in °C and wind in mph

### Requirement: Forecasts work offline from the last fetch
Each saved place SHALL keep its last forecast, shown with its age when no newer one can be fetched. Fetching SHALL follow the weather source and staleness settings in `pim-home`, plus a Refresh action in the app.

#### Scenario: No Wi-Fi
- **GIVEN** a forecast for "Home" fetched 5 hours ago and no Wi-Fi
- **WHEN** the app is opened
- **THEN** that forecast is shown as 5 hours old

### Requirement: Forecast on calendar days
The calendar's day and week views SHALL show a small forecast (condition and high/low) for the default place on each of the next 7 days.

#### Scenario: Week view
- **WHEN** the week view is shown and a forecast is available
- **THEN** each of the next 7 days has a condition symbol and its high and low

### Requirement: Weather for an event's location
An event within the next 7 days whose location matches a saved place's name, ignoring case, SHALL show that place's forecast for the event's time on its view.

#### Scenario: Training at the club
- **GIVEN** training on Saturday 13:00 with location "Club", and a saved place "Club"
- **WHEN** the training event is opened on Thursday
- **THEN** it shows the Club forecast for Saturday 13:00

### Requirement: Rain warnings for outdoor events
An event SHALL count as outdoor when it has a location. The user SHALL choose a rain-warning threshold (default 50%), separate from the threshold for the quick answers' wet hours (default 50%, or 0.5 mm of rain). The Agenda SHALL warn about outdoor events in the next 48 hours whose forecast rain chance at their time reaches the warning threshold; an all-day event spanning several days SHALL be warned on its wettest day in the window. Forecast hours SHALL be shown in the device's time zone for every place.

#### Scenario: Wet training
- **GIVEN** Saturday's training has a location and an 80% rain chance
- **WHEN** the Agenda is shown on Friday
- **THEN** it warns that Saturday's training is likely to be wet
