# Spec Delta: pim-sync

## ADDED Requirements

### Requirement: The device can wait for the desktop to start a sync
On the Sync screen the device SHALL offer Wait for computer, which connects to the chosen paired desktop and waits until the desktop starts a sync, then runs the normal sync and waits again (owner, 2026-12-26). Waiting SHALL end on Back, Cancel or the device's sleep timer. Waiting SHALL NOT count as a sync: the desktop SHALL keep saving its own edits at once and other devices SHALL be able to sync meanwhile. A desktop app without this feature SHALL be reported as needing an update, while a plain sync keeps working.

#### Scenario: Several syncs from the desktop
- **GIVEN** the device is waiting for the computer
- **WHEN** Sync now is clicked on the desktop twice, with an edit on the desktop in between
- **THEN** two syncs run, the second brings the edit, and the device is still waiting afterwards

#### Scenario: Leaving waiting
- **GIVEN** the device is waiting for the computer
- **WHEN** Back is pressed on the device
- **THEN** the device closes the connection and the desktop no longer shows it as waiting

#### Scenario: Waiting is not a sync
- **GIVEN** the device is waiting for the computer
- **WHEN** a note is edited on the desktop
- **THEN** the edit is saved at once, not queued

#### Scenario: Desktop app too old
- **GIVEN** a desktop app without this feature
- **WHEN** Wait for computer is chosen on the device
- **THEN** the device says to update the desktop app

### Requirement: The device offers automatic sync modes with warnings
The device SHALL offer Automatic sync with the options Off (the default), When plugged in, Plugged in and on battery (with an interval of 15, 30 or 60 minutes), and Always live. Choosing an option other than Off SHALL first show a warning describing its battery cost, with the choice applied only after the user confirms. The Sync screen SHALL show the current mode. In a live mode, the device SHALL stay connected to the paired desktop while the mode applies, start a sync a few seconds after its own last edit, and sync when the desktop asks. In Plugged in and on battery, on battery the device SHALL sync at the chosen interval while awake, a few seconds after an edit, and after waking. While a book is open, a live connection SHALL pause and SHALL resume when the book is closed. An asleep device SHALL NOT sync.

#### Scenario: Warning before Always live
- **GIVEN** Automatic sync is Off
- **WHEN** Always live is chosen
- **THEN** a warning says the battery may last about a day, and the mode stays Off unless the user confirms

#### Scenario: Live while plugged in
- **GIVEN** Automatic sync is When plugged in and the device is on USB power
- **WHEN** a task is edited on the desktop
- **THEN** within about ten seconds the device has the change

#### Scenario: Unplugged
- **GIVEN** Automatic sync is When plugged in and the device is connected live
- **WHEN** USB power is removed
- **THEN** the device closes the connection and syncs no more until plugged in again or synced by hand

#### Scenario: Interval on battery
- **GIVEN** Automatic sync is Plugged in and on battery with 30 minutes, on battery and awake
- **WHEN** 30 minutes pass
- **THEN** the device syncs in the background and drops Wi-Fi afterwards

#### Scenario: Reading pauses the connection
- **GIVEN** the device is connected live
- **WHEN** a book is opened
- **THEN** the connection closes, and it is opened again when the book is closed

### Requirement: Background syncs allow edits on the device
A sync that runs in the background because of automatic sync SHALL let the user keep using and editing on the device; an edit made during such a sync SHALL be kept and included in the next sync. This supersedes, for background syncs only, the hub-sync requirement *No edits while a sync runs*; a sync the user starts on the Sync screen SHALL still show its progress and allow no other screen or edit until it ends or is cancelled.

#### Scenario: Editing during a background sync
- **GIVEN** a background sync is running on the device
- **WHEN** the user edits a note on the device
- **THEN** the edit is saved, the sync completes, and the edit reaches the desktop by the next sync

#### Scenario: Manual sync still blocks
- **GIVEN** Automatic sync is Always live
- **WHEN** the user starts Sync from the Sync screen
- **THEN** the Sync screen shows the progress and no other screen can be opened until it ends or is cancelled
