# Spec Delta

## Purpose

Makes "works offline" an explicit rule for CrossPDA on the device: every feature
works with no network, except a short named list that shows a clear offline
state instead of failing.

## ADDED Requirements

### Requirement: Everything works offline except named features
Every CrossPDA feature on the device SHALL work fully with no network connection, except: weather fetching, weather place search, sync with a hub over Wi-Fi, firmware update checks, and clock correction from the internet. No other feature SHALL require a network.

#### Scenario: A day with no Wi-Fi
- **GIVEN** the device has had no network for a day
- **WHEN** the user creates, edits, links, searches and schedules items
- **THEN** every action works as normal

### Requirement: Network features show an offline state
Each network feature SHALL, when offline, say so plainly and keep showing its last good data where it has some (such as the last forecast with its age), instead of showing an error or an empty screen.

#### Scenario: Place search offline
- **WHEN** the user searches for a new weather place with no network
- **THEN** the device says place search needs Wi-Fi, and saved places still show their last forecasts

#### Scenario: Sync offline
- **WHEN** Sync is chosen with no network and no Bluetooth hub in range
- **THEN** the device says no hub was found and that changes will sync next time, and no data is lost
