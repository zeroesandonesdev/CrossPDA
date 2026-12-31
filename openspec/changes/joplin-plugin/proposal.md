# Proposal: joplin-plugin

## Why

The owner keeps their notes in Joplin (360 notes in 112 nested notebooks,
1.25 MB of text, measured 2026-12-06), synced end-to-end encrypted through a
self-hosted Joplin Server. Those notes should be readable, linkable and editable
on the X4 Pro, and to-dos created on the device should appear in Joplin. The
device cannot talk to Joplin Server itself: it would need the Joplin master
password and a re-implementation of Joplin's sync protocol and encryption. A
plugin in the desktop hub app, talking to Joplin desktop's local Data API, lets
Joplin keep handling its own encryption and server sync. This is step 4 of the
roadmap. Design and tasks are written when the step starts.

## What Changes

- A **Joplin plugin** for the desktop hub app (from `hub-sync`), syncing two ways
  with Joplin desktop through its Data API on the same computer.
- **Notes and to-dos only:** contacts and calendar events stay in CrossPDA.
  To-dos map to tasks in no notebook, with no category; a timed to-do is a
  task and event (design D10 of `tasks-without-notebooks`).
- **Text only:** attachments stay in Joplin; their links are kept untouched and
  shown on the device as placeholders.
- **Notebooks and tags** map one-to-one with Joplin's notebook tree and tags.
- **Private items never go to Joplin.**
- Rules for what Joplin can't represent: priorities, repeating tasks, subtasks
  and links.

## Capabilities

### New Capabilities

- `joplin-sync`: what is synced between CrossPDA and Joplin, how each field
  maps, and how differences between the two models are handled.

### Modified Capabilities

None.

## Impact

- **Depends on** `hub-sync` (the hub app, plugin host and one-owner rule) and on
  `core-data-model` (source fields, sort positions, tags, private flag).
- **Requires Joplin desktop running** on the same computer with its Data API
  (web clipper service) enabled, and an API token. Syncing Joplin from the
  Android app is not possible this way; moving Joplin's ownership to a phone
  would need a different approach and is out of scope.
- **Joplin's encryption and server sync are untouched:** the plugin only sees
  decrypted local data through the Data API and never handles keys.
- **Out of scope:** attachments, contacts and events, and Joplin Cloud-specific
  features.
