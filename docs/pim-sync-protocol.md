# CrossPDA sync protocol

This is the byte-level contract for syncing two copies of a CrossPDA store:
the X4 Pro (the **device**) and the desktop app (the **hub**). The device
firmware (C++, `lib/PimSync`) and the hub (Kotlin, `hub/shared`) must both
follow it, and are tested against the same fixtures and transcripts
(`test/pim_fixtures/sync/`). The design reasons are in
`openspec/changes/hub-sync/design.md` (D3, D4, D6, D8–D13, D16, D17); the
requirements are in its `pim-sync` spec. The records themselves, field stamps
included, are described in `docs/pim-record-format.md`.

**Protocol version: 1.**

Rules that apply everywhere:

- **Integers are little-endian.** Text is UTF-8 with no terminator, preceded
  by its length.
- **A copy ID is the 8 bytes stored in the log** (the entry header's origin),
  sent in stored order, never reinterpreted as a number. Versions are `u64`.
- **Records travel as complete log entries**, byte for byte as in the record
  format (magic, length, type, flags, ID, origin, version, fields, CRC32). A
  receiver checks each entry's CRC and length as it would when reading a log.
- Choices this document makes where the design is silent are marked
  *decided here*, with the reason. Points where the design or the spec need
  attention are listed under [Open points](#open-points).

## Roles and ports

| Who | Role |
| --- | --- |
| Device | Always the client. It starts every exchange when the user chooses Sync, Pair or Wait for computer (the desktop then says when to start, see [Waiting for the desktop](#waiting-for-the-desktop)). It never listens on the network. |
| Hub | Listens. Runs one sync session at a time. |

| Port | Protocol | Used for |
| --- | --- | --- |
| 47320 | UDP | Discovery (device broadcasts, hubs answer). |
| 47321 | TCP + TLS | Sync sessions. |
| 47322 | TCP, plain | Pairing, only while the hub shows "Pair a device". |

The port numbers are provisional (design "Open Questions") and may change after
the device tests. Port 47322 is *decided here*: pairing runs before any key
exists, so it can't share the TLS port without guessing from the first bytes
which protocol a client speaks; a separate port that is open only during
pairing also keeps the hub's exposed surface small.

## Discovery

The device tries, in order:

1. Each paired hub's **remembered address** (kept in the sync file): a TCP
   connect to port 47321 with a 3 s timeout.
2. A **UDP broadcast** to `255.255.255.255:47320`, sent up to 3 times 1 s
   apart; replies are collected for 3 s in all.
3. An **address typed by the user** (for networks that block broadcasts).

The broadcast carries a random nonce and no identity, so a listener learns
nothing about the device. A hub recognises its paired devices only through the
HMAC in its reply.

**Request** (device → broadcast), 22 bytes:

| Offset | Size | Field | Notes |
| --- | --- | --- | --- |
| 0 | 4 | magic | ASCII `CPDS` (`0x43 0x50 0x44 0x53`). |
| 4 | 1 | kind | 1 = looking for a paired hub, 2 = looking for a hub to pair with. |
| 5 | 1 | protocol version | 1. |
| 6 | 16 | nonce | Random, new for each Sync or Pair. |

**Reply** (hub → the request's source address and port):

| Offset | Size | Field | Notes |
| --- | --- | --- | --- |
| 0 | 4 | magic | `CPDS`. |
| 4 | 1 | kind | Same as the request. |
| 5 | 1 | protocol version | The hub's. |
| 6 | 2 | port | `u16`: 47321 for kind 1, 47322 for kind 2. |
| 8 | … | kind 1: `u8` n, then n × 8 bytes | One tag per pairing the hub holds: the first 8 bytes of `HMAC-SHA256(discovery key, "CrossPDA discover" ‖ nonce)` (the discovery key is derived from the pairing key, see *Pairing*). |
| 8 | … | kind 2: `u8` length, name | The hub's name (UTF-8, at most 64 bytes). |

- A hub with no pairings ignores kind 1. A hub answers kind 2 only while
  "Pair a device" is open.
- The device computes the tag for each of its pairings and connects to the
  first reply that carries one of them. A reply with a different protocol
  version is shown as "The desktop app needs updating" (or the firmware).
- **Accepted limitation (milestone 1):** anyone on the network can send kind 1
  requests with a nonce of their choosing; the same nonce always gives the
  same tags, so they can tell over time that the same hub, with the same
  pairings, is present. They learn nothing else: no copy IDs, names or keys
  (design Risks).
- String constants in this document (such as `"CrossPDA discover"`) are their
  ASCII bytes with no length and no terminator.

## Pairing

Pairing runs once per device–hub pair, over plain TCP to port 47322. It agrees
a key that only the two copies know and that a man in the middle cannot learn
without the user seeing different codes (design D9).

**Cryptography:** X25519 key pairs (new for each pairing, thrown away after),
SHA-256, HMAC-SHA256, HKDF-SHA256 (RFC 5869). Public keys are 32 bytes, nonces
16 bytes (*decided here*: 128 random bits are plenty for a one-time nonce).

**Steps** (all messages use the [framing](#framing) below):

| # | Direction | Message | Contents |
| --- | --- | --- | --- |
| 1 | device → hub | PairHello | protocol version, device copy ID, device name |
| 2 | hub → device | PairCommit | protocol version, hub copy ID, hub name, commitment = `SHA-256(hubPub ‖ hubNonce)` |
| 3 | device → hub | PairKey | devicePub, deviceNonce |
| 4 | hub → device | PairReveal | hubPub, hubNonce; the device checks them against the commitment |
| 5 | both | (screen) | Both show the same 6-digit code; the user checks they match and chooses Confirm on each |
| 6 | device → hub | PairConfirm | sent after the device's user confirms |
| 7 | hub → device | PairConfirm | sent after the hub's user confirms **and** the device's PairConfirm checked out; the hub stores the pairing first |
| 8 | device | — | The device checks the hub's PairConfirm, stores the pairing, shows "Paired", and closes |

Either side may send **PairCancel** at any point; the other shows why and
closes. The commitment in step 2 fixes the hub's key before it sees the
device's, so an attacker in the middle gets one guess at the code (1 in a
million).

**Derived values.** Let the transcript `T` be:

```
"CrossPDA pair v1" ‖ deviceCopyId ‖ hubCopyId
  ‖ u8 len ‖ deviceName ‖ u8 len ‖ hubName
  ‖ devicePub ‖ hubPub ‖ deviceNonce ‖ hubNonce
```

- `shared = X25519(own private key, other public key)`. An all-zero result
  ends pairing (PairCancel, reason 3).
- `salt = SHA-256(T)`.
- **Code** = (first 4 bytes of `SHA-256("CrossPDA pair code" ‖ T)` read as a
  `u32`) mod 1,000,000, shown as 6 digits with leading zeros.
- **Pairing key** = `HKDF-SHA256(IKM = shared, salt, info = "CrossPDA pairing key", L = 32)`.
- **Pairing ID** = `HKDF-SHA256(IKM = shared, salt, info = "CrossPDA pairing id", L = 16)`.
  *Decided here:* derived rather than chosen by one side, so no extra message
  is needed and both sides get the same value; it is as random as the key.
- **Sub-keys** (decided 2026-12-24 after review, main agent default): each
  use gets its own key, derived from the pairing key, so a value seen in one
  use is no help in another. With `HKDF-SHA256(IKM = pairing key, salt =
  empty, info, L = 32)`: the **PSK** (info `"CrossPDA psk"`), the **discovery
  key** (`"CrossPDA discovery key"`) and the **confirm key** (`"CrossPDA
  confirm key"`). Only the pairing key is stored; the sub-keys are derived when
  needed.
- **PairConfirm value:** device: `HMAC-SHA256(confirm key, "CrossPDA device confirm" ‖ salt)`;
  hub: the same with `"CrossPDA hub confirm"`.

The names are part of `T` (*decided here*), so an attacker can't change the
name a user sees without changing the code. A name is UTF-8, 1 to 64 bytes; a
PairHello or PairCommit with a longer or empty name is refused with
PairCancel 6.

**What each side stores** (in the sync file, `docs/pim-record-format.md`):
the pairing ID, the pairing key, the other's copy ID and name, an empty vector,
the other's address (device only), and no last session yet.

If the hub's final PairConfirm is lost, the hub holds a pairing the device
doesn't; the device's next Sync finds no match and the user pairs again. The
hub's stale pairing stays until the user removes it.

**Timeouts:** 10 s per message, except steps 5–7, which wait up to 120 s for
the user.

## Session security

A sync session is **TLS 1.2** on TCP port 47321 with exactly one cipher suite:

- `TLS-ECDHE-PSK-WITH-AES-128-CBC-SHA256` (`0xC037`), with the
  encrypt-then-MAC extension (RFC 7366) required.
- **PSK identity:** the pairing ID as 32 lowercase hexadecimal characters.
  *Decided here:* TLS libraries' PSK callbacks (wolfSSL's on the device) take
  the identity as a C string, so raw bytes (which may contain zero) can't be
  used.
- **PSK:** the 32-byte PSK sub-key (see *Pairing*).
- Key exchange groups: x25519, then secp256r1.
- No certificates. The key authenticates both sides; ECDHE gives forward
  secrecy.
- No renegotiation. *Decided here (2026-12-25):* the device's ClientHello has
  no `renegotiation_info` extension or SCSV (RFC 5746), and the hub accepts
  that, since neither side renegotiates.

A hub that doesn't know the identity fails the handshake, so an unpaired device
gets no data. A machine pretending to be the hub doesn't have the key, so the
device's handshake fails and the device sends nothing (spec `pim-sync`
scenarios "Unpaired desktop" and "Unpaired device").

**Accepted limitation (milestone 1):** the PSK identity is sent in clear in
every handshake, so someone watching the network can tell that the same
pairing syncs again; nothing else is revealed. A later protocol version can
derive a per-session identity from the pairing key and a nonce (design Risks;
decided 2026-12-24, main agent default, owner may change). Task 1.1 confirms this
suite on the device; if it fails, design D9's fallback (AES-GCM framing keyed
from the pairing key) replaces this section in a new protocol version.

**Device TLS library (owner, 2026-12-25):** the device uses the firmware's
wolfSSL 5.7.2 (already linked for News and downloads), not mbedTLS's SSL layer
through `NetworkClientSecure`, which would add about 89 KB of flash. The
X4 Pro build enables `HAVE_ENCRYPT_THEN_MAC` (`platformio.ini` `[crosspda]`);
PSK, AES-CBC, SHA-256, x25519 and secp256r1 are already on. The device's
ClientHello offers x25519 then secp256r1 and encrypt-then-MAC, and the device
drops a session whose handshake did not agree encrypt-then-MAC. Pairing maths
(X25519, HKDF, HMAC) stays on mbedTLS's crypto, as before.

TLS connect and handshake: 5 s to connect, 15 s for the handshake.

## Framing

Every message, in pairing and in sessions, is:

| Size | Contents |
| --- | --- |
| 4 | `u32` length: the whole message in bytes, **including these 4 bytes** |
| 1 | `u8` type |
| n | payload |

- *Decided here:* the length includes itself, like the length in a log entry.
- The smallest message is 5 bytes (no payload). The largest is 1,048,587
  bytes: a Batch holding one 1 MiB entry (5 + 4 + 2 + 1,048,576). A length
  outside 5–1,048,587 is a protocol error.
- A receiver ignores bytes after the payload fields it knows (*decided here*:
  lets a later version add fields at the end without a new protocol version).
  A payload shorter than its fields is a protocol error.
- An unknown message type is a protocol error in version 1.

## Common encodings

| Name | Encoding |
| --- | --- |
| copy ID | 8 bytes, as stored in the log. |
| pairing ID | 16 bytes. |
| time | `i64` milliseconds since 1970-01-01 UTC; 0 = unknown. |
| text | `u16` length, then UTF-8 bytes. |
| area list | `u8` count, then count × `u8` settings area number, ascending. |
| vector | `u16` count, then count × (copy ID, `u64` version), copy IDs ascending as unsigned bytes; at most 256 entries. A copy ID not listed means version 0. |
| counts | `u32` each. |

## Messages

| Type | Name | Direction | Payload |
| --- | --- | --- | --- |
| `0x01` | Hello | both | see below |
| `0x02` | Batch | both | `u32` sequence, `u16` entry count, entries |
| `0x03` | Ack | both | `u32` sequence |
| `0x04` | Keepalive | both | none |
| `0x05` | End | both | vector |
| `0x06` | IdList | hub → device | `u32` chunk, `u8` last (1 = last chunk), `u32` n, n × 16-byte record IDs |
| `0x07` | Done | both | see below |
| `0x08` | Abort | both | `u8` code, text (reason for logs) |
| `0x09` | Wait | device → hub | none: the device waits for the hub's Go ([Waiting for the desktop](#waiting-for-the-desktop)) |
| `0x0A` | Go | hub → device | none: start a session now |
| `0x20` | PairHello | device → hub | `u16` protocol version, copy ID, text name |
| `0x21` | PairCommit | hub → device | `u16` protocol version, copy ID, text name, 32-byte commitment |
| `0x22` | PairKey | device → hub | 32-byte public key, 16-byte nonce |
| `0x23` | PairReveal | hub → device | 32-byte public key, 16-byte nonce |
| `0x24` | PairConfirm | both | 32-byte HMAC |
| `0x25` | PairCancel | both | `u8` reason: 1 user cancelled, 2 codes didn't match, 3 key or commitment check failed, 4 confirm check failed, 5 timeout, 6 malformed message (e.g. a name longer than 64 bytes) |

**Vectors on the wire** (Hello, End and Done) are the sender's knowledge
vector **with the sender's own copy ID added at its clock**. The stored
vector leaves this copy's own entry out (record format, *Sync file*), so
without it the receiver could not know how far it holds the sender's own
records.

*Decided here:* End, IdList, Abort, the pairing messages and the per-batch
sequence numbers. Wait and Go come from the hub-desktop-redesign change
(design D13). The design names Hello, Batch, Ack, Keepalive and Done; End
separates "my changes are all sent" from the final Done, and Abort carries
every refusal and error with one code table.

### Hello

| Size | Field | Notes |
| --- | --- | --- |
| 2 | protocol version | 1. |
| 2 | format version | The record format version this copy writes (1). |
| 8 | copy ID | The sender's store copy ID (its log header's origin). |
| 16 | pairing ID | Must equal the TLS PSK identity (decoded from hex). |
| 8 | time | The sender's UTC time; the device sends 0 if its clock is unknown. |
| 1 | role | 1 device, 2 hub. |
| 1 | flags | 0; reserved. |
| … | area list | The settings areas this copy syncs (design D13): `1, 13` in version 1. |
| … | vector | The sender's knowledge vector, its own copy ID included (see above). |

*Decided here:* the pairing ID is in Hello as well as in TLS, so an
implementation whose TLS library can't report the PSK identity back can still
find the pairing; the hub checks the two agree. The device's time is in its
Hello too, so the hub can warn about a device clock that is far off.

### Done

| Size | Field | Notes |
| --- | --- | --- |
| … | vector | The sender's vector at the end of the session. |
| 1 | flags | 0; reserved. |
| 4 | merged | Hub only (device sends 0): records received from the device and merged. |
| 4 | sent | Hub only: records sent to the device. |
| 4 | conflicts | Hub only: conflict notes made (design D7). |
| 4 | restored | Hub only: records kept against a deletion (design D8). |

### Abort codes

| Code | Meaning | Shown as |
| --- | --- | --- |
| 1 | Busy: the hub is in another session | "The desktop is busy. Try again." |
| 2 | Protocol versions differ | "Update the desktop app or the firmware." |
| 3 | The other copy writes a newer record format | Same as 2. |
| 4 | Looks copied (design D16) | "This device's data looks copied from another device or an old card." with Reset sync identity |
| 5 | Pairing not found, or Hello's pairing ID differs from the TLS identity | "Not paired. Pair again." |
| 6 | Can't store: out of memory, card or disk error | "Sync failed: could not save." |
| 7 | Cancelled by the user | — |
| 8 | Protocol error: a malformed or unexpected message | "Sync failed." |
| 9 | Clock ahead: a received entry's version is more than 24 hours ahead of the receiver's trusted time (design D17) | Receiver: "The clock on <other copy> is more than a day ahead. Fix it, then sync again." Sender: "This copy's clock looks more than a day ahead of <other copy>. Fix it, then sync again." |

A copy that ends a session for a reason of its own (an idle timeout, a lost
connection) closes without Abort; the other side sees the connection close.

## Session

After the TLS handshake:

1. **Device → Hello.**
2. **Hub checks** the Hello, in this order, and answers with Abort or its own
   Hello:
   - another session running → Abort 1;
   - protocol version differs → Abort 2; format version higher than the hub's
     → Abort 3;
   - pairing ID not the TLS identity → Abort 5;
   - copy ID different from the one stored for this pairing → the hub resets
     that pairing's **peer vector** (sync file tag 4) to empty and its
     **peer's own highest** (tag 8) to 0, and stores the new copy ID; the
     knowledge vector is not touched
     (design D10), and skips the next check;
   - the device's vector entry for its own copy ID is lower than the highest
     version the hub has received from that copy ID → Abort 4 (design D16);
   - otherwise → **Hub → Hello** (with the hub's UTC time).
3. **Device checks** the hub's Hello: versions as above (Abort 2 or 3); the
   pairing ID; a hub copy ID different from the stored one → the device resets
   this pairing's peer vector (tag 4) and peer's own highest (tag 8) and
   stores the new copy ID. It then sets
   its clock if needed ([Clocks](#clocks)).
4. **Device → hub: changes.** Batches of the records the hub lacks
   ([What to send](#what-to-send)), each answered by **Ack** before the next is
   sent. Then **End** with the device's vector as it was when it chose what to
   send ([End and Done](#end-and-done-the-vectors)).
5. **Hub → device: changes.** Batches of the records the device lacks, merge
   results included, each answered by **Ack**. Then **End** with the hub's
   vector as it was when it chose what to send.
6. **Hub → device: IdList** chunks, only when needed
   ([First session of a pairing](#first-session-of-a-pairing)).
7. **Hub → Done** with the counts. **Device → Done.** The device then closes
   the connection and shows the result: sent (its own count of records sent in
   step 4), received (records it wrote in step 5), conflicts and restored
   (from the hub's Done).

Only one batch is unacknowledged at a time (*decided here*: the device can't
buffer more, and acks are cheap next to a card sync).

### Batches

- A Batch holds at most 32 entries and at most 65,536 bytes of entries. An
  entry over 65,536 bytes is sent alone in its own Batch.
- `sequence` starts at 1 in each direction of each session and goes up by 1;
  an Ack names the sequence it answers. An Ack for any other sequence is a
  protocol error.
- **The hub** merges each entry as it arrives (design D6) and writes the
  result, then makes the batch durable (its files flushed and synced) and only
  then sends Ack.
- **The device** writes each newer entry as received (it never merges), then
  syncs the card once for the whole batch, rebuilds its time index once, and
  then sends Ack.
- After making a batch durable, the receiver raises its vector: for each
  origin in the batch, to the highest version of that origin in the batch.
  It stores the raised vector before sending Ack.

### What to send

A sender sends exactly the records whose **winning entry** (the one that wins
for its ID, record format rules) has a version above the receiver's vector
entry for that entry's origin. The receiver's vector comes from its Hello.

- Records are sent in **ascending version order** (*decided here*: ascending
  overall is ascending per origin, which the prefix rule needs, and is one
  sort).
- Deletion markers, links, tags, notebooks and settings records are records
  like any other.
- Settings records are sent only for areas in **both** Hello area lists. An
  area that is in both lists now but wasn't at the last completed session with
  this pairing is sent once whatever the vectors say (design D13). Each side
  stores the other's last area list with the pairing, in the sync file
  (design D11; layout in task 1.3).
- The device collects the IDs to send first (from its index) and then reads
  each record from the card by ID, so nothing depends on log positions.
- **Nothing newer than the chosen moment** (*decided here*, design D15): the
  list, each listed record's version and origin, and the sender's vector are
  taken together, in one store step. A batch carries only the version chosen
  then: a record whose version or origin changed after the list was chosen (a
  background sync lets the device edit meanwhile) is left for the next
  session, and a record removed meanwhile is skipped. (Comparing with the
  vector instead would wrongly skip records whose origin the vector doesn't
  name, for example after a reset of the sync identity.) Otherwise an
  acked batch or End could raise the receiver's vector past records that
  were never sent. Both sides follow this; the hub queues edits during a
  session, so on the hub nothing changes meanwhile.
- In step 5 the hub uses the device's Hello vector. Records the device sent in
  step 4 are at or below that vector, so they don't come back; merge results
  are new hub versions, so they do.

### Receiving a record

Every received entry's version counts when the vector is raised, whatever
happens to the entry itself.

**The clock moves forward first** (both sides; decided 2026-12-24 after
review, main agent default). Once a batch has passed the clock-ahead check
([Clocks](#clocks)), the receiver moves its version clock above the highest
version in the batch before writing anything from it. Every version it issues
afterwards (a merge result, a re-issue, a sweep marker, a local edit) is then
above every entry it holds, so **a merge result is above both inputs** and
wins on every copy. Without this, a device clock 90 s ahead (allowed) would
send D(t+90 s), the hub's merge result H(t+5 s) would lose to it by version,
and the hub's part of the merge would be hidden everywhere. Today the
firmware's `VersionClock::observe` (`lib/PimStore/include/PimIds.h`) is
called only when the log is scanned at open; task 2.5 calls it for received
entries too.

**The device** (record-level newest-wins; it never merges):

- if it already holds an entry for that ID that wins over or equals the
  incoming one (higher version, or the same version and an origin at least as
  high, compared as in the record format), the entry is **ignored**;
- otherwise it writes the entry unchanged (origin, version, field stamps and
  unknown fields kept).

This is enough on the device because what it receives are the hub's merge
results, which already contain every field change the hub knows.

**For item and settings records, the hub never ignores an entry by its
version** (decided 2026-12-24, main agent default, owner may change).
Notebooks, tags and links carry no stamps: the hub treats them as the device
does (ignored when its held entry wins or equals, else written), apart from
the orphan sweep and bringing back what a deletion took, through labelled deletion markers (design D8; record format, *Labelled deletion markers*). Versions from different copies don't show
which edit saw which: if the device changed a task's due date at version D60
while the desktop changed its priority at H70, ignoring D60 as "older" would
lose the due date. So the hub:

- ignores the entry only if it already holds **the same origin and version
  with the same bytes**;
- ends the session with Abort 4 if it holds the same origin and version with
  **different bytes** (design D16); batches already acked stay;
- otherwise **merges** it (design D5–D8) and writes:
  - the incoming entry unchanged, only if it equals the result **and** wins
    by version over the hub's entry;
  - nothing, only if the hub's entry equals the result **and** wins by
    version over the incoming one;
  - otherwise a new hub version holding the result (above both, by the clock
    rule above). This covers a result equal to one side that would still lose
    to the other by version: writing it as is, or nothing, would leave the
    loser's version showing on copies that hold both.

  The merge is idempotent, so a resent entry changes nothing, and a merge
  result never travels back as a change.

**Equal stamps, different values** (two copies issued the same hybrid
version; stamps carry no origin): the value from the record with the higher
origin wins, as in the record format's whole-record tie rule (decided
2026-12-24, main agent default, owner may change). The tie goes by the origin
of the two records being merged, which may be hub re-issues, not of the copy
that wrote the value; with several hubs, which value survives a tie can
depend on which records meet first. Copies still converge (the result is a
new version that wins everywhere). Accepted: it needs two copies issuing the
same millisecond and counter for one field (design Risks).

### End and Done: the vectors

- On **End**, the receiver raises each entry of its vector to at least the
  sender's End vector (*decided here*). End carries the sender's vector from
  the moment it chose what to send, taken in the same store step; versions
  written later are not claimed ([What to send](#what-to-send)). This is safe
  because, once a whole direction is complete, the receiver holds every
  record the sender held at that moment, or a newer version. Without it, a vector would never learn about versions that
  were replaced before they were sent, and deletion markers would be kept
  longer than needed.
- On **Done**, each side stores the other's Done vector as that pairing's
  **peer vector** (used only for removing deletion markers, design D8), the
  last session time, and the other's area list. The device also stores the
  hub's address.
- **Peer's own highest** (sync file tag 8, design D16) is raised after each
  durable batch received from that peer, to the highest version in the batch
  whose origin is the peer's own copy ID. It is stored right after the
  knowledge vector (vector first, then the pairing), both before the Ack; a
  cut between the two only leaves it lower, which never refuses a genuine
  copy.
- If the connection drops before Done, peer vectors are not updated. That only
  keeps deletion markers a little longer; it never loses data.

### Knowledge vectors

Each copy keeps one **knowledge vector**: per origin, the highest version it
has ever **received or written** from that origin, whether or not that version
won for its ID (design D3). It is stored (device: in the sync file; hub: in its
store folder) and **only ever raised**: by writing a new version, by a durable
batch, and by End. It is never lowered, except that a pairing's stored entries
are reset when the other copy's copy ID changes (design D10).

**Prefix rule.** Because versions from one origin only grow, senders send in
ascending version order, and receivers raise their vector only after a batch
is durable, "my vector holds v for O" means: for every record whose winning
version came from O at or below v, I hold that version or a newer one. Records
relayed from a third copy keep their origin and version, so they travel on
correctly.

## First session of a pairing

The first session after pairing has two extra hub-side steps; neither changes
the messages.

- **Inbox adoption** (design D13, owner confirmed), only when the two
  default notebooks have **different IDs** (after a re-pairing they already
  share one, which must not be deleted): after step 4 the hub moves
  the items of its own default notebook into the device's default notebook
  (only items that are in a notebook by their roles: tasks, projects,
  files and items with no roles or only unknown roles are skipped,
  `tasks-without-notebooks` D1),
  deletes its own default notebook, and takes the device's settings area 1
  default. **The device's area 1 values win for the whole area** on this
  session, custom field labels included (decided 2026-12-24, main agent
  default, owner may change); later sessions merge area 1 normally. The moved
  items, the deletion and the area 1 record are hub edits and go to the device
  in step 5 like any other.
- **ID list** (design D8): a marker is removed only when every paired copy's
  vector covers it, so a copy that stays paired can't miss a removal; only a
  new pairing can. So on the first session of a pairing, if the hub has ever
  removed a deletion marker, it
  sends, after its End, the IDs of every record it holds (live records and
  deletion markers), sorted ascending as unsigned bytes, in IdList chunks of at
  most 4,096 IDs. After the chunk marked last and the hub's Done, and before
  its own Done, the device deletes, **without writing deletion markers**, every
  record whose winning version is covered by the hub's Done vector but whose ID
  is not in the list. The device holds the list in PSRAM (16 bytes per ID) and
  looks each of its IDs up by binary search; if it can't allocate the list, it
  ends with Abort 6 and the next session tries again. **Only records the
  protocol syncs are considered:** items, notebooks, tags, links, and settings
  records of areas in both area lists. Settings of areas the hub doesn't sync
  are counted in vectors but never listed, so they are never deleted this way.

## Clocks

- The hub's Hello carries its UTC time. The device sets its trusted time from
  it when its own time is unknown or differs by more than 2 minutes (as it
  trusts NTP). *Decided here:* no round-trip correction; the 2-minute margin
  makes it unnecessary.
- **Clock ahead** (decided 2026-12-24, main agent default, owner may change):
  before writing a batch, the receiver checks every entry. If any entry's
  version, time part (the high 48 bits, in milliseconds), is more than
  86,400,000 ms ahead of the receiver's trusted time, the receiver writes
  **nothing** from that batch, sends Abort 9 and closes. Batches already acked
  stay. A device without trusted time applies the rule only after setting its
  time from the hub's Hello; if it still has none (it can't happen once the
  hub's Hello is read), it skips the check. No clock is ever capped: the
  store's rule that the clock starts above the highest version in the log is
  unchanged.
- **Moving forward:** after the check, each receiver moves its version clock
  above every entry in the batch (see *Receiving a record*). With the check
  first, a copy's clock never moves more than 24 hours past its trusted time
  because of a sync.
- The hub only reports a device time that is far off; it never changes its own
  wall clock.

## Timing, keepalive and cancel

- **Idle timeout:** 30 s. A copy that receives nothing (not even a Keepalive)
  for 30 s while it expects a message closes the connection.
- **Keepalive:** a copy that is busy (the hub merging a batch, the device
  writing one) and has sent nothing for 10 s sends Keepalive (*decided here*:
  both sides, not only the hub, since writing a large batch to a slow card can
  take a while too). **Accepted limitation (milestone 1, device):** the
  firmware writes a received batch, and the ID-list deletions, in one store
  call on the sync task and sends nothing meanwhile (decided 2026-12-25, main
  agent default, owner may change). A batch is at most 64 KB, or one entry of
  at most 1 MiB, which takes seconds on a card, well inside the hub's 30 s.
  If the ID-list deletions (a compaction) outlast it, the hub closes before
  the device's Done, so the first session isn't counted as done and the next
  one repeats the list, which then finds nothing left to delete.
- **Cancel** (device): the device finishes the batch in progress (waits for its
  Ack, or writes and acks the batch it is receiving), then sends Abort 7 and
  closes. Everything acked stays; the next Sync completes the exchange.
- **One session at a time** (design D12): the hub answers a second device's
  Hello with Abort 1. While a session runs, the device's Sync screen blocks
  all edits, and both copies hold compaction and backups; edits made in the
  hub's own UI are queued and saved after the session.

## Waiting for the desktop

Wait and Go let the desktop start a sync ("Sync now") while the device stays
the client (hub-desktop-redesign, design D13). On the device this is Sync >
Wait for computer, and the live mode of automatic sync (design D14), which
holds the same waiting connection in the background. In live mode the device
sends Hello on its own about 5 s after the user's last edit on the device.

1. The device finds the hub and opens a session connection exactly as for a
   sync (discovery, TLS-PSK), then sends **Wait** instead of Hello.
2. The hub keeps the connection as **waiting**. Waiting is not a session: the
   hub takes neither the one-session lock nor the store, queues no desktop
   edits, and other devices may sync meanwhile. The hub holds at most one
   waiting connection per pairing: a newer Wait for the same pairing closes
   the older connection (without Abort).
3. While waiting, **each side sends Keepalive** when it has sent nothing for
   10 s, and **closes the connection** after 30 s with nothing received.
4. **Go** (hub → device) asks the device to start. The device answers with its
   normal Hello, built at that moment, and the session runs exactly as one the
   device started ([Session](#session)). While waiting the device may also
   send Hello on its own, without a Go. **A Go that arrives after the device
   sent Hello is ignored by the device** (the two can cross on the wire). The
   hub sends at most one Go per waiting connection.
   - **Go answer deadline:** the device must send Hello within 30 s of Go,
     even if it keeps sending Keepalive. Otherwise the hub closes the
     connection and Sync now moves on to the next device.
   - **One device at a time:** the hub's Sync now sends Go to one waiting
     device, and to the next only when that session has ended or that device
     stopped waiting. The hub holds Go back while any session runs, so Abort 1
     (busy) answers a Go-started Hello only in a race with a device that
     started a sync at the same moment.
   - A newer Wait that replaces a connection whose Go was out (or queued) gets
     that Go instead. A device that left loses a queued Go: Sync now applies
     only to connections that were waiting when it was chosen.
5. After the session the connection closes as usual. To wait again, the device
   opens a new connection and sends Wait again.
6. **Leaving:** the device ends waiting with Abort 7 and closes (Back, Cancel,
   or its sleep timer). A hub that stops just closes; the device then shows
   "Computer not reachable" and tries again every 30 s (if Wi-Fi itself is
   lost, it shows that and rejoins on the same 30 s retry). The device holds
   its store only during a session, not while it waits. For Wait for
   computer: if the store can't be had within 5 s of Go (busy on the device),
   the device answers Go with Abort 6 instead of Hello and waits again after
   30 s. A background (live) wait answers Abort 6 only when the device is low
   on memory after the long wait, and tries again later.
   - A background session takes the device store step by step, between
     messages. If a step can't take it (the user opened a book, USB Drive or
     the web server, or a restore began), the device sends Abort 7 and the
     session ends Cancelled; the next session finishes the work.
7. While waiting, the hub accepts only Keepalive, Abort and Hello. Anything
   else gets Abort 8 and the connection is closed.

**An old hub** (before this change) does not know Wait: it answers Abort 8
(unknown message) and closes. When Abort 8 answers its first Wait, the device
shows "Update the desktop app or the firmware." (`STR_PIM_SYNC_NEEDS_UPDATE`).
Plain Sync still works with that hub.

The protocol version stays 1: Wait and Go are new messages that only a device
which chose Wait for computer sends or receives. Both have no payload; as for
every message, a receiver ignores bytes after the fields it knows. The frames
are in `test/pim_fixtures/sync/frames.json`, which the C++ and Kotlin codec
tests both read.

## Interruption and resuming

Nothing is resumed explicitly. Each session starts from the stored vectors
exchanged in Hello, and:

- every acked batch is durable on the receiver and counted in its vector, so
  it isn't sent again;
- a batch that was not acked is sent again in the next session; the receiver
  ignores the entries it already holds, and the hub's merge gives the same
  result for the same input (design D6), so nothing is duplicated;
- merge results the hub wrote but didn't send yet are new hub versions above
  the device's vector, so the next session sends them.

## Details settled while building the hub (2026-12-25)

*Decided here* (hub-sync group 5, main agent default, owner may change),
where the sections above are silent. Both implementations follow them.

- **Sequence numbers:** the first Batch in each direction of each session has
  sequence 1 (see *Batches*); its Ack names 1.
- **Back to back:** after the hub's last batch is acked, it sends End, then any
  IdList chunks, then Done, without waiting for anything in between. The
  device sends its own Done only after it has acted on the ID list (deleted
  what the list lacks).
- **An empty ID list** (the hub holds no synced records) is still sent when it
  is due: one IdList with chunk 0, last = 1 and n = 0.
- **Areas shared at the last session:** each side takes the other's area list
  from its Hello in the session that ended with Done, and stores it with the
  pairing (sync file tag 5). Before the first completed session it is empty,
  so every shared settings area is sent once.
- **"Already holds the same origin and version"** (hub, *Receiving a record*)
  means any entry still in the hub's log files, superseded ones included,
  compared by CRC32. Once a compaction has dropped superseded entries, only
  each record's winning entry is left to compare with.
- **Hub refusals of a batch:** a settings record of an area not in both area
  lists, a meta entry (type 0x0F or below) or an all-zero record ID → Abort 8;
  a batch that would take the hub's knowledge vector past 256 origins →
  Abort 6. The batch is refused before anything from it is written.
- **"The hub has ever removed a deletion marker"** (*First session of a
  pairing*) is an empty file `markers-removed` in the hub's store folder. It is
  written before the compaction that drops a marker, so a cut never leaves a
  removal unrecorded; the file is never deleted.
- **Inbox adoption** (hub only). At the Hello of a pairing's first session
  (no last session yet) the hub stores its default notebook ID with the
  pairing as "adoption pending" (sync file pairing tag 64), and, while that
  is set, the device's area 1 entry as received (tag 65). When the device's
  End arrives (before step 5), if both are held and the hub holds the
  device's default notebook: every item of the hub's default notebook
  (trashed and private items too) that is in a notebook by its roles
  (`docs/pim-record-format.md`, *Which items are in a notebook*: tasks,
  projects, files and items with no roles or only unknown roles are
  skipped, whatever their tag 6 holds) and every
  child notebook moves to the
  device's, keeping its times; the hub's default notebook gets a deletion
  marker; area 1 is written with exactly the device's values (new field
  stamps, so they win on every copy); then tags 64 and 65 are removed. Every
  step can run again, so a cut first session, or a failed write part way,
  is finished by the next session. Done on the first session removes tags 64
  and 65 whether or not the adoption happened.
- **The "Conflicts" notebook** is written again if the hub holds it as deleted
  when it makes a conflict note (design D7), so a note never lands in a
  deleted notebook.
- **Conflict notes go first.** The hub writes the conflict note (and the
  notebook, if needed) and its link **before** the item's merge result, so a
  cut after the note leaves the incoming entry not yet held and the merge is
  done again; the note is then found (same ID) and only a missing link is
  written. A link the user removed (a marker) is not written again. The note
  is private when the item is, or when the item is a changed occurrence of a
  private series (as the device shows it).
- **Finishing follow-up writes.** After every received entry, held ones
  included, the hub checks the record's current entry and finishes what an
  interrupted merge may have left: a deleted item's live links are swept
  ("swept for"), a live link to a deleted item is swept, and a live item
  brings back the markers labelled with it (counted as restored). Each check
  writes nothing once done. The reference `make_sync_fixtures.py` does the
  same.
- **Batch limits are checked by the receiver:** more than 32 entries, or more
  than 65,536 bytes of entries in a batch holding more than one entry, is a
  protocol error (Abort 8).
- **Vector size:** a vector on the wire, the sender's own entry included, has
  at most 256 entries. The hub refuses a batch or an End that would take its
  vector past that (Abort 6).
- **The PSK identity is required:** the hub always compares Hello's pairing ID
  with the identity the TLS handshake used.
- **Keepalive** may arrive in any state, before Hello included; both sides
  accept it everywhere and only reset their idle timer.
- **Accepted limitation (milestone 1): a clone level with the original is not
  detected.** A copied card whose clock matches the original's issues the
  same versions; the hub's vector already covers them, so they are never sent
  and the byte check never sees them. Design D16 catches a copy that is behind
  the original (at Hello) and a differing entry that is sent (for example one
  relayed by another hub). See design Risks.

**Network and pairing (hub, 2026-12-25).** Readings taken while building the
hub's listeners (group 8); the device should match them.

- **PairHello with another protocol version:** PairCancel 6 (malformed). A
  frame that doesn't decode, or a message out of order, is also PairCancel 6.
- **The hub can't store the pairing** (disk write fails at step 7): it sends
  PairCancel 1 instead of its PairConfirm; nothing is stored on either side.
- **A dropped pairing connection** ends pairing on the hub with nothing
  stored. The hub accepts one pairing connection at a time; a second one is
  closed at once. The pairing port stays open after a pairing finishes, until
  the hub's user closes "Pair a device".
- **Re-pairing:** when the hub stores a new pairing it removes any other
  pairing with the same device copy ID, as the device does with the hub's.
- **Keepalive on the pairing port** is ignored by the hub, as by the device.
- **Pairing frames** longer than 512 bytes are refused (PairCancel 6); the
  longest real one, PairCommit with a 64-byte name, is 117 bytes. The 10 s
  per message and 120 s for steps 5-7 are total deadlines, not per read.
- **Connection limits (hub):** at most 8 connections at once (more are closed
  at once), and the TLS handshake must finish within 15 s in total. Waiting
  connections ([Waiting for the desktop](#waiting-for-the-desktop)) use these
  slots too, at most one per pairing.
- **A bad frame length in a session:** the hub sends Abort 8 and closes.
- **Discovery kind 1 with more than 255 pairings:** the reply carries the
  first 255 tags.
- **Keepalive from the hub in a session** is sent only while it is handling a
  message (a merge), never while it waits for the device; the 30 s idle timer
  runs only while it waits. A waiting connection is different: there both
  sides send Keepalive (see [Waiting for the desktop](#waiting-for-the-desktop)).
- **TLS refusals:** an identity that isn't 32 lowercase hex characters, or
  names no pairing, fails the handshake (alert `unknown_psk_identity`); a
  ClientHello without encrypt-then-MAC fails it with `handshake_failure`.

## Versioning

- **Protocol version** (Hello, discovery, PairHello): both sides must be
  equal; otherwise Abort 2 and a clear message on both screens. It changes only
  for incompatible changes; new fields at the end of a payload don't need it.
- **New message types** that only a sender which opted in uses (Wait and Go)
  need no new protocol version: a peer that doesn't know one answers Abort 8,
  which tells the sender the peer is too old.
- **Format version** (Hello): the record format version the copy writes. A
  copy refuses a peer that writes a newer one (Abort 3); records carry unknown
  fields safely within one format version.
- **Projects and attachments** (`pim-projects`) need no protocol or format
  version change: projects, file items and links of types 5 and 6 are
  ordinary records, sent and kept like any other. Attachment bytes are never
  sent in a session.
- **Tasks without notebooks** (`tasks-without-notebooks`) need no protocol
  or format version change either. Each copy runs the one-time tidy
  (`docs/pim-record-format.md`, *The one-time tidy*) at the next open and
  at the end of every sync session; its writes are ordinary records sent in
  the next session. The tidy has no sync safeguards (design D5): if two
  copies split the same item before they sync, they make the task with the
  same worked-out ID but different stamps, so the merge may keep either copy's version
  of a field changed in between, and a deletion made on one copy after its
  tidy can come back. **Sync once after updating each copy**, before editing
  tasks; if a split task comes back or looks doubled, delete the extra one.

## Worked example

A device with copy ID `11 22 33 44 55 66 77 88` and pairing ID `a0 a1 … af`
syncs one new notebook named "Fence". Its clock is unknown. The version is
2026-12-24 12:00:00.000 UTC (1,798,113,600,000 ms) with counter 2:
`0x01A2A7EC22000002`.

**Device → Hello** (64 bytes):

```
40 00 00 00                         length 64
01                                  type Hello
01 00                               protocol version 1
01 00                               format version 1
11 22 33 44 55 66 77 88             copy ID
a0 a1 a2 a3 a4 a5 a6 a7
a8 a9 aa ab ac ad ae af             pairing ID
00 00 00 00 00 00 00 00             time: unknown
01                                  role: device
00                                  flags
02 01 0d                            areas: 2 of them, 1 and 13
01 00                               vector: 1 entry
11 22 33 44 55 66 77 88             copy ID
02 00 00 22 ec a7 a2 01             version 0x01A2A7EC22000002
```

The hub answers with its own Hello. Its vector holds nothing for
`11 22 … 88`, so the notebook is above it and the device sends it.

**Device → Batch** (66 bytes), carrying one 55-byte notebook entry:

```
42 00 00 00                         length 66
02                                  type Batch
01 00 00 00                         sequence 1
01 00                               1 entry
d7 3a                               entry magic
37 00 00 00                         entry length 55
11                                  type: notebook
00                                  flags
0f 1e 2d 3c 4b 5a 69 78
87 96 a5 b4 c3 d2 e1 f0             record ID
11 22 33 44 55 66 77 88             origin
02 00 00 22 ec a7 a2 01             version
01 00 05 00 00 00 46 65 6e 63 65    field: tag 1 (name), 5 bytes, "Fence"
e6 9a d4 a1                         CRC32 0xA1D49AE6
```

**Hub → Ack** (9 bytes), after the notebook is merged and durable:

```
09 00 00 00 03 01 00 00 00          length 9, Ack, sequence 1
```

The device then sends End with its vector, the hub sends its changes and End,
and both send Done.

## Open points

None at present. Points found while writing this contract were settled on
2026-12-24 (main agent defaults, owner may change) and are written into the
sections above and into design D5, D6, D8, D11, D13 and Risks.

**Accepted limitation (milestone 1): a copy whose clock was once far ahead
stays refused** (decided 2026-12-24 after review, main agent default, owner
may change; design Risks). Versions a copy issued while its clock was more
than a day ahead stay in its log, and the store's open rule starts its clock
above them, so even after the user fixes the clock, every new version it
issues is still ahead and every sync is refused (Abort 9) until real time
catches up. It needs a clock set wrong by more than a day while editing.
Later options: let such a copy re-issue its far-future records at the
corrected time through the same path as Reset sync identity, or cap the open
rule at trusted time + 24 h and re-issue the few records above it.
