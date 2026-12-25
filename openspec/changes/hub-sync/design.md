# Design: hub-sync

Owner decisions of 2026-12-24 (asked with options): the desktop app is Kotlin
Multiplatform (Compose Desktop now, the store and sync code shared with the
Android app of step 5); its code lives in `hub/` in this repository; the first
connection is Wi-Fi with the **desktop listening** and the device connecting
when the user presses Sync; milestone 1 is the desktop store, sync with the
device, simple Notes, Tasks, Calendar and Contacts screens, and backup and
restore. Second round (same day): restore offers "Restore from backup" and
"Restore latest" (D15); field-level merge comes from **a field added to
records** (D5); the PIN can be changed on both copies and syncs (D13); the Sync
screen blocks editing while a sync runs (D12). Confirmed later the same day:
the backup wins for short fields in "Restore from backup" (D15); the desktop
adopts the device's Inbox (D13); the copy ID, pairing IDs and keys stay on the
card, not in NVS (D9, D11, D16). The plugin host, Share to
CrossPDA and weather from the hub are later milestones (D18). Motivation and
scope: `proposal.md`; requirements: the four specs.

## Context

- **The record format already carries what sync exchanges.** Every entry has a
  128-bit ID, the origin (copy ID of the copy that wrote it) and a 64-bit
  hybrid-clock version (`docs/pim-record-format.md`, core-data-model D7).
  Deletions are deletion markers, which compaction keeps. Tags and links are
  records, so they sync like items.
- **The format has no field-level history.** A record version is a complete
  record; nothing says which fields changed. D5 adds the smallest field that
  lets any copy merge field by field without keeping old versions.
- **The device keeps an index of every record's winning version and origin**
  (`LogSlot` in `lib/PimStore/include/PimLog.h`), so "which records are newer
  than X" can be answered without reading the card.
- **Flash is nearly full.** The `x4pro` build is 6,190,418 B; the 95% budget
  (`scripts/check_flash_budget.py`, core-data-model D21) is 6,225,920 B, so the
  device side, the record-format change included, has about 35 KB.
  *2026-12-25 (owner):* the session and export code alone left 418 B, so the
  X4 Pro envs' budget is raised to 97% (6,356,992 B) through
  `custom_flash_budget_percent` in `platformio.ini`; other boards keep 95%.
- **TLS needs internal heap.** HTTPS on the device keeps about 40 KB of
  internal RAM free for mbedTLS (HANDOVER, pim-apps-ui 9.4); the weather and
  News jobs run as a worker task pinned to the loop core (`NewsFetch.cpp`, 20
  KB stack) and join Wi-Fi through `savedwifi::join`.
- **mbedTLS on the ESP32-S3 build** has TLS 1.2 (not 1.3), ECDHE-PSK and PSK
  modes, Curve25519, HKDF and AES-GCM, but not ChaCha20-Poly1305
  (framework `sdkconfig`), and `NetworkClientSecure::setPreSharedKey()` exists.
  mbedTLS implements ECDHE-PSK only with CBC suites (no RFC 8442 GCM suites).
- **The emulator has no networking**, so device-side sync is tested by host
  tests on the PC and on the owner's X4 Pro.
- **Today's restore is a byte copy** of the backup as a new generation
  (`Log::restoreFrom`, `PimLog.cpp:564`), so the restored store takes the
  backup's copy ID and its old versions. **The default notebook** is made with
  a random ID on each new store (`PimStore::ensureDefaultNotebook`,
  `PimOrganise.cpp:57`), so two new stores have two different "Inbox"
  notebooks. **Deleting an item** also writes deletion markers for its links
  and changed occurrences (`PimStore::deleteItem`).
- **Open points inherited from `core-data-model`:** two copies with one copy
  ID (restore, or a store folder copied to another card); links to an item
  deleted on another copy are kept forever (orphan sweep); a bulk import must
  rebuild the time index once; RRULE `COUNT`/`UNTIL` with a time (a plugin
  concern, D18).

## Goals / Non-Goals

**Goals:**

- One sync protocol any two CrossPDA copies can speak, with the device the
  simple side: it never merges and stores only a few bytes per paired copy.
- Field-by-field merging that works on any copy from the records alone.
- A Kotlin store that reads and writes the same bytes as the firmware and
  passes the same fixtures.
- Device-side code small enough for the remaining flash and heap.

**Non-Goals:**

- Syncing attachments (proposal: out of scope).
- Device-to-device or phone-to-device sync without a hub in milestone 1.
- Rich Markdown rendering on the desktop; milestone 1 edits Markdown as text.
- Sync over USB or Bluetooth.

## Decisions

### D1. `hub/` is one Gradle build with a shared module and a desktop app

```
hub/
  settings.gradle.kts, gradlew        Gradle wrapper; JDK 17+
  shared/    Kotlin Multiplatform: commonMain = record codec, store, sync
             engine, protocol, merge; jvmMain = files, sockets, TLS
             (BouncyCastle); later androidMain
  desktop/   Compose Desktop app (screens, pairing, backup), depends on shared
```

`commonMain` has no UI and no platform calls, so the Android app adds an
`androidMain` and a UI module and reuses the rest. Tests read the repository's
`test/pim_fixtures/` directly, so a fixture change breaks both implementations
at once. CI gets a `hub` job running `./gradlew :shared:jvmTest
:desktop:check`.

*Alternatives:* a separate repository (owner chose a folder); one JVM module
(would be split for Android anyway).

### D2. The Kotlin store is a byte-for-byte port of the log format

The desktop keeps its store as the same append-only log files (`records-<N>.log`,
compaction, "compaction complete") in its app data folder, with an in-memory
index of every record. One codec (entry header, fields, CRC32, unknown fields
and flags kept) mirrors `lib/PimStore`'s rules: damage scanning, newest version
wins with origin as tie-break, the hybrid clock, the RRULE subset and D5's
field stamps.

Why the same files and not a database: fixtures, backups and the wire format
(D4) are all this byte format, so one codec serves all three, and the desktop
has the RAM to index everything as the device does. Copying a store folder
between machines is not a supported way to move data (backups are; D16 says
what happens if it is done anyway).

*Alternative:* SQLite (a second representation the fixtures would not cover).

### D3. Knowledge vectors: stored, and only ever raised

Each copy keeps, per origin, the highest version it has ever **received or
written** from that origin, whether or not that version won for its ID: its
**knowledge vector** (copy ID → version; a handful of entries). The vector is
stored (device: in the peers file, D11; hub: in its store folder) and only ever
raised. A sync sends exactly the records whose winning version is above the
receiver's entry for their origin.

This is safe because a copy's own versions only grow, records are sent in
ascending version order per origin, and the receiver raises its vector only
after a batch is safely written. So "I hold up to v from O" means "for every
record O wrote up to v, I hold that version or a newer one for the same ID"
(the prefix rule). On the **device**, a received version at or below what it
already holds for that ID is ignored (the vector is still raised); the
**hub** merges item and settings entries instead (D6). Vectors sent on the
wire add the sender's own copy ID at its clock, which the stored vector
leaves out. Records relayed from
a third copy keep their origin and version, so they travel on correctly.

The device computes what to send from the index (`LogSlot` has version and
origin): it first collects the IDs to send into a PSRAM list (16 B each), then
streams each record from the card by ID, so compaction moving entries cannot
break an export (and compaction is held during a session anyway, D12).

*Alternatives:* one "last synced version" per peer (loses relayed records); a
log position per peer (compaction moves entries); Merkle trees (more device
code for no gain at this size).

### D4. The wire protocol: TLS, length-prefixed messages, records in log format

Over one TCP connection inside TLS (D9), every message is a `u32` length
(little-endian, whole message), a `u8` type and a payload. Records travel as
complete log entries exactly as in `docs/pim-record-format.md`, so both sides
reuse their codec and the CRC checks every record end to end. A session:

1. **Hello** both ways: protocol version, format version, copy ID, knowledge
   vector, the list of settings areas this copy syncs (D13); the hub's Hello
   also carries its UTC time (D17). The hub checks that the device's copy ID is
   the one stored for the authenticated pairing (D10). A different protocol
   version ends the session with a clear message on both screens.
2. **Device → hub:** the records the hub lacks, in batches (at most 64 KB or 32
   records; an entry over 64 KB goes alone). The hub merges each record as it
   arrives (D6) and writes the result, then answers the batch with **Ack** once
   written durably.
3. **Hub → device:** the records the device lacks, merge results included, in
   batches; the device writes a batch with one card sync at its end
   (core-data-model D10's per-append sync is relaxed to per batch for received
   records) and acks.
4. **Done** both ways: final vectors and counts (sent, received, conflicts,
   restored), which the device shows.

While the hub works on a long batch it sends **Keepalive** every 10 s; every
step has a 30 s idle timeout. An entry may be up to 1 MiB; the device receives
each into a PSRAM buffer from `psramTryAlloc` and ends the session cleanly if
it can't. The protocol is documented in `docs/pim-sync-protocol.md`; both
implementations are tested against shared transcripts (D14).

*Alternatives:* HTTP + JSON (larger on the device, re-encodes every field);
CBOR or protobuf (a new codec on the device).

### D5. Field stamps: a record-format field for field-level merge (encoding to be reviewed with the owner at task 1.3)

The owner chose to add a field to records rather than keep old versions on the
hub. A plain "based on version" is not enough: it names an ancestor but not the
ancestor's field values. Instead each item and settings record carries, for
each field, the version at which that field last changed.

**Encoding** (proposed; the exact form is the owner's to confirm). Tag 65520
(`0xFFF0`) is reserved in every record type for **field stamps** and used by
item (`0x10`) and settings (`0x14`) records. Being the highest tag, it is
written last. Value:

| Size | Contents |
| --- | --- |
| 8 | `u64` stamped-for: the record version these stamps were written with |
| 8 | `u64` base: the stamp of every field not listed below |
| 10 × n | per listed field: `u16` tag, `u64` version of its last change |
| 34 (body only) | for tag 2 (body) instead: `u16` 2, `u64` version, `u64` its origin, `u64` based-on version, `u64` based-on origin |

- A listed tag with no field in the record means "removed at that version"
  (removing a role lists every tag it removed).
- A new record writes base = its version and lists nothing (16 B).
- **No format version bump.** Readers of format 1 keep tag 65520 as an unknown
  field and write it back unchanged, so older firmware still opens the store
  and saves. If older firmware edits a record, its stamps no longer match:
  stamped-for ≠ the entry's version, and the stamps are then treated as absent.
- **Records without valid stamps** (all records written before this change)
  count as every field stamped at the record's version, then merge by the
  normal field rules (so they usually take or lose all fields together), and
  bodies with different texts from different origins always produce a
  conflict note (nothing is lost).
- Notebooks, tags and links carry no stamps: they have few fields and stay
  whole-record newest-wins.
- **Stamps carry no origin.** Two copies can issue the same hybrid version,
  so an equal stamp does not prove an equal value: when stamps are equal and
  values differ, the value from the record with the higher origin wins (the
  record format's tie rule), decided 2026-12-24 (main agent default, owner may
  change); see D6. The tie goes by the merged records' origins, which may be
  hub re-issues, so with several hubs the surviving value can depend on
  merge order; copies still converge (Risks).

**Body conflicts need more than a time.** Two different body stamps don't say
whether one edit saw the other. So the body entry also carries what it was
based on: on a local body edit, the new entry's based-on is the previous body
stamp, unless that stamp is this copy's own (consecutive local edits keep the
same based-on). Two bodies conflict when their texts differ, their stamps
differ, their origins differ, and neither is based on the other's stamp.

**What every writer must do:** when saving an item or settings record, compare
each field with the stored version and update the stamps of changed fields.
On the device this is one more record read per save inside `PimStore` (the
stored version is read from the card; no new RAM index). Received records are
written with their stamps unchanged.

**Cost on the device:** 16 B per record, plus 10 B per field changed since
creation, plus 34 B once the body has been edited; a typical edited note about
60-80 B more on the card, nothing in the PSRAM index, and an estimated 1-2 KB
of flash (measured in task 2.3).

**Who merges:** still only the hub (D6). With stamps, merging needs only the
two records, so a phone hub can merge exactly the same way later, and the
device stays simple: it writes whatever newer version it receives.

*Alternatives:* a hub-side base store per peer (the first design; dropped by
the owner's choice, and it lost data if a session stopped between receiving
and merging); a based-on version only (cannot tell fields apart); per-field
origin on every field (8 more bytes per field for a rare tie).

### D6. The hub merges each record as it arrives

For an incoming record the hub holds a different version of:

- **the hub never ignores an entry by its version** (decided 2026-12-24, main
  agent default, owner may change). Versions from different copies don't show
  which edit saw which: the device may change the due date at D60 while the
  desktop changes the priority at H70, and ignoring D60 as "older" would lose
  the due date. So the hub merges every entry it doesn't already hold byte for
  byte (same origin and version). The stamp merge is idempotent, and an
  incoming entry the hub's record already covers merges to "no change", so
  this is safe and never ping-pongs. Only the **device** keeps record-level
  newest-wins: it receives merge results, which already contain everything;
- each field takes the value with the newer stamp; **equal stamps with
  different values** (two copies issued the same hybrid version) take the
  value from the record with the higher origin, as the record format breaks
  whole-record ties; equal stamps with equal values are the same value;
  unknown fields are fields by tag; role removal follows the
  listed removed tags; excluded dates (repeated) take the value with the newer
  stamp like any field; **after the field merge, a role the result doesn't
  have removes every field in its tag range, and the repeat rule goes with the
  last of task and event**, even where the other side's field stamp is newer
  (the record format's role rule; the removal keeps the newer of the two
  stamps). Found while writing the fixtures (task 1.4), 2026-12-24;
- bodies follow D5's conflict rule; a conflict keeps the body with the newer
  stamp on the item and saves the other as a conflict note (D7);
- if the result equals the incoming record **and the incoming entry wins by
  version over the hub's**, it is written as is (keeping origin and version);
  if it equals the hub's record **and the hub's entry wins by version**,
  nothing is written; otherwise the result is a new hub version with merged
  stamps, which goes back to the device in step 3 (tightened 2026-12-24 after
  review: a kept entry that loses by version would leave the other one
  showing);
- the hub's clock has already moved above the incoming batch (D17), so a new
  hub version is above both inputs;
- notebooks, tags and links (no stamps) stay whole-record newest-wins on the
  hub too.

Merging is idempotent: a record merged once and sent again changes nothing. So
an interruption anywhere leaves only complete, merged records, and the next
session resends what was not acked. Settings areas the hub doesn't sync are
skipped (still counted in the vector).

### D7. Conflict notes

The other body becomes a new note in a "Conflicts" notebook (fixed ID, so every
copy makes the same one), titled "<title> (conflict, <date>)", with source kind
"other", **private if the item is, or if it is a changed occurrence of a private
series** (as the device shows it; 2026-12-25 after review), and an `attached`
link to the item. The note and its link are written before the item's merge
result, so an interrupted merge is done again and finds the note
(`docs/pim-sync-protocol.md`, "Details settled while building the hub"). Its
ID is the first 16 bytes of `SHA-256(item ID ‖ both body stamps)`, so two hubs
or a replayed merge make the same note, not two. *Decided while writing the
fixtures (task 1.4), 2026-12-24, main agent default:* the notebook's fixed ID
is the first 16 bytes of `SHA-256("CrossPDA Conflicts")`; the body stamps go
in ascending order, each as `u64` version then 8-byte origin; the date in the
title is the hub's local date as `YYYY-MM-DD`; created and changed are the
merge time; the link's ID is the first 16 bytes of
`SHA-256("CrossPDA conflict link" ‖ note ID)`. If the incoming record already
equals the merge result (its body is the newer one), it is still written as
is (D6) and only the note and link are new hub versions. A conflict is
counted only when the note is new, so a replayed merge counts nothing.

### D8. Deletions and their markers

- A deletion marker wins over a record whose stamps are all at or below the
  marker's version. If the other side changed the record later, the record is
  kept and re-issued as a new hub version, and the result counts it restored.
  **Keeping it also brings back what the deletion took with it**, through
  **labelled markers** (decided 2026-12-24 after a second review, main agent
  decision, a small extension of the owner-approved field-stamp change; it
  replaces an earlier "consecutive versions" rule, which broke when a user
  unlinked something just before deleting, or when the hub had never held a
  link live):
  - every deletion marker `deleteItem` writes for a **link** or a **changed
    occurrence** carries tag 65521 **"deleted with"** = the ID of the item
    whose deletion took it (an occurrence's own links name the occurrence);
  - every marker the hub's **orphan sweep** writes carries tag 65522 **"swept
    for"** = the ID of the deleted item;
  - both kinds also keep **the deleted record's last fields**, so whoever keeps
    the item can bring the record back from the marker alone, even if it never
    held the record live (a link made and deleted between two syncs);
  - the item's own marker, and any marker a user's own unlink or delete
    writes, carries no label, so a deliberate unlink is never brought back.

  Bringing back item X re-issues, as new hub versions, exactly the records
  whose **current entry is a marker labelled with X** (either tag, written by
  any copy), from the fields the marker keeps, every field stamped at the new
  version; items first, then links, and a brought-back occurrence brings back
  its own labelled links in turn. No version arithmetic and no walk through
  the log. Format details: `docs/pim-record-format.md`, *Labelled deletion
  markers*.
- **Both directions:** the same happens when the hub holds the deletion (its
  own, or one it received earlier) and an incoming edit with newer stamps
  brings the item back.
- **Idempotent:** if the hub's entry already wins by version over an incoming
  marker, the item is not re-issued (it already wins everywhere); only
  records whose current entry is still a labelled marker come back. A
  replayed marker therefore changes nothing, and "restored" counts only
  writes.
- **Labels and compaction:** compaction copies entries unchanged, so labels
  stay as long as the marker; when D8's marker rule drops a marker (30 days,
  every peer covered) its label goes with it, and that record can no longer
  come back.
- Links whose item is deleted are deleted by the hub in the same merge (the
  orphan sweep), so devices never keep hidden links forever.
- Compaction (device and hub) drops a marker only when the copy has **at least
  one** pairing, every paired copy's stored vector covers the marker, and it is
  older than 30 days. With no pairings, markers are kept.
- Removing a pairing removes its vector. A copy that comes back after its own
  pairing was removed pairs again and syncs with normal vectors (nothing is
  resent wholesale, so nothing deleted comes back).
- **A copy offline past marker removal** would keep records the others have
  deleted. A marker is removed only when every paired copy's vector covers it,
  so a copy that stays paired can't miss a removal; the case arises only for a
  new pairing (a copy whose old pairing was removed, or one meeting this hub
  for the first time). So on **the first session of a pairing, whenever the
  hub has ever removed a marker**, the hub ends the session with its ID list
  (16 B per record), and the copy deletes, without markers, every record the
  hub's vector covers but the list lacks (decided 2026-12-24, main agent
  default, owner may change; `docs/pim-sync-protocol.md`). Only records the
  protocol syncs are considered (items, notebooks, tags, links, settings of
  shared areas); device-only settings are never listed and never deleted.

### D9. Pairing and encryption

**Pairing** (once): the desktop shows "Pair a device"; on the device the user
chooses Sync → Pair. Over a plain TCP connection: (1) desktop → device: a
commitment `SHA-256(desktop public key ‖ nonce)`; (2) device → desktop: device
X25519 public key and nonce; (3) desktop → device: its key and nonce (checked
against the commitment); (4) both show the same 6-digit code from `SHA-256` of
both keys and nonces; the user checks they match and confirms on both; (5)
each confirms with an HMAC over the transcript; only then both store the
pairing: a random 16-byte **pairing ID**, the pairing key
`HKDF-SHA256(shared secret, transcript)` (32 bytes), the other's copy ID and
name. The commitment stops a man in the middle from trying keys until codes
match. (The exact derivation is in `docs/pim-sync-protocol.md`: the pairing ID
is derived too, and the TLS PSK, the discovery key and the confirm key are
separate HKDF sub-keys of the pairing key.)

**Sessions:** TLS 1.2 with `TLS-ECDHE-PSK-WITH-AES-128-CBC-SHA256` and
encrypt-then-MAC: PSK identity = the pairing ID (random, not the copy ID),
key = the pairing key; mutual authentication by the key, forward secrecy by
ECDHE, no certificates. This is the only ECDHE-PSK suite family mbedTLS
offers; DHE-PSK with GCM exists but costs seconds of big-number maths. On the
device it is wolfSSL 5.7.2, which the firmware already links for News and
downloads, with the suite list restricted and encrypt-then-MAC compiled in
(`HAVE_ENCRYPT_THEN_MAC`, X4 Pro envs only); on the desktop BouncyCastle's TLS
(`bctls`; the JDK has no PSK). *Changed 2026-12-25 (owner):* the plan was
mbedTLS through `NetworkClientSecure::setPreSharedKey()`, but its SSL layer
measured about 89 KB of flash against wolfSSL's 0.8 KB, which the X4 Pro can't
spare. Pairing maths stays on mbedTLS's crypto. Task 1.1 confirms it on the
device before anything builds on it; fallback: our own AES-GCM framing keyed
from the pairing key.

**Where keys live (owner, 2026-12-24: on the card):** the copy ID stays where
it is today, in the store's log header, and the pairing ID and pairing key go
in the sync file in the store folder (D11), on the device and on the desktop
alike. Nothing is kept in NVS, so a factory flash keeps pairings and identity,
and the device follows the "CrossPDA data goes in the store" rule. The
consequence, stated plainly: anyone holding the card holds the pairing keys
(as they already hold every record), and **a cloned card carries the copy ID
and the pairings** (D16).

### D10. Pairings outlive copy IDs

A pairing is found by its pairing ID, not by copy ID. If an authenticated
Hello carries a different copy ID than the pairing stored (that copy was moved
or took a new ID, D16), the other side resets that pairing's **peer vector**
(sync file tag 4) to empty and its peer's own highest (tag 8) to 0, leaving
the knowledge vector alone, stores the new copy ID, and the session continues; records already
held are skipped by the version rule, so nothing duplicates.

### D11. Discovery and the device's sync files

**Discovery:** the device first tries each paired desktop's remembered address;
otherwise it broadcasts one UDP packet to port 47320 with a random nonce and no
identity. Each hub answers with its TCP port (47321) and, per pairing it holds,
`HMAC(discovery key, nonce)` truncated to 8 bytes (a sub-key of the pairing
key); the device recognises its hub
without either side revealing a fixed ID. In Pair mode the hub answers with its
name instead. A typed address covers networks that block broadcasts. *Not
mDNS:* tens of KB of flash.

**Sync file:** per pairing, the pairing ID, pairing key, the other copy's
copy ID and name, its last vector, **its last settings-area list** (so a newly
synced area is sent once, D13; added 2026-12-24, task 1.3), the remembered
address and the last session time go in the sync file `sync-peers-<N>.log` in the store folder (`/CrossPDA/` on the device,
the store folder on the desktop): an append-only file of small entries, each
with a length and a CRC32, the latest entry per pairing ID winning; a removed
pairing is an entry with a removal flag. When it grows past 16 KB it is
rewritten the way the store compacts: written in full to the next numbered
generation, which replaces the old one only once it has its "complete"
entry (as the log's rule) (a cut leaves the old file in use; no rename, as store files never are). The layout is added to `docs/pim-record-format.md` (task 1.3). It is
not synced and not part of store backups. The desktop keeps it in its store
folder rather than elsewhere so both implementations share one layout and one
behaviour, and a desktop store folder is complete on its own.

### D12. One session at a time, and no edits during it

On the device the Sync screen owns the screen until the session ends or the
user cancels (cancel waits for the current batch, then closes cleanly), so no
edit can race the session; compaction and backups are held too. The hub runs
one session at a time (a second device is told "busy, try again"); edits made
in the desktop UI during a session are queued and saved as normal edits right
after it, and the hub's compaction waits for the session.

### D13. Settings areas and the PIN

- **Synced areas:** area 1 (store: default notebook, custom field labels) and
  the new area 13 (below), both ways. Other areas stay on each copy; the hub
  never sends them and ignores them when received. Hello lists the synced
  areas; when a copy's list gains an area, the other side sends that area's
  record once regardless of vectors, so adding areas later works.
- **The PIN becomes its own synced record:** new settings area 13, "shared
  security" (area 12 is already the calculator, kept on the device; corrected
  2026-12-24 while writing the record format), tag 1 = the PIN in area 7's existing 52-byte PBKDF2 form. Firmware
  reads area 13 first and falls back to area 7 tag 4 (stores written before
  this change); setting or removing the PIN writes area 13 and drops area 7's
  copy. Both copies can change it; newest stamp wins. **An existing PIN moves**
  (2026-12-24 after review): the device, opening a store with area 7 tag 4 and
  no area 13 record, writes area 13 with it and drops tag 4, so it reaches the
  desktop. The hub writes area 13 only when its user sets or removes the PIN;
  a default record would mean "no PIN" and could remove the device's.
- **A PIN changed on the desktop** reaches the device at the next sync; until
  then the device still uses its old PIN. When a received area 13 changes the
  PIN, the device hides private items again (as at a lock) so the new PIN is
  needed. The desktop does the same when a sync brings a new PIN.
- **The default notebook (owner confirmed, 2026-12-24):** on the first session
  of a new pairing, **if the two default notebooks have different IDs** (after
  a re-pairing they already share one), the desktop adopts the device's Inbox
  and default notebook: the hub moves the items of its own default notebook into the
  device's, deletes its own, and takes the device's area 1 default, so one
  "Inbox" remains. **The device's area 1 values win for the whole area** on
  that first session (custom field labels too), consistent with the Inbox
  adoption (decided 2026-12-24, main agent default, owner may change); later
  sessions merge area 1 normally.

### D14. Testing

- **Store:** the Kotlin store passes every `test/pim_fixtures/logs` and `rrule`
  fixture, plus byte-for-byte round trips; new fixtures for field stamps
  (valid, stale, absent).
- **Export fixtures:** stores plus a vector and the exact records to send, run
  by both the C++ store and the Kotlin store.
- **Merge fixtures:** pairs of records (with and without stamps) and the
  expected results, conflict notes and counts, including private items keeping
  their flag and a record kept against a deletion bringing its links back.
- **Transcripts:** the C++ device session writes byte transcripts (plain, no
  TLS); a Kotlin fake device replays them against the hub and a fake hub plays
  the hub side to the C++ device.
- **Pairing vectors:** fixed keys and nonces with the expected code, pairing
  key and discovery HMAC, checked by both.
- **Interruptions:** cut sessions at every message boundary, including between
  a hub receiving a record and writing its merge, on both sides.
- **End to end:** a PC test runs the C++ device session (host build, plain TCP)
  against the Kotlin hub over localhost. TLS-PSK and Wi-Fi are **device**
  checks.

### D15. Restore: "Restore from backup" and "Restore latest"

Both copies offer both modes (owner); neither is a byte copy any more, and
neither changes the copy ID.

- **Stamps, both modes** (2026-12-24 after review): every restored field is
  stamped at the new version. The body entry is written **like a local edit
  of the current body** (writer rule: origin this copy, based-on kept from the
  current body when that body is this copy's own) **unless the current body
  came from another copy**: then it is based as if the backup's text were
  typed again on top of the backup's body (the backup body's stamp if another
  copy wrote it, else that body's based-on). Result:
  - text another copy typed since the backup **and not edited here** conflicts
    at the hub and is kept as a conflict note, even if it had synced here;
  - text this copy edited since the backup is replaced, **including an edit
    of text that came from another copy**: once edited here it counts as this
    copy's text (owner confirmed, 2026-12-24); the restored body is based on
    what that edit was based on, so the hub sees no conflict whether or not
    the edit had reached it.

  (Basing it always on the current body would hide unedited text from other
  copies once synced; making the note on the device instead would put merging
  on the device, against D5.)
- **Restore from backup** (the backup wins): every record in the backup is
  written into the live log as a new version under this copy's identity; records in the store but not in the backup get deletion markers. The
  next sync spreads this to every paired copy. Short fields edited elsewhere
  since are overwritten by the backup's values; only note text typed on other
  copies since, and not edited on the restoring copy, is kept, as conflict
  notes (D5) (owner confirmed, 2026-12-24). **Note text edited on the
  restoring copy since the backup is replaced**, a true rollback there, even
  an edit of text that came from another copy (owner confirmed, 2026-12-24).
- **Restore latest** (bring back what was lost): records that are in the
  backup but deleted (marker) or missing in the store are written back as new
  versions; everything else is left alone.
- **Settings records**, the device-only areas included, are restored like any
  other record in both modes (decided 2026-12-24, main agent default, owner may
  change).

Both stream the backup entry by entry (no second copy of the store in RAM),
run with sync and compaction held, and end with a normal compaction. The
existing device restore (`Log::restoreFrom` byte copy) is replaced; the format
doc's restore paragraph changes accordingly. Backups keep their format, so old
backups restore in both modes.

### D16. Copied stores: detect what can be detected, document the rest

With the copy ID and pairings on the card (D9), copying a store folder, or
cloning the card, gives two machines one copy ID and the same pairings. Binding
the copy ID to the machine is no longer possible, so:

- **Detected:** the hub stores, per pairing, the highest version it has
  received from that peer's own copy ID. A Hello whose vector claims less for
  its own copy ID (the peer went backwards: an old card copy or a clone), or a
  received record with the same origin and version as one the hub holds but
  different bytes (two machines issued the same version), makes the hub refuse
  the session with "This device's data looks copied from another device or an
  old card".
- **The way out:** the device's Sync screen offers "Reset sync identity": a
  new copy ID (written by a compaction into a new generation) and all
  pairings dropped, then pair again. Records keep their origins, and the next
  sync with normal vectors skips what the hub already holds (D10).
- **Not detectable:** a clone whose new versions all happen to be above what
  the hub has seen and never collide with the original's. Both machines'
  records then mix under one origin and the prefix rule (D3) no longer holds,
  so an edit can be lost. This is a recorded limitation; HANDOVER and the
  device's Restore help say: **restore from a backup instead of copying the
  store folder or cloning the card**.
- Restoring a backup (D15) never changes the copy ID and is always safe.

### D17. Clocks

The hub's Hello carries its UTC time; the device sets its trusted time from it
when its own is unknown or more than 2 minutes off (it already trusts NTP the
same way). **A receiver refuses entries whose version's time part is more
than 24 hours ahead of its trusted time** (decided 2026-12-24, main agent
default, owner may change): the session ends with Abort "clock ahead",
nothing from that batch is written, and both screens tell the user to fix the
named copy's clock. A device without trusted time first sets it from the hub's
Hello, then applies the rule. The store's open rule (the clock starts above
the highest version in the log) is unchanged, so no clock is ever capped.

**Received versions move the clock** (both sides; 2026-12-24 after review):
once a batch passes the check, the receiver moves its version clock above
every version in it before writing. Otherwise a device clock 90 s ahead
(allowed) sends D(t+90 s), the hub's merge result H(t+5 s) loses to it by
version, and the hub's part of the merge disappears. So a merge result is
above both inputs. Today `VersionClock::observe`
(`lib/PimStore/include/PimIds.h:37-45`) is called only at the log scan; task
2.5 calls it for received entries.

*Known consequence, accepted for milestone 1* (2026-12-24 after review, main
agent default, owner may change; Risks): a copy that has already issued
versions far ahead (its clock was wrong when it wrote them) keeps a clock
that far ahead, because the open rule starts above them, so its syncs are
refused until real time catches up.

### D18. Later milestones

After milestone 1, in order: the plugin host and external-ID records
(`hub-plugins`, then `joplin-plugin`), Share to CrossPDA, weather on sync,
packaging polish (tray icon, start at login, signed installers). Each gets its
own task group and design notes when it starts.

## Risks / Trade-offs

- [A copied store level with the original goes undetected] → a card copy whose
  clock matches the original's issues the same versions, which the hub's
  vector already covers, so they are never sent and D16's byte check never sees
  them; the two copies then differ silently on those records. D16 still catches
  a copy that is behind (at Hello) and any differing entry that is sent.
  Accepted for milestone 1 (found 2026-12-25 while building group 5;
  `docs/pim-sync-protocol.md`, "Details settled while building the hub").
- [Flash: 35 KB left on `x4pro`, now shared with the stamps code] → per-task
  budget (stamps ~2 KB, `lib/PimSync` + job ~12 KB, screen ~4 KB, pairing
  maths ~3 KB), measured after every device task; stop and report before
  exceeding.
- [Internal heap for TLS] → refuse below the measured need, worker stack 20 KB
  as News, no other network job at the same time; heap figures recorded on the
  device.
- [mbedTLS/BouncyCastle PSK interop] → task 1.1 first; fallback in D9.
- [Stale stamps after an older firmware edits] → detected by stamped-for and
  treated as no stamps (every field at the entry's version, then the normal
  field merge; differing bodies kept as conflicts).
- [Extra card read per save on the device] → one record read, milliseconds;
  measured in task 2.3.
- [Pairing keys and copy ID on the card (owner's choice): a cloned card shares
  them] → D16's detection and "Reset sync identity", plus the documented rule
  to restore from backups instead of copying store folders.
- [Labelled deletion markers keep the deleted link's or changed occurrence's
  fields until the marker is dropped (D8)] → links are about 60 B; a changed
  occurrence is usually small; dropped with the marker after 30 days.
- [The PSK identity (the pairing ID) is sent in clear in every TLS handshake,
  so a watcher on the network can tell that the same pairing syncs again] →
  accepted for milestone 1 (decided 2026-12-24, main agent default, owner may
  change); a later protocol version can derive a per-session identity from
  the pairing key and a nonce.
- [A copy that once issued versions more than a day ahead is refused (Abort 9)
  until real time catches up, even after its clock is fixed (D17)] → accepted
  for milestone 1 (2026-12-24 after review, main agent default, owner may
  change); it needs a clock wrong by over a day while editing. Later: re-issue
  the far-future records at the corrected time, or cap the open rule.
- [Discovery tags are linkable: anyone can send kind 1 requests with a fixed
  nonce and get the same tags each time, so they can tell the same hub and
  pairings are present over time] → accepted for milestone 1; nothing else is
  revealed. A later version can add a hub-side nonce to the reply.
- [Equal-stamp ties go by the merged records' origins, so with several hubs
  the surviving value can depend on merge order] → copies still converge;
  accepted, as it needs two copies issuing the same millisecond and counter
  for one field.
- [Broadcasts blocked; Windows firewall prompt] → remembered and typed
  addresses; first-run explanation.
- [Two hubs merging the same conflict] → deterministic merge and conflict-note
  IDs; revisit in `android-hub`.

## Migration Plan

Existing device stores need nothing: records without stamps merge
whole-record, and stamps appear as records are edited. The PIN moves to area 13
on its next change and is read from area 7 until then. The first sync with a
new hub sends everything. Device changes ship under `CROSSPDA_PIM`; older and
newer copies refuse each other by protocol version.

## Open Questions

- Default ports (47320/47321), the 30-day marker age and the 16 KB peers-file
  limit can be tuned after the device tests.
- Further synced settings areas (appearance, calendar views, new items) can be
  added later through Hello's area list.
- Code signing for the Windows installer (needs a certificate; later).
