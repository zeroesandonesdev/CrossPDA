# Spec Delta

## Purpose

States how project and attachment records travel in sync. No message or
protocol version changes.

## ADDED Requirements

### Requirement: Attachment records pass through the device unchanged
File items and "attachment of" links SHALL sync like any other record. The device SHALL store and send them back with every field unchanged, through saves, compaction and restore, and SHALL never send or receive attachment bytes.

#### Scenario: Hub to device and back
- **GIVEN** a note with an attachment was added in the hub
- **WHEN** the device syncs, compacts its store, and syncs again with the same hub
- **THEN** the hub holds the same attachment record, byte for byte, and its bytes are untouched

#### Scenario: A second hub sees the record
- **GIVEN** the device is paired with hubs A and B, and a file was attached on A
- **WHEN** the device syncs with A and then with B
- **THEN** B holds the attachment record and shows it as not on this computer

### Requirement: Projects and memberships sync as records
Projects, "in project" links and file items SHALL sync through the existing protocol with no new message types and no protocol version change. Copies that predate this change SHALL keep them unchanged.

#### Scenario: An older device
- **GIVEN** the device's firmware predates Projects
- **WHEN** it syncs with a hub that has projects
- **THEN** every project and link is kept on the device and still in place on the hub after the next sync
