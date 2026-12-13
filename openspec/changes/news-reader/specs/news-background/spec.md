# Spec Delta

## Purpose

Defines how the X4 Pro refreshes news feeds without the user asking: on the
way into sleep, and optionally on a timed wake.

## ADDED Requirements

### Requirement: Refresh on the way into sleep
With background refresh set to an interval (Off by default), going to sleep SHALL refresh the feeds when the interval has passed, after the book sync and weather and over the same Wi-Fi connection, within a total time limit, and not below 20% battery.

#### Scenario: Due at sleep
- **GIVEN** background refresh every 3 hours and the last refresh 4 hours ago
- **WHEN** the device goes to sleep with a saved Wi-Fi network in range
- **THEN** the feeds are refreshed before it sleeps, and new articles are there on waking

### Requirement: Refresh on a timed wake
An optional setting SHALL wake the device at the refresh interval to refresh the feeds and sleep again without changing the sleep screen. The setting SHALL state that it uses more battery.

#### Scenario: Overnight refresh
- **GIVEN** timed refresh every 6 hours and the device asleep overnight
- **WHEN** the morning comes
- **THEN** the feeds were refreshed during the night and the sleep screen is unchanged
