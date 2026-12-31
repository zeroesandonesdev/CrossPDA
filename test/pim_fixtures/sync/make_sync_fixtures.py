#!/usr/bin/env python3
"""Writes the shared sync fixtures: export/, merge/, clock/ and idlist/, the
pim-projects cases in ../projects/ and the tasks-without-notebooks cases in
../tasks/.

This is a reference written from docs/pim-record-format.md ("Field stamps")
and docs/pim-sync-protocol.md, separately from the C++ store and the Kotlin
hub (hub-sync design D14). Records are complete log entries in hex, exactly as
the C++ codec reads them. Run it after changing a case:

    python3 -I test/pim_fixtures/sync/make_sync_fixtures.py

The output is deterministic: running it twice gives the same files.

    python3 -I test/pim_fixtures/sync/make_sync_fixtures.py --card DIR

writes only DIR/CrossPDA/records-1.log, the large store for timing the
tasks-without-notebooks tidy (test/pim_fixtures/README.md, "tasks/").
"""
import hashlib
import json
import pathlib
import struct
import sys
import zlib

OUT = pathlib.Path(__file__).resolve().parent

# ---------------------------------------------------------------- basics

T0 = 1798113600000  # 2026-12-24T12:00:00.000Z
DEV = bytes.fromhex("1122334455667788")   # the device
HUB = bytes.fromhex("99aabbccddeeff00")   # the hub (higher origin than DEV)
PHONE = bytes.fromhex("5566778899aabbcc")  # a third copy, relayed by the hub
ZERO8 = bytes(8)

ITEM, NOTEBOOK, TAG, LINK, SETTINGS = 0x10, 0x11, 0x12, 0x13, 0x14
STAMPS = 0xFFF0
DELETED_WITH, SWEPT_FOR = 0xFFF1, 0xFFF2  # labelled deletion markers (design D8)
ROLE_NOTE, ROLE_TASK, ROLE_EVENT, ROLE_CONTACT = 1, 2, 4, 8
ROLE_PROJECT, ROLE_FILE = 16, 32  # pim-projects design D1, D6
ROLE_RANGES = {ROLE_NOTE: (256, 511), ROLE_TASK: (512, 767), ROLE_EVENT: (768, 1023),
               ROLE_CONTACT: (1024, 1279), ROLE_PROJECT: (1280, 1535), ROLE_FILE: (1536, 1791)}
LINK_IN_PROJECT, LINK_ATTACHMENT_OF = 5, 6
NAMES = {DEV: "D", HUB: "H", PHONE: "P"}
CONFLICTS_NOTEBOOK = hashlib.sha256(b"CrossPDA Conflicts").digest()[:16]  # design D7


def v(seconds, counter=0):
    """A hybrid version: T0 + seconds, then a 16-bit counter."""
    return ((T0 + seconds * 1000) << 16) | counter


def rid(name):
    """A record ID made from a readable name, so fixtures can be reviewed."""
    return hashlib.sha256(b"fixture " + name.encode()).digest()[:16]


def settings_id(area):
    return bytes(15) + bytes([area])


def text(s):
    return s.encode("utf-8")


def u8(n):
    return bytes([n])


def date(n):
    return struct.pack("<I", n)


def ts(ms):
    return struct.pack("<q", ms)


def idv(b):
    return b


def crc32(b):
    return zlib.crc32(b) & 0xFFFFFFFF


# ---------------------------------------------------------------- stamps

class Stamps:
    """Field stamps (tag 65520). `fields` maps tag -> version; `body` is
    (version, origin, based-on version, based-on origin) or None."""

    def __init__(self, base, fields=None, body=None, stamped_for=None):
        self.base = base
        self.fields = dict(fields or {})
        self.body = body
        self.stamped_for = stamped_for  # None = the entry's own version

    def encode(self, version):
        out = struct.pack("<QQ", self.stamped_for if self.stamped_for is not None else version, self.base)
        tags = sorted(set(self.fields) | ({2} if self.body else set()))
        for t in tags:
            if t == 2 and self.body:
                bv, bo, bbv, bbo = self.body
                out += struct.pack("<HQ", 2, bv) + bo + struct.pack("<Q", bbv) + bbo
            else:
                out += struct.pack("<HQ", t, self.fields[t])
        return out


def decode_stamps(value, entry_version, rtype):
    """Returns (base, {tag: version}, body tuple or None) or None if the
    stamps are absent: not valid as the format describes."""
    if len(value) < 16:
        return None
    stamped_for, base = struct.unpack_from("<QQ", value, 0)
    pos, fields, body, last = 16, {}, None, -1
    while pos < len(value):
        if pos + 2 > len(value):
            return None
        (tag,) = struct.unpack_from("<H", value, pos)
        if tag <= last:
            return None
        last = tag
        if tag == 2 and rtype == ITEM:
            if pos + 34 > len(value):
                return None
            bv = struct.unpack_from("<Q", value, pos + 2)[0]
            bo = value[pos + 10:pos + 18]
            bbv = struct.unpack_from("<Q", value, pos + 18)[0]
            bbo = value[pos + 26:pos + 34]
            body = (bv, bo, bbv, bbo)
            pos += 34
        else:
            if pos + 10 > len(value):
                return None
            fields[tag] = struct.unpack_from("<Q", value, pos + 2)[0]
            pos += 10
    if stamped_for != entry_version:
        return None
    return base, fields, body


# ---------------------------------------------------------------- entries

class Rec:
    """A decoded entry. `fields` is a list of (tag, bytes) in stored order."""

    def __init__(self, rtype, rid_, origin, version, fields=(), stamps=None, marker=False):
        self.type = rtype
        self.id = rid_
        self.origin = origin
        self.version = version
        self.marker = marker
        self.fields = sorted(list(fields), key=lambda f: f[0])
        self.stamps = None if marker else stamps

    def encode(self):
        fields = list(self.fields)
        if self.stamps is not None:
            fields.append((STAMPS, self.stamps.encode(self.version)))
        body = b"".join(struct.pack("<HI", t, len(b)) + b for t, b in fields)
        length = 40 + len(body) + 4
        head = b"\xd7\x3a" + struct.pack("<I", length) + bytes([self.type, 1 if self.marker else 0])
        head += self.id + self.origin + struct.pack("<Q", self.version)
        raw = head + body
        return raw + struct.pack("<I", crc32(raw))

    def hex(self):
        return self.encode().hex()

    # Field helpers (stamps field excluded).
    def values(self, tag):
        return tuple(b for t, b in self.fields if t == tag)

    def tags(self):
        return {t for t, _ in self.fields}

    def roles(self):
        vals = self.values(5)
        return vals[-1][0] if vals else 0

    def summary(self):
        kind = {ITEM: "item", NOTEBOOK: "notebook", TAG: "tag", LINK: "link", SETTINGS: "settings"}[self.type]
        who = NAMES.get(self.origin, self.origin.hex())
        secs = ((self.version >> 16) - T0) // 1000
        cnt = self.version & 0xFFFF
        s = f"{kind} {self.id.hex()[:8]} {who}@{secs:+d}s/{cnt}"
        if self.marker:
            lab = label_of(self)
            if lab is None:
                return s + " DELETED"
            kind = "with" if any(t == DELETED_WITH for t, _ in self.fields) else "swept for"
            return s + f" DELETED {kind} {lab.hex()[:8]} (keeps {len(self.fields) - 1} fields)"
        parts = []
        for t, b in self.fields:
            if self.type in (ITEM, NOTEBOOK, TAG) and t in (1, 2) or (self.type == ITEM and t in (33, 1536, 1539, 1540)):
                parts.append(f"{t}={b.decode()!r}")
            elif len(b) <= 8:
                parts.append(f"{t}={b.hex()}")
            else:
                parts.append(f"{t}={b.hex()[:8]}…")
        if self.stamps is not None:
            st = self.stamps
            fs = ",".join(f"{t}@{((x >> 16) - T0) // 1000:+d}" for t, x in sorted(st.fields.items()))
            parts.append(f"stamps(base {((st.base >> 16) - T0) // 1000:+d}s{';' + fs if fs else ''}"
                         f"{'; body' if st.body else ''}"
                         f"{'; STALE' if st.stamped_for is not None and st.stamped_for != self.version else ''})")
        return s + " " + " ".join(parts)


def label_of(rec):
    """The item ID a labelled marker names, or None (format: Labelled
    deletion markers; a label that isn't 16 bytes is ignored)."""
    if not rec.marker:
        return None
    for t, b in rec.fields:
        if t in (DELETED_WITH, SWEPT_FOR) and len(b) == 16:
            return b
    return None


def kept_fields(rec):
    """A live record's fields as a labelled marker keeps them (stamps included)."""
    f = list(rec.fields)
    if rec.stamps is not None:
        f.append((STAMPS, rec.stamps.encode(rec.version)))
    return f


def labelled(rec, origin, version, tag, item_id):
    return Rec(rec.type, rec.id, origin, version, kept_fields(rec) + [(tag, item_id)], marker=True)


def decode(raw):
    assert raw[0:2] == b"\xd7\x3a"
    (length,) = struct.unpack_from("<I", raw, 2)
    assert length == len(raw) and crc32(raw[:-4]) == struct.unpack_from("<I", raw, length - 4)[0]
    rtype, flags = raw[6], raw[7]
    r = Rec(rtype, raw[8:24], raw[24:32], struct.unpack_from("<Q", raw, 32)[0], marker=bool(flags & 1))
    pos, fields, stamp_raw = 40, [], None
    while pos < length - 4:
        tag, n = struct.unpack_from("<HI", raw, pos)
        val = raw[pos + 6:pos + 6 + n]
        pos += 6 + n
        if tag == STAMPS:
            stamp_raw = val
        else:
            fields.append((tag, val))
    r.fields = fields
    r.stamp_raw = stamp_raw
    return r


# ---------------------------------------------------------------- effective stamps

def effective(rec):
    """Effective stamps: (base, fields dict, body tuple). Absent or stale
    stamps count as every field stamped at the entry's version, the body's
    origin the entry's origin, based on nothing (format: Field stamps)."""
    raw = rec.encode()
    d = decode(raw)
    st = decode_stamps(d.stamp_raw, rec.version, rec.type) if d.stamp_raw is not None else None
    if st is None:
        return rec.version, {}, (rec.version, rec.origin, 0, ZERO8)
    base, fields, body = st
    if body is None:
        body = (base, rec.origin, 0, ZERO8)
    return base, fields, body


def stamp_of(eff, tag):
    base, fields, _ = eff
    return fields.get(tag, base)


def wins(a_version, a_origin, b_version, b_origin):
    """True if entry a beats entry b by the format's rule (version, then
    origin as unsigned bytes)."""
    return (a_version, a_origin) > (b_version, b_origin)


# ---------------------------------------------------------------- the hub's merge

class Hub:
    """A reference hub: holds every entry it has written (its log, oldest
    first) and merges incoming batches one entry at a time (design D6-D8).
    Its wall clock stands at `wall_ms`; its version clock starts above the
    highest version it holds (the open rule) and moves above every received
    batch before anything from it is written (design D17)."""

    def __init__(self, entries, wall_ms, local_date):
        self.log = list(entries)
        self.wall_ms = wall_ms
        self.local_date = local_date
        self.clock = max((e.version for e in self.log), default=0)
        self.written = []
        self.conflicts = 0
        self.restored = 0
        self.abort = None

    def new_version(self):
        self.clock = max(self.wall_ms << 16, self.clock + 1)
        return self.clock

    def receive_batch(self, batch):
        if self.abort:
            return
        self.clock = max([self.clock] + [e.version for e in batch])
        for e in batch:
            self.receive(e)

    def entries(self, rid_):
        return [e for e in self.log if e.id == rid_]

    def current(self, rid_):
        best = None
        for e in self.entries(rid_):
            if best is None or wins(e.version, e.origin, best.version, best.origin):
                best = e
        return best

    def previous_live(self, rid_, before):
        """The newest live entry of an ID below the given entry."""
        best = None
        for e in self.entries(rid_):
            if e.marker or not wins(before.version, before.origin, e.version, e.origin):
                continue
            if best is None or wins(e.version, e.origin, best.version, best.origin):
                best = e
        return best

    def write(self, rec):
        self.log.append(rec)
        self.written.append(rec)

    def links_touching(self, item_id):
        out = []
        for rid_ in sorted({e.id for e in self.log if e.type == LINK}):
            cur = self.current(rid_)
            if cur is not None and not cur.marker and item_id in (cur.values(1)[0], cur.values(2)[0]):
                out.append(cur)
        return out

    # -- one incoming entry
    def receive(self, e):
        if self.abort:
            return
        same = [h for h in self.entries(e.id) if h.origin == e.origin and h.version == e.version]
        if same:
            if same[0].encode() != e.encode():
                self.abort = 4  # looks copied (design D16)
            else:
                self.repair(e.id)  # held byte for byte: ignored, apart from finishing what it started
            return
        h = self.current(e.id)
        if e.type in (ITEM, SETTINGS) and h is not None:
            self.merge_stamped(h, e)
        elif h is None or wins(e.version, e.origin, h.version, h.origin):
            # No stamps (or nothing held): whole-record newest-wins, as the device.
            self.write(e)
            if e.type == LINK and not e.marker and self.endpoint_deleted(e):
                self.sweep_link(e)
            self.after_write(e)
        self.repair(e.id)

    def repair(self, rid_):
        """Finishes follow-up writes a cut left undone (protocol, "Details
        settled"); writes nothing once they are done."""
        cur = self.current(rid_)
        if cur is None:
            return
        if cur.type == ITEM and cur.marker:
            self.after_write(cur)
        elif cur.type == LINK and not cur.marker and self.endpoint_deleted(cur):
            self.sweep_link(cur)
        elif cur.type == ITEM and self.bring_back(rid_):
            self.restored += 1
        elif cur.type == ITEM and cur.roles() & ROLE_FILE:
            note = self.deleted_note_of(rid_)
            if note is not None:
                self.sweep_file(cur, note)

    def deleted_endpoint(self, link):
        for end in (link.values(1)[0], link.values(2)[0]):
            cur = self.current(end)
            if cur is not None and cur.marker and cur.type == ITEM:
                return end
        return None

    def endpoint_deleted(self, link):
        return self.deleted_endpoint(link) is not None

    def after_write(self, e):
        # A deleted item takes the hub's remaining links with it (orphan sweep),
        # and a deleted note its files first, as deleteItem does (pim-projects D6).
        if e.type == ITEM and e.marker:
            for f in self.files_of(e.id):
                self.sweep_file(f, e.id)
            for link in self.links_touching(e.id):
                self.write(labelled(link, HUB, self.new_version(), SWEPT_FOR, e.id))

    def sweep_link(self, link):
        """Orphan sweep of a live link with a deleted end. An "attachment of"
        link whose note is deleted takes its live file with it when the note
        takes the file (takes_file). One whose file was swept "for" itself
        brings the file back while the note lives: the link was only late."""
        end = self.deleted_endpoint(link)
        file_id, note_id = link.values(1)[0], link.values(2)[0]
        frm = self.current(file_id)
        if link.values(3)[0][0] == LINK_ATTACHMENT_OF and frm is not None:
            if end == note_id and not frm.marker and frm.roles() & ROLE_FILE and self.takes_file(note_id, file_id):
                self.sweep_file(frm, end)
                return
            note = self.current(note_id)
            if (end == file_id and frm.marker and label_of(frm) == file_id and note is not None
                    and not note.marker):
                if self.bring_back(file_id):
                    self.restored += 1
                return
        self.write(labelled(link, HUB, self.new_version(), SWEPT_FOR, end))

    def counting_link(self, file_id):
        """The file's live "attachment of" link with the lowest ID, or None."""
        live = [ln for ln in self.links_touching(file_id)
                if ln.values(3)[0][0] == LINK_ATTACHMENT_OF and ln.values(1)[0] == file_id]
        return min(live, key=lambda ln: ln.id) if live else None

    def takes_file(self, note_id, file_id):
        """Deleting the note takes the file, as the device's deleteItem
        decides (its counting link only): the lowest live link names the
        note, or the file has no live link and the note is one it named."""
        counting = self.counting_link(file_id)
        if counting is not None:
            return counting.values(2)[0] == note_id
        return note_id in self.notes_named(file_id)

    def notes_named(self, file_id):
        """The notes the file's "attachment of" links name, from every entry
        that still has fields (live, or a labelled marker). A file never moves
        to another note (format: link type 6)."""
        return sorted({e.values(2)[0] for e in self.log if e.type == LINK and e.fields and e.values(3)
                       and e.values(3)[0][0] == LINK_ATTACHMENT_OF and e.values(1)[0] == file_id})

    def deleted_note_of(self, file_id):
        for note in self.notes_named(file_id):
            cur = self.current(note)
            if cur is not None and cur.marker and cur.type == ITEM and self.takes_file(note, file_id):
                return note
        return None

    def files_of(self, note_id):
        """Live file items the note takes (takes_file), by ID."""
        out = []
        for rid_ in sorted({e.id for e in self.log if e.type == ITEM}):
            cur = self.current(rid_)
            if cur is not None and not cur.marker and cur.roles() & ROLE_FILE and self.takes_file(note_id, rid_):
                out.append(cur)
        return out

    def sweep_file(self, f, label):
        """Sweeps a file: each live link of it is labelled with the deleted
        item it joined (the label for a link to it, else the file), then the
        file is labelled with the label: its deleted note, or the file itself
        (so a late link brings it back, sweep_link)."""
        for link in self.links_touching(f.id):
            end = label if label in (link.values(1)[0], link.values(2)[0]) else f.id
            self.write(labelled(link, HUB, self.new_version(), SWEPT_FOR, end))
        self.write(labelled(f, HUB, self.new_version(), SWEPT_FOR, label))

    def last_note_of(self, file_id):
        """The note named by the newest "attachment of" entry that has fields."""
        best = None
        for e in self.log:
            if (e.type == LINK and e.fields and e.values(3) and e.values(3)[0][0] == LINK_ATTACHMENT_OF
                    and e.values(1)[0] == file_id and (best is None or wins(e.version, e.origin, best.version, best.origin))):
                best = e
        return best.values(2)[0] if best else None

    def end_of_direction(self):
        """After the last batch of a direction: a live file with no live
        "attachment of" link is swept (pim-projects D6), "for" the note its
        newest link named if that note is deleted, else "for" the file itself.
        Waiting for the end means a file is never swept while its link is
        still on the way."""
        for rid_ in sorted({e.id for e in self.log if e.type == ITEM}):
            f = self.current(rid_)
            if f is None or f.marker or not f.roles() & ROLE_FILE:
                continue
            if self.counting_link(rid_) is not None:
                continue
            named = self.last_note_of(rid_)
            cur = self.current(named) if named is not None else None
            deleted = cur is not None and cur.marker and cur.type == ITEM
            self.sweep_file(f, named if deleted else rid_)

    def max_stamp(self, rec):
        base, fields, body = effective(rec)
        return max([base, body[0]] + list(fields.values()))

    def write_winning(self, rec, other):
        """Write rec as is if it wins by version over other, else the same
        content as a new hub version (design D6)."""
        if wins(rec.version, rec.origin, other.version, other.origin):
            self.write(rec)
        elif rec.marker:
            self.write(Rec(rec.type, rec.id, HUB, self.new_version(), marker=True))
        else:
            self.reissue(rec)

    def merge_stamped(self, h, e):
        if e.marker and h.marker:
            if wins(e.version, e.origin, h.version, h.origin):
                self.write(e)
            return
        if e.marker:  # deletion against a live record
            if self.max_stamp(h) <= e.version:
                self.write_winning(e, h)
                self.after_write(self.current(e.id))
                return
            # Changed after the deletion: kept (design D8).
            wrote = 0
            if wins(e.version, e.origin, h.version, h.origin):
                self.reissue(h)
                wrote += 1
            if h.type == ITEM:
                wrote += self.bring_back(h.id)
            if wrote:
                self.restored += 1
            return
        if h.marker:  # an edit against a deletion the hub holds
            if self.max_stamp(e) > h.version:
                self.write_winning(e, h)
                if e.type == ITEM:
                    self.bring_back(e.id)
                self.restored += 1
            elif wins(e.version, e.origin, h.version, h.origin):
                self.write(Rec(h.type, h.id, HUB, self.new_version(), marker=True))
            return
        self.merge_fields(h, e)

    def bring_back(self, item_id):
        """Re-issue every record whose current entry is a marker labelled
        with the kept item, from the fields the marker keeps; a brought-back
        item brings back its own labelled records (design D8). Returns how
        many were written."""
        marks = []
        for rid_ in sorted({e.id for e in self.log}):
            cur = self.current(rid_)
            if cur is not None and label_of(cur) == item_id:
                marks.append(cur)
        n = 0
        # Items before links, so a link never points at a missing item.
        for m in sorted(marks, key=lambda r: (r.type != ITEM, r.id)):
            if self.current(m.id) is not m:
                continue
            ver = self.new_version()
            fields = [f for f in m.fields if f[0] not in (STAMPS, DELETED_WITH, SWEPT_FOR)]
            stamps = Stamps(ver) if m.type in (ITEM, SETTINGS) else None
            self.write(Rec(m.type, m.id, HUB, ver, fields, stamps))
            n += 1
            if m.type == ITEM:
                n += self.bring_back(m.id)
        return n

    def is_occurrence_of(self, item_id, series_id):
        for e in self.log:
            if e.type == LINK and not e.marker and e.values(3) and e.values(3)[0][0] == 3:
                if e.values(1)[0] == item_id and e.values(2)[0] == series_id:
                    return True
        return False

    def reissue(self, rec):
        ver = self.new_version()
        stamps = None
        if rec.type in (ITEM, SETTINGS):
            base, fields, body = effective(rec)
            stamps = Stamps(base, fields, body if rec.type == ITEM and body != (base, HUB, 0, ZERO8) else None)
        self.write(Rec(rec.type, rec.id, HUB, ver, rec.fields, stamps))

    def merge_fields(self, h, e):
        eh, ee = effective(h), effective(e)
        tags = (h.tags() | e.tags() | set(eh[1]) | set(ee[1])) - {STAMPS}
        if h.type == ITEM:
            tags.discard(2)
        result, stamps = {}, {}
        for t in sorted(tags):
            sh, se = stamp_of(eh, t), stamp_of(ee, t)
            vh, ve = h.values(t), e.values(t)
            if se > sh or (se == sh and vh != ve and e.origin > h.origin):
                result[t], stamps[t] = ve, se
            else:
                result[t], stamps[t] = vh, sh
        conflict = None
        if h.type == ITEM:
            bh, be = eh[2], ee[2]
            th, te = h.values(2), e.values(2)
            pick_e = self.body_newer(be, bh)
            if th != te and be[:2] != bh[:2] and be[1] != bh[1] and be[2:] != bh[:2] and bh[2:] != be[:2]:
                conflict = (th if pick_e else te, sorted([bh[:2], be[:2]]))
            elif be[1] == bh[1] or be[:2] == bh[:2]:
                pass  # same copy: the newer stamp wins
            elif be[2:] == bh[:2]:
                pick_e = True  # e was based on h's body
            elif bh[2:] == be[:2]:
                pick_e = False
            result[2], body = (te, be) if pick_e else (th, bh)
            # Format: a removed role removes every field in its range, and the
            # repeat rule goes with the last of task and event (design D6).
            roles = result.get(5, ())
            rbits = roles[-1][0] if roles else 0
            drop = [r for bit, r in ROLE_RANGES.items() if not rbits & bit]
            if not rbits & (ROLE_TASK | ROLE_EVENT):
                drop.append((9, 9))
            for lo, hi in drop:
                for t in list(result):
                    if lo <= t <= hi and result[t]:
                        result[t] = ()
                        stamps[t] = max(stamps[t], stamps.get(5, eh[0]))
        else:
            body = None
        base = min(eh[0], ee[0])

        def same_as(rec, eff):
            for t in set(result) | (rec.tags() - {STAMPS}):
                if rec.type == ITEM and t == 2:
                    continue
                if rec.values(t) != result.get(t, ()):
                    return False
                if stamp_of(eff, t) != stamps.get(t, eff[0]):
                    return False
            if rec.type == ITEM and (rec.values(2) != result[2] or eff[2] != body):
                return False
            return True

        if conflict:
            # The note goes first: a cut after it leaves the merge to be done again.
            title = result.get(1, ())
            own = result.get(7, ())
            private = bool(own) and own[-1] != b"\x00" or self.series_private(h.id)
            self.conflict_note(h.id, title[0].decode() if title else "", private, conflict[0], conflict[1])
        e_wins = wins(e.version, e.origin, h.version, h.origin)
        if same_as(e, ee) and e_wins:
            self.write(e)
        elif same_as(h, eh) and not e_wins:
            pass
        else:
            ver = self.new_version()
            fields = [(t, b) for t in sorted(result) for b in result[t]]
            listed = {t: s for t, s in stamps.items() if s != base}
            bentry = body if body is not None and body != (base, HUB, 0, ZERO8) else None
            self.write(Rec(h.type, h.id, HUB, ver, fields, Stamps(base, listed, bentry)))

    def series_private(self, item_id):
        """A changed occurrence of a private series is private (design D7)."""
        for rid_ in sorted({e.id for e in self.log if e.type == LINK}):
            cur = self.current(rid_)
            if cur is None or cur.marker or not cur.values(3) or cur.values(3)[0][0] != 3:
                continue
            if cur.values(1)[0] == item_id:
                series = self.current(cur.values(2)[0])
                return series is not None and not series.marker and bool(series.values(7)) and series.values(7)[-1] != b"\x00"
        return False

    @staticmethod
    def body_newer(a, b):
        return (a[0], a[1]) > (b[0], b[1])

    def conflict_note(self, item_id, title, private, other_body, both_stamps):
        """Design D7: a note in "Conflicts", private like the item or its series,
        attached. Counted only when the note is new, so a replay counts nothing;
        a note whose link a cut left unwritten gets it."""
        seed = item_id + b"".join(struct.pack("<Q", ver) + org for ver, org in both_stamps)
        note_id = hashlib.sha256(seed).digest()[:16]
        link_id = hashlib.sha256(b"CrossPDA conflict link" + note_id).digest()[:16]
        if self.current(note_id) is None:
            self.conflicts += 1
            nb_id = CONFLICTS_NOTEBOOK
            nb = self.current(nb_id)
            if nb is None or nb.marker:  # written again if deleted (protocol, "Details settled")
                self.write(Rec(NOTEBOOK, nb_id, HUB, self.new_version(), [(1, text("Conflicts"))]))
            d = f"{self.local_date // 10000:04d}-{self.local_date // 100 % 100:02d}-{self.local_date % 100:02d}"
            fields = [(1, text(f"{title} (conflict, {d})")), (2, other_body[0]) if other_body else None,
                      (3, ts(self.wall_ms)), (4, ts(self.wall_ms)), (5, u8(ROLE_NOTE)), (6, nb_id)]
            if private:
                fields.append((7, u8(1)))
            fields.append((32, u8(0)))
            ver = self.new_version()
            self.write(Rec(ITEM, note_id, HUB, ver, [f for f in fields if f], Stamps(ver)))
        if self.current(link_id) is None:  # a link the user removed (a marker) stays removed
            self.write(Rec(LINK, link_id, HUB, self.new_version(), [(1, item_id), (2, note_id), (3, u8(1))]))


# ---------------------------------------------------------------- case builders

def item(name, origin, version, title=None, body=None, roles=ROLE_NOTE, notebook="inbox", extra=(), stamps=None):
    f = []
    if title is not None:
        f.append((1, text(title)))
    if body is not None:
        f.append((2, text(body)))
    # notebook None: in no notebook (a task, tasks-without-notebooks D1)
    f += [(3, ts(T0 - 86400000)), (5, u8(roles)), (6, rid("notebook " + notebook) if notebook else NONE_ID)]
    f += list(extra)
    return Rec(ITEM, rid(name), origin, version, f, stamps if stamps is not None else Stamps(version))


def marker(rtype, name_or_id, origin, version):
    i = rid(name_or_id) if isinstance(name_or_id, str) else name_or_id
    return Rec(rtype, i, origin, version, marker=True)


def link(name, origin, version, frm, to, ltype=1, extra=()):
    return Rec(LINK, rid(name), origin, version, [(1, rid(frm)), (2, rid(to)), (3, u8(ltype))] + list(extra))


def entries_json(recs):
    return [{"hex": r.hex(), "summary": r.summary()} for r in recs]


MERGE_TIME = T0 + 3600 * 1000
LOCAL_DATE = 20261224


def merge_case(about, hub, incoming, replay=False, end=False):
    """One batch of incoming entries; with replay, the same batch is sent a
    second time (an unacked batch resent). With end, the direction then ends
    (the end-of-direction sweep, pim-projects D6)."""
    batches = [incoming, incoming] if replay else [incoming]
    hb = Hub(hub, MERGE_TIME, LOCAL_DATE)
    for batch in batches:
        hb.receive_batch(batch)
    if end:
        hb.end_of_direction()
    expect = {"abort": hb.abort} if hb.abort else {
        "written": entries_json(hb.written), "conflicts": hb.conflicts, "restored": hb.restored}
    case = {"about": about, "hubCopyId": HUB.hex(), "hubWallClock": MERGE_TIME, "localDate": LOCAL_DATE,
            "hub": entries_json(hub), "batches": [entries_json(b) for b in batches]}
    if end:
        case["endOfDirection"] = True
    case["expect"] = expect
    return case


def merge_cases():
    c = {}
    b10 = (v(10), DEV, 0, ZERO8)  # the device's first text, kept in later records
    base = item("task", DEV, v(10), "Fence", "Measure the posts", ROLE_TASK, extra=[(512, date(20270110)), (513, u8(2))])

    c["one-side-change"] = merge_case(
        "Only the device changed the title since the hub got the task: the device's entry is written unchanged.",
        [base],
        [item("task", DEV, v(20), "Fence repairs", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10), {1: v(20)}))])

    c["different-fields"] = merge_case(
        "The hub changed the priority (H50), the device later changed the due date (D60): both changes kept "
        "in a new hub version.",
        [base, item("task", HUB, v(50), "Fence", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270110)), (513, u8(1))], stamps=Stamps(v(10), {513: v(50)}, b10))],
        [item("task", DEV, v(60), "Fence", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270115)), (513, u8(2))], stamps=Stamps(v(10), {512: v(60)}))])

    c["concurrent-lower-version-newer-field"] = merge_case(
        "The device changed the due date at D60; the hub changed the priority at H70. The device's entry has the "
        "lower version but carries the newer due date: the hub must not ignore it by version.",
        [base, item("task", HUB, v(70), "Fence", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270110)), (513, u8(1))], stamps=Stamps(v(10), {513: v(70)}, b10))],
        [item("task", DEV, v(60), "Fence", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270115)), (513, u8(2))], stamps=Stamps(v(10), {512: v(60)}))])

    c["same-field"] = merge_case(
        "Both changed the title; the device's change (D60) is newer than the hub's (H50) and wins.",
        [base, item("task", HUB, v(50), "Fence (hub)", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10), {1: v(50)}, b10))],
        [item("task", DEV, v(60), "Fence (device)", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10), {1: v(60)}))])

    tie = v(50)
    c["equal-stamps-higher-origin"] = merge_case(
        "Both copies issued the same version for the priority with different values: the hub's value wins "
        "(higher origin). The device's newer title is kept too.",
        [base, item("task", HUB, tie, "Fence", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270110)), (513, u8(3))], stamps=Stamps(v(10), {513: tie}, b10))],
        [item("task", DEV, v(60), "Fence posts", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270110)), (513, u8(4))], stamps=Stamps(v(10), {513: tie, 1: v(60)}))])

    c["body-conflict"] = merge_case(
        "The note's text changed on both copies, neither based on the other: the newer text (device) stays on the "
        "item and the hub's text becomes a conflict note in \"Conflicts\", attached to the item.",
        [item("ideas", DEV, v(10), "Fencing ideas", "Posts every 2 m"),
         item("ideas", HUB, v(30), "Fencing ideas", "Posts every 2 m, oak",
              stamps=Stamps(v(10), body=(v(30), HUB, v(10), DEV)))],
        [item("ideas", DEV, v(40), "Fencing ideas", "Posts every 1.8 m",
              stamps=Stamps(v(10), body=(v(40), DEV, 0, ZERO8)))])

    c["consecutive-own-edits"] = merge_case(
        "The device edited the text twice; the hub holds the first edit. Same copy: the newer text wins, no conflict.",
        [item("ideas", DEV, v(20), "Fencing ideas", "Posts every 2 m, first",
              stamps=Stamps(v(10), body=(v(20), DEV, 0, ZERO8)))],
        [item("ideas", DEV, v(40), "Fencing ideas", "Posts every 2 m, second",
              stamps=Stamps(v(10), body=(v(40), DEV, 0, ZERO8)))])

    c["based-on-the-other"] = merge_case(
        "The hub's text was based on the device's earlier text; that earlier version arrives again: no change.",
        [item("ideas", DEV, v(10), "Fencing ideas", "Posts every 2 m"),
         item("ideas", HUB, v(30), "Fencing ideas", "Posts every 2 m, oak",
              stamps=Stamps(v(10), body=(v(30), HUB, v(10), DEV)))],
        [item("ideas", PHONE, v(25), "Fencing ideas", "Posts every 2 m",
              stamps=Stamps(v(10), body=(v(10), DEV, 0, ZERO8)))])

    c["private-conflict-note"] = merge_case(
        "A body conflict on a private item: the conflict note is private too.",
        [item("diary", DEV, v(10), "Diary", "Monday", extra=[(7, u8(1))]),
         item("diary", HUB, v(30), "Diary", "Monday (hub)", extra=[(7, u8(1))],
              stamps=Stamps(v(10), body=(v(30), HUB, v(10), DEV)))],
        [item("diary", DEV, v(40), "Diary", "Monday (device)", extra=[(7, u8(1))],
              stamps=Stamps(v(10), body=(v(40), DEV, 0, ZERO8)))])

    c["private-series-conflict-note"] = merge_case(
        "A body conflict on a changed occurrence of a private series (the occurrence's own flag is not set): "
        "the conflict note is private, as the occurrence is shown.",
        [item("weekly", DEV, v(5), "Weekly review", "Agenda", ROLE_EVENT, extra=[(7, u8(1))]),
         item("weekly 1", DEV, v(6), "Weekly review", "Agenda", ROLE_EVENT),
         link("weekly occurrence", DEV, v(7), "weekly 1", "weekly", ltype=3),
         item("weekly 1", HUB, v(30), "Weekly review", "Agenda (hub)", ROLE_EVENT,
              stamps=Stamps(v(6), body=(v(30), HUB, v(6), DEV)))],
        [item("weekly 1", DEV, v(40), "Weekly review", "Agenda (device)", ROLE_EVENT,
              stamps=Stamps(v(6), body=(v(40), DEV, 0, ZERO8)))])

    att = link("attach", DEV, v(5), "task", "ideas")
    hub_link = link("hub link", HUB, v(15), "task", "contact")
    c["deletion-vs-unchanged"] = merge_case(
        "The device deleted the task (its link's marker first, as deleteItem writes); the hub had not changed it: "
        "deleted. A link the hub added meanwhile is deleted with it (orphan sweep).",
        [base, item("ideas", DEV, v(4), "Fencing ideas", "Posts"), att, hub_link],
        [labelled(att, DEV, v(20, 1), DELETED_WITH, rid("task")), marker(ITEM, "task", DEV, v(20, 2))])

    def series_deletion(origin, secs, first=1):
        """deleteItem(series) as the device writes it: the changed occurrence's
        link (labelled with the occurrence), the occurrence (labelled with the
        series), the series' link (labelled with the series), the series."""
        return [labelled(occ_link, origin, v(secs, first), DELETED_WITH, rid("occurrence")),
                labelled(occ, origin, v(secs, first + 1), DELETED_WITH, rid("series")),
                labelled(att2, origin, v(secs, first + 2), DELETED_WITH, rid("series")),
                marker(ITEM, "series", origin, v(secs, first + 3))]

    series = item("series", DEV, v(10), "Football", None, ROLE_EVENT, extra=[(768, date(20270104))])
    occ = item("occurrence", DEV, v(11), "Football (moved)", None, ROLE_EVENT, extra=[(768, date(20270112))])
    occ_link = link("occurrence link", DEV, v(12), "occurrence", "series", 3, [(5, date(20270111))])
    att2 = link("series note", DEV, v(13), "series", "ideas")
    c["deletion-vs-later-edit"] = merge_case(
        "The device deleted a series (its changed occurrence, the links, then the series); the hub renamed the "
        "series after that. The series is kept (the hub's version already wins by version, so it is not "
        "re-issued), and the occurrence and links the same deletion took come back as new hub versions.",
        [item("ideas", DEV, v(4), "Fencing ideas", "Posts"), series, occ, occ_link, att2,
         item("series", HUB, v(60), "Football club", None, ROLE_EVENT, extra=[(768, date(20270104))],
              stamps=Stamps(v(10), {1: v(60)}, (v(10), DEV, 0, ZERO8)))],
        series_deletion(DEV, 50))

    c["role-removal"] = merge_case(
        "The device removed the task role (D20, due date and priority listed as removed); the hub had changed the "
        "title earlier (H15) and the due date later (H25). The hub's title stays; the role is gone, so its due "
        "date goes too even though its stamp is newer (format: a removed role removes its whole tag range).",
        [base, item("task", HUB, v(25), "Fence (hub)", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270120)), (513, u8(2))], stamps=Stamps(v(10), {1: v(15), 512: v(25)}, b10))],
        [item("task", DEV, v(20), "Fence", "Measure the posts", ROLE_NOTE,
              stamps=Stamps(v(10), {5: v(20), 512: v(20), 513: v(20)}))])

    c["unknown-fields"] = merge_case(
        "The device's newer firmware added a field this reference doesn't know (tag 2000); the hub changed the "
        "title. Both are kept: unknown fields merge by tag like any other.",
        [base, item("task", HUB, v(15), "Fence (hub)", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10), {1: v(15)}, b10))],
        [item("task", DEV, v(20), "Fence", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270110)), (513, u8(2)), (2000, b"\x01\x02")], stamps=Stamps(v(10), {2000: v(20)}))])

    c["link-to-deleted-item"] = merge_case(
        "The device linked a note to a task the hub has deleted: the hub deletes the link (orphan sweep).",
        [base, item("ideas", DEV, v(4), "Fencing ideas", "Posts"), marker(ITEM, "task", HUB, v(30))],
        [link("new link", DEV, v(25), "task", "ideas")])

    c["stale-stamps"] = merge_case(
        "Older firmware edited the title (D40) and wrote the old stamps back unchanged (stamped-for D10): they are "
        "stale, so every field counts as stamped D40. The hub's priority change (H50) is newer and stays.",
        [base, item("task", HUB, v(50), "Fence", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270110)), (513, u8(1))], stamps=Stamps(v(10), {513: v(50)}, b10))],
        [item("task", DEV, v(40), "Fence (old firmware)", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10), stamped_for=v(10)))])

    c["no-stamps"] = merge_case(
        "A record written before field stamps (no tag 65520) against a stamped hub record: whole-record by stamps, "
        "every field of the device's record at D40.",
        [base, item("task", HUB, v(30), "Fence", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270110)), (513, u8(1))], stamps=Stamps(v(10), {513: v(30)}, b10))],
        [Rec(ITEM, rid("task"), DEV, v(40), item("task", DEV, v(40), "Fence (no stamps)", "Measure the posts",
                                                     ROLE_TASK, extra=[(512, date(20270110)), (513, u8(2))]).fields)])

    area1 = settings_id(1)
    c["settings-fields"] = merge_case(
        "Settings area 1: the device renamed custom contact label 1 (tag 2, which is not a body in settings), the "
        "hub changed the default notebook. Field by field, no conflict note.",
        [Rec(SETTINGS, area1, DEV, v(10), [(1, rid("notebook inbox")), (2, text("Gate code"))], Stamps(v(10))),
         Rec(SETTINGS, area1, HUB, v(30), [(1, rid("notebook garden")), (2, text("Gate code"))],
             Stamps(v(10), {1: v(30)}))],
        [Rec(SETTINGS, area1, DEV, v(40), [(1, rid("notebook inbox")), (2, text("Alarm code"))],
             Stamps(v(10), {2: v(40)}))])

    c["resent-same-entry"] = merge_case(
        "An entry the hub already holds byte for byte (an unacked batch sent again): ignored.",
        [base], [base])

    c["same-version-different-bytes"] = merge_case(
        "An entry with the same origin and version as one the hub holds but different bytes: the session ends "
        "with Abort 4 (looks copied).",
        [base], [item("task", DEV, v(10), "Fence (clone)", "Measure the posts", ROLE_TASK,
                      extra=[(512, date(20270110)), (513, u8(2))])])
    del_hub = [item("ideas", DEV, v(4), "Fencing ideas", "Posts"), series, occ, occ_link, att2,
               item("series", HUB, v(60), "Football club", None, ROLE_EVENT, extra=[(768, date(20270104))],
                    stamps=Stamps(v(10), {1: v(60)}, (v(10), DEV, 0, ZERO8)))]
    del_in = series_deletion(DEV, 50)
    c["replay-deletion-vs-later-edit"] = merge_case(
        "deletion-vs-later-edit with the batch sent twice: the second time the markers already held are "
        "ignored, and the series marker changes nothing (the hub's series wins by version and the group is "
        "back). Merging is idempotent.",
        del_hub, del_in, replay=True)

    other = link("other link", DEV, v(14), "series", "old note")
    c["unlink-then-delete-stays-unlinked"] = merge_case(
        "As deletion-vs-later-edit, but just before deleting the series the user removed another of its links "
        "(D50.0, the version right before the deletion's). That marker has no label, so the link stays "
        "removed; only the labelled records come back.",
        del_hub[:1] + [item("old note", DEV, v(3), "Old note", "x"), other] + del_hub[1:],
        [marker(LINK, "other link", DEV, v(50, 0))] + series_deletion(DEV, 50))

    new_link = link("new link", DEV, v(45), "task", "ideas")
    c["new-link-then-delete-vs-later-edit"] = merge_case(
        "Since the last sync the device made a link (D45) and then deleted the task (D50); the hub renamed the "
        "task at H60. The hub never held the link live, only its labelled marker, which keeps its fields: the "
        "task is kept and the link comes back from the marker.",
        [base, item("ideas", DEV, v(4), "Fencing ideas", "Posts"),
         item("task", HUB, v(60), "Fence (hub)", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10), {1: v(60)}, b10))],
        [labelled(new_link, DEV, v(50, 1), DELETED_WITH, rid("task")), marker(ITEM, "task", DEV, v(50, 2))])

    keep = link("keep link", DEV, v(6), "task", "contact")
    c["unlink-after-hub-deletion-stays-unlinked"] = merge_case(
        "The hub deleted the task with two links (labelled markers). The device, not yet knowing, removed one "
        "of the links on purpose (D35, no label) and renamed the task (D40). The task comes back with the "
        "other link; the one the user removed stays removed.",
        [base, item("ideas", DEV, v(4), "Fencing ideas", "Posts"), link("attach", DEV, v(5), "task", "ideas"), keep,
         labelled(link("attach", DEV, v(5), "task", "ideas"), HUB, v(30, 1), DELETED_WITH, rid("task")),
         labelled(keep, HUB, v(30, 2), DELETED_WITH, rid("task")), marker(ITEM, "task", HUB, v(30, 3))],
        [marker(LINK, "keep link", DEV, v(35)),
         item("task", DEV, v(40), "Fence (renamed)", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10), {1: v(40)}))])

    att = link("attach", DEV, v(5), "task", "ideas")
    c["hub-deletion-vs-later-device-edit"] = merge_case(
        "The hub deleted the task (its link's labelled marker, then the task's). The device, not yet "
        "knowing, linked a note to it (D35) and later renamed it (D40). The new link is written and swept; "
        "then the rename brings the task back, with the link the deletion took and the swept link.",
        [base, item("ideas", DEV, v(4), "Fencing ideas", "Posts"), att,
         labelled(att, HUB, v(30, 1), DELETED_WITH, rid("task")), marker(ITEM, "task", HUB, v(30, 2))],
        [link("device link", DEV, v(35), "ideas", "task"),
         item("task", DEV, v(40), "Fence (renamed)", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10), {1: v(40)}))])

    c["device-clock-ahead"] = merge_case(
        "The device's clock is 90 s ahead of the hub's (allowed): its due-date change arrives as D(+3690 s) "
        "while the hub's wall clock says +3600 s. The hub's clock moves above the batch first, so the merge "
        "result is above the device's entry and wins everywhere.",
        [base, item("task", HUB, v(50), "Fence", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270110)), (513, u8(1))], stamps=Stamps(v(10), {513: v(50)}, b10))],
        [item("task", DEV, v(3690), "Fence", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270115)), (513, u8(2))], stamps=Stamps(v(10), {512: v(3690)}))])

    c["incoming-equal-result-loses-by-version"] = merge_case(
        "The hub holds a re-issue of the device's first version (H70, nothing changed). The device changed the "
        "title at D60. The result equals the device's entry, but D60 loses to H70 by version, so it is "
        "written as a new hub version instead.",
        [base, item("task", HUB, v(70), "Fence", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10), body=b10))],
        [item("task", DEV, v(60), "Fence repairs", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10), {1: v(60)}))])

    c["hub-equal-result-loses-by-version"] = merge_case(
        "The hub changed the priority at H30. The device saved the task at D60 without changing anything "
        "(all stamps older). The result equals the hub's record, but H30 loses to D60 by version, so the "
        "hub writes it again as a new hub version; otherwise the device would keep the old priority.",
        [base, item("task", HUB, v(30), "Fence", "Measure the posts", ROLE_TASK,
                    extra=[(512, date(20270110)), (513, u8(1))], stamps=Stamps(v(10), {513: v(30)}, b10))],
        [item("task", DEV, v(60), "Fence", "Measure the posts", ROLE_TASK,
              extra=[(512, date(20270110)), (513, u8(2))], stamps=Stamps(v(10)))])

    note = item("ideas", DEV, v(10), "Fencing ideas", "Posts every 2 m")
    note_link = link("attach", DEV, v(11), "task", "ideas")
    c["restore-latest-after-hub-deletion"] = merge_case(
        "The hub deleted a note and its link (a labelled marker). The device's Restore latest writes the "
        "note again at D100, every field stamped at D100. The note comes back, with the link.",
        [note, base, note_link,
         labelled(note_link, HUB, v(30, 1), DELETED_WITH, rid("ideas")), marker(ITEM, "ideas", HUB, v(30, 2))],
        [item("ideas", DEV, v(100), "Fencing ideas", "Posts every 2 m")])

    c["restore-from-backup-keeps-other-text"] = merge_case(
        "The backup holds the note's text from D20. Since then the desktop typed more (H70, based on D20), "
        "which had already synced to the device. Restore from backup on the device writes the backup's text "
        "at D100, as if typed on top of the backup's own body (based on nothing, as D20 was this copy's). The "
        "desktop's text conflicts and is kept as a conflict note; the backup's text stays on the item.",
        [item("ideas", DEV, v(20), "Fencing ideas", "Posts every 2 m"),
         item("ideas", HUB, v(70), "Fencing ideas", "Posts every 2 m, oak",
              stamps=Stamps(v(20), body=(v(70), HUB, v(20), DEV)))],
        [item("ideas", DEV, v(100), "Fencing ideas", "Posts every 2 m")])

    c["restore-from-backup-replaces-own-text"] = merge_case(
        "The backup holds the text from D20; the device itself typed more at D40. Restore from backup at "
        "D100: same origin, so the backup's text replaces the device's own later text, with no conflict note.",
        [item("ideas", DEV, v(20), "Fencing ideas", "Posts every 2 m"),
         item("ideas", DEV, v(40), "Fencing ideas", "Posts every 2 m, mine",
              stamps=Stamps(v(20), body=(v(40), DEV, 0, ZERO8)))],
        [item("ideas", DEV, v(100), "Fencing ideas", "Posts every 2 m")])

    rolled_hub = [item("ideas", DEV, v(20), "Fencing ideas", "Posts every 2 m"),
                  item("ideas", HUB, v(70), "Fencing ideas", "Posts every 2 m, oak",
                       stamps=Stamps(v(20), body=(v(70), HUB, v(20), DEV)))]
    restored = item("ideas", DEV, v(100), "Fencing ideas", "Posts every 2 m",
                    stamps=Stamps(v(100), body=(v(100), DEV, v(70), HUB)))
    c["restore-from-backup-rolls-back-edited-other-text"] = merge_case(
        "Backup from D20. The desktop's text H70 (based on D20) synced to the device, which then edited it "
        "(D80, based on H70). Restore from backup at D100: the current body is this copy's own, so the restored "
        "body keeps its based-on (H70). Once edited here, the desktop's text counts as this copy's (owner, "
        "2026-12-24): no conflict, the text is rolled back.",
        rolled_hub + [item("ideas", DEV, v(80), "Fencing ideas", "Posts every 2 m, oak, larch",
                           stamps=Stamps(v(20), body=(v(80), DEV, v(70), HUB)))],
        [restored])

    c["restore-from-backup-rolls-back-edited-other-text-unsynced"] = merge_case(
        "As restore-from-backup-rolls-back-edited-other-text, but the device's edit D80 never reached the hub "
        "before the restore. The restored body is based on H70, the hub's current text: no conflict, rolled "
        "back all the same.",
        rolled_hub, [restored])

    c["conflicts-notebook-deleted"] = merge_case(
        "A body conflict while the hub holds the \"Conflicts\" notebook as deleted (the user deleted it): the "
        "notebook is written again before the note, so the note never lands in a deleted notebook.",
        [Rec(NOTEBOOK, CONFLICTS_NOTEBOOK, HUB, v(5), marker=True),
         item("ideas", DEV, v(10), "Fencing ideas", "Posts every 2 m"),
         item("ideas", HUB, v(30), "Fencing ideas", "Posts every 2 m, oak",
              stamps=Stamps(v(10), body=(v(30), HUB, v(10), DEV)))],
        [item("ideas", DEV, v(40), "Fencing ideas", "Posts every 1.8 m",
              stamps=Stamps(v(10), body=(v(40), DEV, 0, ZERO8)))])

    c["replay-body-conflict"] = merge_case(
        "A body conflict where the hub's text is newer (H50): the device's text becomes a conflict note and "
        "nothing else is written. The same batch sent again finds the note already made: no new note, no "
        "second count.",
        [item("ideas", DEV, v(10), "Fencing ideas", "Posts every 2 m"),
         item("ideas", HUB, v(50), "Fencing ideas", "Posts every 2 m, oak",
              stamps=Stamps(v(10), body=(v(50), HUB, v(10), DEV)))],
        [item("ideas", DEV, v(40), "Fencing ideas", "Posts every 1.8 m",
              stamps=Stamps(v(10), body=(v(40), DEV, 0, ZERO8)))], replay=True)
    return c


# ---------------------------------------------------------------- export

def winning(entries):
    best = {}
    for e in entries:
        b = best.get(e.id)
        if b is None or wins(e.version, e.origin, b.version, b.origin):
            best[e.id] = e
    return best


def export(entries, vector, areas, previous_areas):
    out = []
    for e in winning(entries).values():
        newly = e.type == SETTINGS and e.id[15] in areas and e.id[15] not in previous_areas
        if e.type == SETTINGS and e.id[15] not in areas:
            continue
        if e.version > vector.get(e.origin, 0) or newly:
            out.append(e)
    return sorted(out, key=lambda r: (r.version, r.origin))


def export_case(about, entries, vector, areas, previous_areas):
    return {"about": about, "store": entries_json(entries),
            "receiverVector": [{"copyId": c.hex(), "version": ver} for c, ver in sorted(vector.items())],
            "sharedAreas": sorted(areas), "previousSharedAreas": sorted(previous_areas),
            "expectSend": entries_json(export(entries, vector, areas, previous_areas))}


def export_cases():
    c = {}
    store = [
        item("old note", DEV, v(5), "Old", "Already synced"),
        item("edited twice", DEV, v(10), "First", "x"),
        item("edited twice", DEV, v(30), "Second", "x", stamps=Stamps(v(10), {1: v(30)})),
        item("relayed", PHONE, v(20), "From the phone", "y"),
        item("phone old", PHONE, v(3), "Phone, synced", "z"),
        item("gone", DEV, v(12), "To delete", "w"),
        marker(ITEM, "gone", DEV, v(25)),
        item("superseded", DEV, v(14), "Mine", "q"),
        item("superseded", PHONE, v(22), "Phone's", "q", stamps=Stamps(v(14), {1: v(22)}, (v(14), DEV, 0, ZERO8))),
    ]
    c["records-above-vector"] = export_case(
        "Send only winning entries above the receiver's vector for their origin, in ascending version order: "
        "the newer of two edits, a deletion marker, a record relayed from a third copy; not the one at or below "
        "the vector, and not an entry that lost to a newer one from another copy.",
        store, {DEV: v(8), PHONE: v(21)}, {1, 13}, {1, 13})
    sstore = [
        Rec(SETTINGS, settings_id(1), DEV, v(30), [(1, rid("notebook inbox"))], Stamps(v(30))),
        Rec(SETTINGS, settings_id(7), DEV, v(31), [(2, u8(0))], Stamps(v(31))),
        Rec(SETTINGS, settings_id(13), DEV, v(5), [], Stamps(v(5))),
    ]
    c["settings-areas"] = export_case(
        "Settings: area 1 (shared, above the vector) is sent; area 7 (not shared) never is; area 13 is newly "
        "shared since the last session, so it is sent once although it is below the vector.",
        sstore, {DEV: v(10)}, {1, 13}, {1})
    return c


# ---------------------------------------------------------------- clock and ID list

def clock_cases():
    trusted = T0 + 3600 * 1000
    day = 86400000
    ok = item("ok", DEV, v(10), "Fine", "a")
    edge = Rec(ITEM, rid("edge"), DEV, ((trusted + day) << 16) | 5, [(1, text("Exactly a day ahead"))],
               Stamps(((trusted + day) << 16) | 5))
    ahead = Rec(ITEM, rid("ahead"), DEV, ((trusted + day + 1) << 16), [(1, text("A day and 1 ms ahead"))],
                Stamps((trusted + day + 1) << 16))
    return {"about": "A receiver refuses a batch holding an entry whose version's time part is more than "
                     "86,400,000 ms ahead of its trusted time: Abort 9, nothing from that batch written "
                     "(docs/pim-sync-protocol.md, Clocks).",
            "receiverTrustedTime": trusted,
            "cases": [
                {"name": "exactly a day ahead is accepted", "batch": entries_json([ok, edge]), "expect": {"abort": None, "written": [ok.hex(), edge.hex()]}},
                {"name": "more than a day ahead refuses the whole batch", "batch": entries_json([ok, ahead]),
                 "expect": {"abort": 9, "written": []}},
            ]}


def idlist_cases():
    store = [item("kept", DEV, v(10), "Kept", "a"), item("deleted elsewhere", PHONE, v(12), "Gone", "b"),
             item("not covered", PHONE, v(40), "Newer than the hub knows", "c"),
             item("own new", DEV, v(45), "Sent this session", "d"),
             Rec(SETTINGS, settings_id(1), DEV, v(20), [(1, rid("notebook inbox"))], Stamps(v(20))),
             Rec(SETTINGS, settings_id(7), DEV, v(31), [(2, u8(0))], Stamps(v(31)))]
    shared = {1, 13}
    hub_ids = sorted([rid("kept"), rid("own new"), settings_id(1)])
    hub_vector = {DEV: v(45), PHONE: v(30)}
    drop = [r for r in winning(store).values()
            if r.version <= hub_vector.get(r.origin, 0) and r.id not in hub_ids
            and not (r.type == SETTINGS and r.id[15] not in shared)]
    return {"about": "First session of a pairing after the hub removed markers: the copy deletes, without "
                     "markers, every record the hub's Done vector covers but the hub's ID list lacks "
                     "(design D8). Only synced records count: the area 7 settings record (device only, covered by "
                     "the vector, never listed) is kept.",
            "store": entries_json(store), "sharedAreas": sorted(shared), "hubIds": [i.hex() for i in hub_ids],
            "hubVector": [{"copyId": c.hex(), "version": ver} for c, ver in sorted(hub_vector.items())],
            "expectDeleted": sorted(r.id.hex() for r in drop)}


# ---------------------------------------------------------------- pim-projects

PROJECTS = OUT.parent / "projects"
NONE_ID = bytes(16)  # the all-zero ID: "none"


def i64(n):
    return struct.pack("<q", n)


def plain_item(name, origin, version, title, roles, notebook_id, extra=(), body=None):
    """An item with an explicit tag 6 value (`item` always names a notebook)."""
    f = [(1, text(title))] + ([(2, text(body))] if body is not None else [])
    f += [(3, ts(T0 - 86400000)), (5, u8(roles)), (6, notebook_id)] + list(extra)
    return Rec(ITEM, rid(name), origin, version, f, Stamps(version))


def project(name, origin, version, title, fields=(), notebook_id=NONE_ID, body=None):
    return plain_item(name, origin, version, title, ROLE_PROJECT, notebook_id, fields, body)


def file_item(name, origin, version, file_name="Quote - tiler.pdf", size=1234567, media="application/pdf"):
    """A file attached on the hub (pim-projects D6); by default "Quote - tiler.pdf"."""
    digest = hashlib.sha256(b"fixture bytes of " + text(file_name)).digest()
    return plain_item(name, origin, version, file_name.rsplit(".", 1)[0], ROLE_FILE, NONE_ID,
                      [(1536, text(file_name)), (1537, i64(size)), (1538, digest),
                       (1539, text(media)), (1540, text("OFFICE-PC"))])


RETIRED_PROJECT_TAGS = (1280, 1281, 1284)  # status, priority, finished at (pim-projects D18)


def project_view(rec):
    """What a reader sees of a project: its dates. The retired tags (D18)
    are listed apart: a reader drops them and writes the project without them."""
    def one(tag):
        vals = rec.values(tag)
        return vals[-1] if vals else None
    out = {}
    for tag, key in ((1282, "startDate"), (1283, "targetDate")):
        if one(tag):
            out[key] = struct.unpack("<I", one(tag))[0]
    retired = [t for t in RETIRED_PROJECT_TAGS if t in rec.tags()]
    if retired:
        out["retiredFields"] = retired
    return out


def file_view(rec):
    def one(tag):
        vals = rec.values(tag)
        return vals[-1] if vals else None
    out = {"name": one(1536).decode(), "size": struct.unpack("<q", one(1537))[0], "sha256": one(1538).hex()}
    if one(1539):
        out["mediaType"] = one(1539).decode()
    out["addedOn"] = one(1540).decode()
    return out


KNOWN_ITEM_TAGS = set(range(1, 11)) | set(range(32, 37)) | {256} | set(range(512, 518)) | set(range(768, 776)) \
    | set(range(1024, 1041)) | set(range(1280, 1285)) | set(range(1536, 1541))


def store_case():
    """Cases 1-5: one store a reader opens; what it must see."""
    inbox, home = rid("notebook inbox"), rid("notebook home")
    recs = [
        Rec(NOTEBOOK, inbox, DEV, v(1), [(1, text("Inbox"))]),
        Rec(NOTEBOOK, home, DEV, v(2), [(1, text("Home"))]),
        Rec(SETTINGS, settings_id(1), DEV, v(3), [(1, inbox)], Stamps(v(3))),
        Rec(TAG, rid("tag renovation"), HUB, v(4), [(1, text("Renovation"))]),
        project("bathroom", HUB, v(10), "Bathroom renovation", body="Retile and fit a new shower.", fields=[
            (1282, date(20261201)), (1283, date(20261222))]),
        project("kitchen", DEV, v(18), "Kitchen", fields=[
            (1280, u8(3)), (1281, u8(1)), (1283, date(20270601)), (1284, ts(T0 - 2 * 86400000))]),
        project("garden", DEV, v(11), "Garden", fields=[(1283, date(20270301))], notebook_id=inbox),
        plain_item("order tiles", DEV, v(12), "Order tiles", ROLE_TASK, NONE_ID, [(512, date(20270115))]),
        plain_item("tile sizes", HUB, v(13), "Tile sizes", ROLE_NOTE, home, body="30 x 60 cm"),
        file_item("quote", HUB, v(14)),
        plain_item("newer firmware", HUB, v(15), "Written by newer firmware", ROLE_NOTE | 64, inbox,
                   [(1792, b"\x01\x02\x03")]),
        link("bathroom tag", HUB, v(20), "bathroom", "tag renovation", 4),
        link("tiles in bathroom", DEV, v(21), "order tiles", "bathroom", LINK_IN_PROJECT),
        link("sizes in bathroom", HUB, v(22), "tile sizes", "bathroom", LINK_IN_PROJECT),
        link("quote of sizes", HUB, v(23), "quote", "tile sizes", LINK_ATTACHMENT_OF),
        plain_item("old sizes", HUB, v(16), "Old tile sizes", ROLE_NOTE, home, body="20 x 20 cm"),
        file_item("photo", HUB, v(17), "Bathroom photo.jpg", 345678, "image/jpeg"),
        link("tiles in bathroom again", HUB, v(24), "order tiles", "bathroom", LINK_IN_PROJECT),
        link("photo of sizes", HUB, v(25), "photo", "tile sizes", LINK_ATTACHMENT_OF),
        link("photo of old sizes", PHONE, v(26), "photo", "old sizes", LINK_ATTACHMENT_OF),
    ]
    names = {rid(n): n for n in ("bathroom", "garden", "kitchen", "order tiles", "tile sizes", "quote", "newer firmware",
                                 "old sizes", "photo")}
    items = []
    for r in sorted((r for r in recs if r.type == ITEM), key=lambda r: r.id):
        roles = r.roles()
        nb = r.values(6)[0].hex() if in_notebook(roles) else None  # D1 of tasks-without-notebooks
        e = {"id": r.id.hex(), "name": names[r.id], "title": r.values(1)[0].decode(), "roles": roles, "notebook": nb}
        if roles & ROLE_PROJECT:
            e["project"] = project_view(r)
        if roles & ROLE_FILE:
            e["file"] = file_view(r)
        unknown = sorted(t for t in r.tags() if t not in KNOWN_ITEM_TAGS)
        if unknown:
            e["unknownFields"] = unknown
        items.append(e)
    links = [{"id": r.id.hex(), "from": r.values(1)[0].hex(), "to": r.values(2)[0].hex(), "type": r.values(3)[0][0]}
             for r in sorted((r for r in recs if r.type == LINK), key=lambda r: r.id)]

    def ids(*ns):
        return sorted(rid(n).hex() for n in ns)
    # Two "attachment of" links for one file: the lowest link ID counts.
    photo_note = min((rid("photo of sizes"), "tile sizes"), (rid("photo of old sizes"), "old sizes"))[1]
    attached = {"tile sizes": ["quote"], "old sizes": []}
    attached[photo_note].append("photo")
    return {
        "about": "pim-projects cases 1-5 in one store: a project with every field and "
                 "an all-zero notebook (bathroom); a project whose notebook field names the default notebook, as "
                 "older firmware may write it (garden); a project with the retired status, priority and finished "
                 "fields (kitchen, D18), which a reader drops: on its next write they are gone; a file item with its \"attachment of\" link (quote); "
                 "\"in project\" links (order tiles, tile sizes); an item with the unknown role bit 64 and an "
                 "unknown field (newer firmware); two \"in project\" links for one pair, which count as one "
                 "membership; a file with two \"attachment of\" links, where the lowest link ID counts (photo). "
                 "Every entry loads and is held byte for byte until it is next written.",
        "store": entries_json(recs),
        "defaultNotebook": inbox.hex(),
        "expect": {
            "items": items,
            "links": links,
            "inNotebook": {inbox.hex(): ids("newer firmware"),
                           home.hex(): ids("tile sizes", "old sizes")},
            "projectsOf": {rid("order tiles").hex(): ids("bathroom"), rid("tile sizes").hex(): ids("bathroom")},
            "membersOf": {rid("bathroom").hex(): ids("order tiles", "tile sizes"), rid("garden").hex(): [],
                          rid("kitchen").hex(): []},
            "attachmentsOf": {rid(n).hex(): ids(*f) for n, f in sorted(attached.items())},
            "removeMembership": [{"member": rid("order tiles").hex(), "project": rid("bathroom").hex(),
                                  "deletes": ids("tiles in bathroom", "tiles in bathroom again")}],
        },
    }


class Writer:
    """A store's own clock for deleteItem: each new version is the larger of
    the wall clock (counter 0) and the last version plus one; it starts above
    the highest version held (format: IDs, copy IDs and versions)."""

    def __init__(self, entries, origin, wall_ms):
        self.origin, self.wall_ms = origin, wall_ms
        self.clock = max(e.version for e in entries)

    def next(self):
        self.clock = max(self.wall_ms << 16, self.clock + 1)
        return self.clock


def delete_note_with_file(store, note_name, origin, wall_ms):
    """deleteItem(note) as the format describes it (link type 6): each file
    first (its links "deleted with" the file, then the file "deleted with" the
    note), then the note's other links "deleted with" the note, then the
    note's own plain marker. Links in ID order."""
    cur = winning(store)
    w = Writer(store, origin, wall_ms)
    note = rid(note_name)
    live_links = sorted((r for r in cur.values() if r.type == LINK and not r.marker), key=lambda r: r.id)
    files = sorted({r.values(1)[0] for r in live_links if r.values(3)[0][0] == LINK_ATTACHMENT_OF
                    and r.values(2)[0] == note})
    out, gone = [], set()
    for f in files:
        for ln in live_links:
            if f in (ln.values(1)[0], ln.values(2)[0]):
                out.append(labelled(ln, origin, w.next(), DELETED_WITH, f))
                gone.add(ln.id)
        out.append(labelled(cur[f], origin, w.next(), DELETED_WITH, note))
    for ln in live_links:
        if ln.id not in gone and note in (ln.values(1)[0], ln.values(2)[0]):
            out.append(labelled(ln, origin, w.next(), DELETED_WITH, note))
    out.append(Rec(ITEM, note, origin, w.next(), marker=True))
    return out


def checked_merge_case(about, hub, incoming):
    """merge_case, and the same batch merged again writes nothing (design D6:
    idempotent)."""
    case = merge_case(about, hub, incoming, end=True)
    hb = Hub(hub, MERGE_TIME, LOCAL_DATE)
    hb.receive_batch(incoming)
    hb.end_of_direction()
    again = Hub(hb.log, MERGE_TIME, LOCAL_DATE)
    again.receive_batch(incoming)
    again.end_of_direction()
    assert not again.written and not again.abort, about
    return case


def project_cases():
    """Cases 6-8: merges, and deleteItem on a note that has a file."""
    task = item("order tiles", DEV, v(10), "Order tiles", None, ROLE_TASK, notebook=None)
    bathroom = project("bathroom", HUB, v(5), "Bathroom renovation")
    kitchen = project("kitchen", HUB, v(6), "Kitchen")
    merges = {}
    merges["two-projects"] = checked_merge_case(
        "Case 6. The device added task \"Order tiles\" to \"Bathroom renovation\" (D40); before they synced, the "
        "hub added it to \"Kitchen\" (H50). Each membership is its own link, so the device's link is written as "
        "it is and the task is in both projects.",
        [task, bathroom, kitchen, link("tiles in kitchen", HUB, v(50), "order tiles", "kitchen", LINK_IN_PROJECT)],
        [link("tiles in bathroom", DEV, v(40), "order tiles", "bathroom", LINK_IN_PROJECT)])

    note = item("tile sizes", HUB, v(11), "Tile sizes", "30 x 60 cm", notebook="home")
    quote = file_item("quote", HUB, v(12))
    held = [bathroom, note, quote, link("quote of sizes", HUB, v(13), "quote", "tile sizes", LINK_ATTACHMENT_OF),
            link("sizes in bathroom", HUB, v(14), "tile sizes", "bathroom", LINK_IN_PROJECT)]
    deletion = delete_note_with_file(held, "tile sizes", DEV, T0 + 50 * 1000)
    delete = {"note-with-file": {
        "about": "Case 7. deleteItem on note \"Tile sizes\", which has the file \"Quote - tiler\" and is in a "
                 "project. The file's link is deleted \"with\" the file, the file \"with\" the note, the note's "
                 "\"in project\" link \"with\" the note, then the note (a plain marker). Each labelled marker "
                 "keeps the record's fields. The project is not changed.",
        "copyId": DEV.hex(), "wallClock": T0 + 50 * 1000, "store": entries_json(held),
        "deleteItem": rid("tile sizes").hex(), "expectWritten": entries_json(deletion)}}

    merges["note-with-file-deleted"] = checked_merge_case(
        "Case 7 at the hub: the device's deleteItem of a note with a file (projects/delete/note-with-file). The "
        "hub had not changed the note: every marker is written as it is, and nothing is left to sweep.",
        held, deletion)

    merges["note-with-file-deleted-vs-later-edit"] = checked_merge_case(
        "Case 7, note kept: the hub renamed the note (H60) after the device deleted it (D50). The note is kept, "
        "and the file, its link and the note's \"in project\" link come back from their labelled markers as new "
        "hub versions.",
        held + [item("tile sizes", HUB, v(60), "Tile sizes (hub)", "30 x 60 cm", notebook="home",
                     stamps=Stamps(v(11), {1: v(60)}))],
        deletion)

    old_fw = [labelled(held[3], DEV, v(50, 0), DELETED_WITH, rid("tile sizes")),
              labelled(held[4], DEV, v(50, 1), DELETED_WITH, rid("tile sizes")),
              marker(ITEM, "tile sizes", DEV, v(50, 2))]
    merges["orphan-file-after-old-firmware-delete"] = checked_merge_case(
        "Case 8. Firmware older than pim-projects deleted note \"Tile sizes\": it labels the note's links "
        "(the file's \"attachment of\" link included) and deletes the note, but leaves the file. The hub's "
        "orphan sweep deletes the file with a marker labelled \"swept for\" the note, so the file would come "
        "back with the note.",
        held, old_fw)

    merges["file-after-note-deleted"] = checked_merge_case(
        "Case 8, other order: the hub holds note \"Tile sizes\" deleted; a file and its \"attachment of\" link, "
        "made on another hub before it knew, arrive through the device. The link names a deleted note, so the "
        "sweep deletes the link (\"swept for\" the file) and the file (\"swept for\" the note).",
        [bathroom, note, marker(ITEM, "tile sizes", HUB, v(30))],
        [file_item("quote", PHONE, v(20)),
         link("quote of sizes", PHONE, v(21), "quote", "tile sizes", LINK_ATTACHMENT_OF)])
    merges["file-link-deleted-note-lives"] = checked_merge_case(
        "Case 9. The file's \"attachment of\" link was deleted on another copy (a plain marker, relayed by the "
        "device) while the note lives. At the end of the direction the file has no live link, so the sweep "
        "deletes it, \"swept for\" the file itself: the note still lives, so naming it would bring the file back "
        "whenever the note arrived again.",
        held, [marker(LINK, "quote of sizes", PHONE, v(40))])

    merges["file-never-linked"] = checked_merge_case(
        "Case 9, no link at all: a file item arrives and no \"attachment of\" link comes with it by the end of "
        "the direction. It names no note, so the sweep deletes it \"swept for\" the file itself.",
        [bathroom, note], [file_item("quote", PHONE, v(20))])

    swept = Hub([bathroom, note], MERGE_TIME, LOCAL_DATE)
    swept.receive_batch([file_item("quote", PHONE, v(20))])
    swept.end_of_direction()
    merges["file-late-link"] = checked_merge_case(
        "Case 10. After file-never-linked, the file's \"attachment of\" link arrives in a later session (a relay "
        "cut between the file and its link). The file was swept \"for\" itself and its note lives, so the hub "
        "brings the file back instead of sweeping the link.",
        list(swept.log), [link("quote of sizes", PHONE, v(21), "quote", "tile sizes", LINK_ATTACHMENT_OF)])

    other = item("old sizes", HUB, v(15), "Old tile sizes", None, notebook="home")
    two = held + [other, link("quote of old sizes", PHONE, v(16), "quote", "old sizes", LINK_ATTACHMENT_OF)]
    counting = min(["quote of sizes", "quote of old sizes"], key=lambda n: rid(n))
    deleted_name = "old sizes" if counting == "quote of sizes" else "tile sizes"
    merges["file-other-note-deleted"] = checked_merge_case(
        "Case 11. The file has two \"attachment of\" links (two copies attached it before syncing); the note "
        "of the link that does not count (the higher link ID) is deleted. As on the device, only the counting "
        "link's note takes the file: the other note's link is swept and the file stays.",
        two, [marker(ITEM, deleted_name, DEV, v(50))])
    return merges, delete


def write_projects():
    dump(PROJECTS / "store.json", store_case())
    merges, delete = project_cases()
    for name, case in merges.items():
        dump(PROJECTS / "merge" / f"{name}.json", case)
    for name, case in delete.items():
        dump(PROJECTS / "delete" / f"{name}.json", case)


# ---------------------------------------------------------------- tasks-without-notebooks

TASKS = OUT.parent / "tasks"
ROLE_UNKNOWN = 64  # a role bit this version doesn't know
TIDY_TIME = T0 + 3600 * 1000  # the copy's wall clock when it tidies
TASK_TAGS, EVENT_TAGS, REPEAT_TAGS = range(512, 768), range(768, 1024), (9, 10)
SOURCE_TAGS = range(32, 37)  # source fields, copied to the task (design D4)
LINK_ATTACHED, LINK_SUBTASK, LINK_OCCURRENCE, LINK_TAG = 1, 2, 3, 4


def in_notebook(roles):
    """Design D1: project and file take an item out; note and contact put it
    in; an event is in unless it is also a task."""
    if roles & (ROLE_PROJECT | ROLE_FILE):
        return False
    if roles & (ROLE_NOTE | ROLE_CONTACT):
        return True
    return roles & (ROLE_EVENT | ROLE_TASK) == ROLE_EVENT


def task_mixed(roles):
    """Design D2: the task role with the note or contact role is refused."""
    return bool(roles & ROLE_TASK) and bool(roles & (ROLE_NOTE | ROLE_CONTACT))


def needs_clear(rec):
    """Design D4 part 2: a task, project or file in no notebook whose tag 6
    is not all-zero."""
    roles = rec.roles()
    return bool(roles & (ROLE_TASK | ROLE_PROJECT | ROLE_FILE)) and not in_notebook(roles) \
        and rec.values(6) and rec.values(6)[-1] != NONE_ID


def titem(name, origin, version, title, roles, notebook_id, extra=(), body=None):
    """An item as encodeItem writes it: a changed time (tag 4) two hours
    before T0, a note position (tag 256, 0) on a note, and no roles field
    when it has none."""
    extra = [(4, ts(T0 - 7200000))] + list(extra)
    if roles & ROLE_NOTE and not any(t == 256 for t, _ in extra):
        extra.append((256, i64(0)))
    rec = plain_item(name, origin, version, title, roles, notebook_id, extra, body)
    if roles == 0:
        rec.fields = [(t, b) for t, b in rec.fields if t != 5]
    return rec


def flip(id_, mask):
    """An ID worked out from another: its first byte XOR mask (design D4)."""
    return bytes([id_[0] ^ mask]) + id_[1:]


def by_tag(fields):
    out = {}
    for t, b in fields:
        out.setdefault(t, []).append(b)
    return out


def is_task_only(rec):
    """A live item that can be the split's task: the task role, no note or
    contact role."""
    return rec.type == ITEM and not rec.marker and rec.roles() & ROLE_TASK and not task_mixed(rec.roles())


class TidyStore:
    """A store copy that runs the tidy (design D4) as the format describes
    it: every write is one log entry, stamped as any save (format: "What a
    writer does on every save"). Its clock starts above the highest version
    held; each new version is the larger of the wall clock (counter 0) and
    the last version plus one."""

    def __init__(self, entries, wall_ms, origin=DEV):
        self.log = list(entries)
        self.wall_ms, self.origin = wall_ms, origin
        self.clock = max(e.version for e in self.log)
        self.written = []

    def next(self):
        self.clock = max(self.wall_ms << 16, self.clock + 1)
        return self.clock

    def current(self, id_):
        best = None
        for e in self.log:
            if e.id == id_ and (best is None or wins(e.version, e.origin, best.version, best.origin)):
                best = e
        return best

    def live(self, rtype):
        cur = {}
        for e in self.log:
            if e.type == rtype and e.id not in cur:
                cur[e.id] = self.current(e.id)
        return sorted((r for r in cur.values() if not r.marker), key=lambda r: r.id)

    def append(self, rec):
        self.log.append(rec)
        self.written.append(rec)

    def worked_out(self, base, first, usable):
        """The first of base XOR first, first + 2, first + 4, ... (byte 0)
        that holds no record or a record `usable` accepts; None if all are
        taken."""
        for mask in range(first, 256, 2):
            id_ = flip(base, mask)
            prev = self.current(id_)
            if prev is None or usable(prev):
                return id_
        return None

    def write_item(self, id_, fields, touch_changed=True):
        """Writes the item with the format's stamp diff against the stored
        entry, or as new. Tag 4 is set to now only when another field
        differs (touch_changed). Writes nothing when nothing differs."""
        prev = self.current(id_)
        new = by_tag(fields)
        if prev is None or prev.marker:
            ver = self.next()
            self.append(Rec(ITEM, id_, self.origin, ver, fields, Stamps(ver)))
            return
        old = by_tag(prev.fields)
        changed = {t for t in set(old) | set(new) if t != 4 and old.get(t) != new.get(t)}
        if not changed:
            return
        if touch_changed:
            new[4] = [ts(self.wall_ms)]
            if old.get(4) != new[4]:
                changed.add(4)
        else:
            new[4] = old.get(4, [])
        ver = self.next()
        base, stamps, body = effective(prev)
        stamp = {t: (ver if t in changed else stamps.get(t, base)) for t in set(old) | set(new) | set(stamps)}
        stamp.pop(2, None)  # the tidy never changes a body: its stamp stays
        listed = {t: s for t, s in stamp.items() if s != base}
        keep_body = body if body != (base, self.origin, 0, ZERO8) else None
        out = [(t, b) for t in sorted(new) for b in new[t]]
        self.append(Rec(ITEM, id_, self.origin, ver, out, Stamps(base, listed, keep_body)))

    def ensure_link(self, base, first, fields):
        """Writes the link at its worked-out ID: a live link of the same
        type to the same record there is rewritten if it differs; anything
        else there is taken."""
        def usable(prev):
            want = by_tag(fields)
            return prev.type == LINK and not prev.marker and list(prev.values(2)) == want[2] \
                and list(prev.values(3)) == want[3]
        id_ = self.worked_out(base, first, usable)
        if id_ is None:
            return
        prev = self.current(id_)
        if prev is not None and sorted(prev.fields) == sorted(fields):
            return
        self.append(Rec(LINK, id_, self.origin, self.next(), fields))

    def tidy(self):
        """Design D4. The work list first, then each item read again."""
        # Splits first: a split's task gets tag 6 zero in its own write, so
        # the count of writes doesn't depend on the order of the items.
        items = self.live(ITEM)
        work = [(r.id, "split") for r in items if task_mixed(r.roles())]
        work += [(r.id, "clear") for r in items if not task_mixed(r.roles()) and needs_clear(r)]
        for id_, kind in work:
            r = self.current(id_)
            if r is None or r.marker or r.type != ITEM:
                continue
            if kind == "split" and task_mixed(r.roles()):
                self.split(r)
            elif kind == "clear" and needs_clear(r):
                fields = [(t, b) for t, b in r.fields if t != 6] + [(6, NONE_ID)]
                self.write_item(r.id, fields, touch_changed=False)
        return len(work)

    def split(self, x):
        roles = x.roles()
        has_event = bool(roles & ROLE_EVENT)
        xf = by_tag(x.fields)
        task_f = [(t, b) for t, b in x.fields if t in TASK_TAGS]
        event_f = [(t, b) for t, b in x.fields if t in EVENT_TAGS] if has_event else []
        repeat_f = [(t, b) for t, b in x.fields if t in REPEAT_TAGS]

        yid = self.worked_out(x.id, 0x01, is_task_only)
        if yid is None:
            return  # every worked-out ID taken: X stays mixed
        prev = self.current(yid)
        if prev is None:
            y_roles = ROLE_TASK | (ROLE_EVENT if has_event else 0)
            f = [(1, b) for b in xf.get(1, [])] + [(3, ts(self.wall_ms)), (4, ts(self.wall_ms)),
                                                  (5, u8(y_roles)), (6, NONE_ID)]
            f += [(t, b) for t, b in x.fields if t in (7, 8) or t in SOURCE_TAGS]
            f += task_f + event_f
            if has_event or 512 in xf:
                f += repeat_f
            self.write_item(yid, sorted(f, key=lambda p: p[0]))
        else:
            # A resume, or old firmware gave X the task role back: the task
            # there gets X's task fields in place of its own, and X's event
            # fields and repeat if X has the event role.
            y_roles = prev.roles() | ROLE_TASK | (ROLE_EVENT if has_event else 0)
            # Without X's event, X's repeat goes over only if the task has a
            # start for it (its event, or X's due date); else it keeps its own.
            take_repeat = has_event or (repeat_f and (y_roles & ROLE_EVENT or 512 in xf))
            drop = set(TASK_TAGS) | {5, 6}
            if has_event:
                drop |= set(EVENT_TAGS)
            if take_repeat:
                drop |= set(REPEAT_TAGS)
            f = [(t, b) for t, b in prev.fields if t not in drop] + [(5, u8(y_roles)), (6, NONE_ID)] + task_f
            if has_event:
                f += event_f
            if take_repeat:
                f += repeat_f
            self.write_item(yid, sorted(f, key=lambda p: p[0]))

        self.ensure_link(x.id, 0x02, [(1, yid), (2, x.id), (3, u8(LINK_ATTACHED))])
        links = self.live(LINK)
        for ln in links:
            lf, lt, ltype = ln.values(1)[0], ln.values(2)[0], ln.values(3)[0][0]
            moves = (ltype == LINK_SUBTASK and x.id in (lf, lt)) or \
                (ltype == LINK_OCCURRENCE and lt == x.id and has_event)
            if moves:
                f = [(t, yid if t in (1, 2) and b == x.id else b) for t, b in ln.fields]
                self.append(Rec(LINK, ln.id, self.origin, self.next(), f))
        for ln in links:
            ltype, lt = ln.values(3)[0][0], ln.values(2)[0]
            if ltype not in (LINK_TAG, LINK_IN_PROJECT) or ln.values(1)[0] != x.id:
                continue
            # At most one per pair: a task that already has it gets no copy.
            if any(o.values(1)[0] == yid and o.values(2)[0] == lt and o.values(3)[0][0] == ltype
                   for o in self.live(LINK)):
                continue
            self.ensure_link(ln.id, 0x01, [(t, yid if t == 1 else b) for t, b in ln.fields])

        x_roles = roles & ~(ROLE_TASK | ROLE_EVENT)
        f = [(t, b) for t, b in x.fields
             if t not in TASK_TAGS and t not in EVENT_TAGS and t not in REPEAT_TAGS and t != 5]
        if not in_notebook(x_roles):  # a note and project: in no notebook after the split
            f = [(t, b) for t, b in f if t != 6] + [(6, NONE_ID)]
        self.write_item(x.id, sorted(f + [(5, u8(x_roles))], key=lambda p: p[0]))


def tidied(entries, wall_ms=TIDY_TIME):
    s = TidyStore(entries, wall_ms)
    s.tidy()
    again = TidyStore(s.log, wall_ms)
    again.tidy()
    assert not again.written, "a second run writes nothing"
    return s


def tasks_view(store, before):
    """What the store holds after the tidy: every live item and link,
    fields as hex (stamps left out)."""
    items = [{"id": r.id.hex(), "roles": r.roles(), "fields": [[t, b.hex()] for t, b in r.fields]}
             for r in store.live(ITEM)]
    links = [{"id": r.id.hex(), "from": r.values(1)[0].hex(), "to": r.values(2)[0].hex(),
              "type": r.values(3)[0][0], "fields": [[t, b.hex()] for t, b in r.fields if t not in (1, 2)]}
             for r in store.live(LINK)]
    # Stamps that changed on items that were there before.
    restamped = {}
    old = TidyStore(before, store.wall_ms)
    for r in store.live(ITEM):
        p = old.current(r.id)
        if p is None or p.marker or p.version == r.version:
            continue
        eb, ef, _ = effective(p)
        nb, nf, _ = effective(r)
        tags = sorted(t for t in set(ef) | set(nf) | {t for t, _ in p.fields} | {t for t, _ in r.fields}
                      if stamp_of((eb, ef, None), t) != stamp_of((nb, nf, None), t))
        restamped[r.id.hex()] = tags
    return items, links, restamped


def notebooks_view(store):
    """Design D1 read: the items in each notebook, that notebook only;
    trashed items don't count."""
    out = {}
    for nb in store.live(NOTEBOOK):
        out[nb.id.hex()] = []
    for r in store.live(ITEM):
        if in_notebook(r.roles()) and not r.values(8) and r.values(6) and r.values(6)[-1].hex() in out:
            out[r.values(6)[-1].hex()].append(r.id.hex())
    return {k: sorted(v) for k, v in sorted(out.items())}


def tidy_case(about, store, cuts=False):
    s = tidied(store)
    items, links, restamped = tasks_view(s, store)
    before = TidyStore(store, TIDY_TIME)
    if cuts:
        # A power cut after each write: the next run finishes the same store.
        for k in range(1, len(s.written)):
            c = tidied(store + s.written[:k])
            ci, cl, _ = tasks_view(c, store)
            assert (ci, cl) == (items, links), f"cut after write {k}"
    return {
        "about": about,
        "copyId": DEV.hex(),
        "wallClock": TIDY_TIME,
        "store": entries_json(store),
        "before": {
            "mixed": sorted(r.id.hex() for r in before.live(ITEM) if task_mixed(r.roles())),
            "inNotebook": notebooks_view(before),
        },
        "expect": {
            "writes": len(s.written),
            "items": items,
            "links": links,
            "inNotebook": notebooks_view(s),
            "restamped": dict(sorted(restamped.items())),
        },
        "referenceWrites": entries_json(s.written),
        "cutAfterEachWrite": cuts,
    }


def tasks_base():
    inbox, home = rid("notebook inbox"), rid("notebook home")
    return inbox, home, [
        Rec(NOTEBOOK, inbox, DEV, v(1), [(1, text("01 INBOX"))]),
        Rec(NOTEBOOK, home, DEV, v(2), [(1, text("02 LIFE"))]),
        Rec(SETTINGS, settings_id(1), DEV, v(3), [(1, inbox)], Stamps(v(3))),
        Rec(TAG, rid("tag home"), DEV, v(4), [(1, text("Home"))]),
    ]


def tidy_store_case():
    inbox, home, recs = tasks_base()
    joplin = [(32, u8(5)), (35, text("joplin:0f1e2d3c4b5a69788796a5b4c3d2e1f0")),
              (36, bytes.fromhex("8877665544332211"))]
    recs += [
        project("bathroom", HUB, v(5), "Bathroom renovation", notebook_id=inbox),
        titem("fencing", DEV, v(10), "Fencing ideas", ROLE_NOTE | ROLE_TASK, home,
                   [(256, i64(1000)), (512, date(20270102)), (513, u8(2))] + joplin,
                   body="Featheredge, 1.8 m. Ask about gravel boards."),
        titem("ring yard", DEV, v(11), "Ring the timber yard", ROLE_TASK, home, [(512, date(20261231))]),
        file_item("quote", HUB, v(12)),
        titem("plumber", DEV, v(13), "Dave the plumber", ROLE_TASK | ROLE_CONTACT, inbox,
                   [(512, date(20270105)), (1024, text("Dave"))]),
        titem("old idea", DEV, v(14), "Old idea", ROLE_NOTE | ROLE_TASK, home,
                   [(8, ts(T0 - 3 * 86400000)), (512, date(20261201))], body="Not needed now."),
        titem("diary", DEV, v(15), "Diary", ROLE_NOTE | ROLE_TASK, home,
                   [(7, u8(1)), (513, u8(3))], body="Private."),
        titem("training", DEV, v(16), "Training", ROLE_NOTE | ROLE_TASK | ROLE_EVENT, home,
                   [(9, text("FREQ=WEEKLY;BYDAY=MO")), (10, date(20270111)), (517, date(20261228)),
                    (769, date(20261228)), (770, struct.pack("<H", 18 * 60)), (772, struct.pack("<H", 19 * 60)),
                    (774, text("Leisure centre"))], body="Bring the knee strap."),
        titem("training moved", DEV, v(17), "Training", ROLE_EVENT, home,
                   [(769, date(20270106)), (770, struct.pack("<H", 18 * 60)), (772, struct.pack("<H", 19 * 60))]),
        titem("fix fence", DEV, v(18), "Fix fence", ROLE_TASK | ROLE_EVENT, home,
                   [(512, date(20270102)), (769, date(20270102)), (770, struct.pack("<H", 10 * 60))]),
        titem("pay tax", HUB, v(19), "Pay council tax", ROLE_TASK, inbox, [(512, date(20270201))]),
        titem("done task", DEV, v(20), "Post the cards", ROLE_TASK, NONE_ID, [(514, u8(1))]),
        titem("shopping", DEV, v(21), "Shopping list", ROLE_NOTE, inbox, body="Milk"),
        titem("dentist", DEV, v(22), "Dentist", ROLE_EVENT, home, [(769, date(20270108))]),
        titem("newer roles", HUB, v(23), "Written by newer firmware", ROLE_UNKNOWN, home, [(1792, b"\x01")]),
        titem("no roles", HUB, v(24), "No roles", 0, home),
        titem("odd mix", HUB, v(25), "Shed plan", ROLE_NOTE | ROLE_TASK | ROLE_PROJECT, home,
              [(512, date(20270120))], body="Written by another copy."),
        link("fencing tag", DEV, v(30), "fencing", "tag home", LINK_TAG),
        link("ring yard sub", DEV, v(31), "ring yard", "fencing", LINK_SUBTASK, [(4, i64(1))]),
        link("fencing in bathroom", HUB, v(32), "fencing", "bathroom", LINK_IN_PROJECT),
        link("quote of fencing", HUB, v(33), "quote", "fencing", LINK_ATTACHMENT_OF),
        link("training moved occ", DEV, v(34), "training moved", "training", LINK_OCCURRENCE,
             [(5, date(20270104))]),
        link("shopping on plumber", DEV, v(35), "plumber", "shopping", LINK_ATTACHED),
        link("plumber tag", DEV, v(36), "plumber", "tag home", LINK_TAG),
    ]
    return tidy_case(
        "The tidy (tasks-without-notebooks design D4) on one store. Split: a note and task with a "
        "subtask, a category, a project, a file and Joplin source fields (fencing); a task and contact with an "
        "attached note (plumber); a trashed note and task (old idea); a private one (diary); a note, task and "
        "project, whose note ends in no notebook (odd mix); a repeating note, "
        "task and event with a changed occurrence (training: the event, repeat, excluded date and occurrence "
        "link go to the task, and the note is a plain note). Tag 6 cleared, nothing else stamped and the "
        "changed time kept: a task and event (fix fence), tasks (ring yard, pay tax) and a project whose tag 6 "
        "names the default notebook (bathroom). Left alone: a task already in no notebook (done task), a note, "
        "an event, the file, an item with only an unknown role and one with no roles, both with a notebook. "
        "The generator checks a power cut after each write, then a re-run, gives the same store.",
        recs, cuts=True)


def remix_case():
    inbox, home, recs = tasks_base()
    recs += [titem("fencing", DEV, v(10), "Fencing ideas", ROLE_NOTE | ROLE_TASK, home,
                        [(512, date(20270102))], body="Featheredge."),
             link("fencing tag", DEV, v(11), "fencing", "tag home", LINK_TAG)]
    first = TidyStore(recs, T0 + 600 * 1000)
    first.tidy()
    # Old firmware: the note given the task role again, due Friday; the
    # task saved, with the default notebook written back.
    old = TidyStore(first.log, T0 + 1200 * 1000)
    x = old.current(rid("fencing"))
    old.write_item(x.id, sorted([(t, b) for t, b in x.fields if t != 5] +
                                [(5, u8(ROLE_NOTE | ROLE_TASK)), (512, date(20270101))], key=lambda p: p[0]))
    y = old.current(flip(rid("fencing"), 1))
    old.write_item(y.id, [(t, inbox if t == 6 else b) for t, b in y.fields])
    return tidy_case(
        "\"Fencing ideas\" was split (due Saturday 2 January); then firmware older than tasks-without-notebooks "
        "gave the note the task role again with due date Friday 1 January, and wrote the default notebook into "
        "the task. The tidy puts the new due date on the existing task (no second task), clears its tag 6, and "
        "the note ends a plain note.",
        old.log, cuts=True)


def reuse_case():
    inbox, home, recs = tasks_base()
    plan = rid("garden plan")
    task = titem("garden task", DEV, v(9), "Garden plan", ROLE_TASK, NONE_ID,
                 [(9, text("FREQ=MONTHLY")), (10, date(20270201)), (512, date(20270104))])
    task.id = flip(plan, 0x01)
    recs += [titem("garden plan", DEV, v(10), "Garden plan", ROLE_NOTE | ROLE_TASK, home,
                   [(9, text("FREQ=WEEKLY"))], body="Beds by the fence."), task]
    return tidy_case(
        "A note and task with a repeat rule but no due date or event, whose first worked-out task ID (XOR 0x01) "
        "holds a task with its own repeat and due date. The task is reused: X's task fields replace its own, so "
        "it loses its due date, and it keeps its own repeat (tags 9 and 10), as X's repeat has no start on it. "
        "The note ends a plain note.",
        recs, cuts=True)


def marker_case():
    inbox, home, recs = tasks_base()
    shed = rid("paint shed")
    other = titem("other note", HUB, v(8), "Colours", ROLE_NOTE, home, body="Sage or slate.")
    other.id = flip(shed, 0x03)
    recs += [titem("paint shed", DEV, v(10), "Paint shed", ROLE_NOTE | ROLE_TASK, home,
                   [(512, date(20270109))], body="Green."),
             marker(ITEM, flip(shed, 0x01), HUB, v(9)), other]
    expect_y = flip(shed, 0x05)
    case = tidy_case(
        "A note and task whose first worked-out task ID (first byte XOR 0x01) holds a deletion marker and "
        "whose next (XOR 0x03) holds a note: both are taken, so the task is written at XOR 0x05. The attached "
        "link keeps its worked-out ID (XOR 0x02). The generator checks a power cut after each write, then a "
        "re-run, gives the same store.",
        recs, cuts=True)
    assert any(e["id"] == expect_y.hex() for e in case["expect"]["items"])
    return case


def rules_cases():
    """Design D1 and D2 for every role mix of the six known bits, and the
    unknown bit 64 alone and with a note."""
    out = []
    for roles in list(range(64)) + [ROLE_UNKNOWN, ROLE_UNKNOWN | ROLE_NOTE]:
        out.append({"roles": roles, "inNotebook": in_notebook(roles), "refused": task_mixed(roles)})
    return {"about": "tasks-without-notebooks design D1 and D2: for each roles value (item tag 5), whether "
                     "the item is in a notebook, and whether a save is refused (task with note or contact).",
            "cases": out}


def card_log():
    """CrossPDA/records-1.log for --card: 2,000 tasks in ten notebooks and 20 note
    and task items, for the emulator and the owner's timing (task 3.5)."""
    nbs = [rid(f"card notebook {n}") for n in range(10)]
    recs = [Rec(1, bytes(16), DEV, v(0), [(1, struct.pack("<H", 1)), (2, struct.pack("<I", 1))])]
    recs += [Rec(NOTEBOOK, nb, DEV, v(1, n), [(1, text(f"{n + 1:02d} Notebook"))]) for n, nb in enumerate(nbs)]
    recs.append(Rec(SETTINGS, settings_id(1), DEV, v(2), [(1, nbs[0])], Stamps(v(2))))
    for n in range(2000):
        f = [(1, text(f"Task {n + 1:04d}")), (3, ts(T0 - 86400000)), (4, ts(T0 - 7200000)), (5, u8(ROLE_TASK)),
             (6, nbs[n % 10])]
        if n % 3 == 0:
            f.append((512, date(20270101 + n % 28)))
        if n % 7 == 0 and n % 5 != 0:
            f.append((513, u8(1 + n % 5)))
        if n % 11 == 0:
            f.append((514, u8(1)))
        ver = v(10 + n)
        recs.append(Rec(ITEM, rid(f"card task {n}"), DEV, ver, f, Stamps(ver)))
    for n in range(20):
        ver = v(3000 + n)
        recs.append(Rec(ITEM, rid(f"card mixed {n}"), DEV, ver,
                        [(1, text(f"Note and task {n + 1:02d}")), (2, text(f"Notes for job {n + 1}.")),
                         (3, ts(T0 - 86400000)), (4, ts(T0 - 7200000)), (5, u8(ROLE_NOTE | ROLE_TASK)),
                         (6, nbs[n % 10]), (256, i64(0)), (512, date(20270110 + n))], Stamps(ver)))
    s = TidyStore(recs[1:], TIDY_TIME)
    s.tidy()
    return b"".join(r.encode() for r in recs), len(s.written)


def write_tasks():
    dump(TASKS / "rules.json", rules_cases())
    dump(TASKS / "tidy" / "store.json", tidy_store_case())
    dump(TASKS / "tidy" / "remix.json", remix_case())
    dump(TASKS / "tidy" / "marker.json", marker_case())
    dump(TASKS / "tidy" / "reuse.json", reuse_case())


def write_card(folder):
    """--card DIR: writes DIR/CrossPDA/records-1.log (not committed)."""
    log, writes = card_log()
    (folder / "CrossPDA").mkdir(parents=True, exist_ok=True)
    (folder / "CrossPDA" / "records-1.log").write_bytes(log)
    print(f"{folder / 'CrossPDA' / 'records-1.log'}: {len(log)} bytes; the tidy writes {writes} entries")


# ---------------------------------------------------------------- write

def dump(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--card":
        write_card(pathlib.Path(sys.argv[2]))
        return
    for name, case in merge_cases().items():
        dump(OUT / "merge" / f"{name}.json", case)
    for name, case in export_cases().items():
        dump(OUT / "export" / f"{name}.json", case)
    dump(OUT / "clock" / "cases.json", clock_cases())
    dump(OUT / "idlist" / "cases.json", idlist_cases())
    write_projects()
    write_tasks()


if __name__ == "__main__":
    main()
