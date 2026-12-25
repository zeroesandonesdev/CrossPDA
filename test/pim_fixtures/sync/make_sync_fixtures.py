#!/usr/bin/env python3
"""Writes the shared sync fixtures: export/, merge/, clock/ and idlist/.

This is a reference written from docs/pim-record-format.md ("Field stamps")
and docs/pim-sync-protocol.md, separately from the C++ store and the Kotlin
hub (hub-sync design D14). Records are complete log entries in hex, exactly as
the C++ codec reads them. Run it after changing a case:

    python3 -I test/pim_fixtures/sync/make_sync_fixtures.py

The output is deterministic: running it twice gives the same files.
"""
import hashlib
import json
import pathlib
import struct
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
ROLE_RANGES = {ROLE_NOTE: (256, 511), ROLE_TASK: (512, 767), ROLE_EVENT: (768, 1023),
               ROLE_CONTACT: (1024, 1279)}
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
            if self.type in (ITEM, NOTEBOOK, TAG) and t in (1, 2) or (self.type == ITEM and t == 33):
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
                # Orphan sweep: a link to an item the hub has deleted is deleted.
                self.write(labelled(e, HUB, self.new_version(), SWEPT_FOR, self.deleted_endpoint(e)))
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
            self.write(labelled(cur, HUB, self.new_version(), SWEPT_FOR, self.deleted_endpoint(cur)))
        elif cur.type == ITEM and self.bring_back(rid_):
            self.restored += 1

    def deleted_endpoint(self, link):
        for end in (link.values(1)[0], link.values(2)[0]):
            cur = self.current(end)
            if cur is not None and cur.marker and cur.type == ITEM:
                return end
        return None

    def endpoint_deleted(self, link):
        return self.deleted_endpoint(link) is not None

    def after_write(self, e):
        # A deleted item takes the hub's remaining links with it (orphan sweep).
        if e.type == ITEM and e.marker:
            for link in self.links_touching(e.id):
                self.write(labelled(link, HUB, self.new_version(), SWEPT_FOR, e.id))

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
    f += [(3, ts(T0 - 86400000)), (5, u8(roles)), (6, rid("notebook " + notebook))]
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


def merge_case(about, hub, incoming, replay=False):
    """One batch of incoming entries; with replay, the same batch is sent a
    second time (an unacked batch resent)."""
    batches = [incoming, incoming] if replay else [incoming]
    hb = Hub(hub, MERGE_TIME, LOCAL_DATE)
    for batch in batches:
        hb.receive_batch(batch)
    expect = {"abort": hb.abort} if hb.abort else {
        "written": entries_json(hb.written), "conflicts": hb.conflicts, "restored": hb.restored}
    return {"about": about, "hubCopyId": HUB.hex(), "hubWallClock": MERGE_TIME, "localDate": LOCAL_DATE,
            "hub": entries_json(hub), "batches": [entries_json(b) for b in batches], "expect": expect}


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


# ---------------------------------------------------------------- write

def dump(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")


def main():
    for name, case in merge_cases().items():
        dump(OUT / "merge" / f"{name}.json", case)
    for name, case in export_cases().items():
        dump(OUT / "export" / f"{name}.json", case)
    dump(OUT / "clock" / "cases.json", clock_cases())
    dump(OUT / "idlist" / "cases.json", idlist_cases())


if __name__ == "__main__":
    main()
