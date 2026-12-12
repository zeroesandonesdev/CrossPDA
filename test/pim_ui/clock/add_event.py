#!/usr/bin/env python3
"""Adds an event with alarms to a store on the card, for checking event alarm
notices in the emulator: the reader has no screen for setting alarms (they
arrive with synced or imported events).

The event is appended as a new item (docs/pim-record-format.md "0x10 Item")
to the newest records-<N>.log, in the default notebook. Run it only while
the emulator (or reader) is off, and back the log up first.

Example, from the repository root: an event at 13:10 today with a 5-minute
alarm, so the notice shows at 13:05 on any organiser screen:
  python3 test/pim_ui/clock/add_event.py --sd <sdcard> --title "Dentist" \\
      --time 13:10 --alarm 5
"""
import argparse
import datetime
import glob
import os
import re
import struct
import time
import zlib

MAGIC = b"\xD7\x3A"
ITEM = 0x10
HEADER = 0x01


def read_entries(data):
    at = 0
    while at + 44 <= len(data):
        if data[at:at + 2] != MAGIC:
            at += 1
            continue
        length = struct.unpack_from("<I", data, at + 2)[0]
        end = at + length
        if length < 44 or end > len(data) or zlib.crc32(data[at:end - 4]) != struct.unpack_from("<I", data, end - 4)[0]:
            at += 1
            continue
        yield {"type": data[at + 6], "origin": data[at + 24:at + 32],
               "version": struct.unpack_from("<Q", data, at + 32)[0]}
        at = end


def entry(kind, ident, origin, version, fields):
    body = bytearray()
    for tag, value in fields:
        body += struct.pack("<HI", tag, len(value)) + value
    head = MAGIC + struct.pack("<IBB", 40 + len(body) + 4, kind, 0) + ident + origin + struct.pack("<Q", version)
    raw = head + bytes(body)
    return raw + struct.pack("<I", zlib.crc32(raw))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--sd", required=True, help="the card's root folder")
    parser.add_argument("--title", required=True)
    parser.add_argument("--date", help="YYYY-MM-DD (default today, local)")
    parser.add_argument("--time", help="HH:MM local start; leave out for an all-day event")
    parser.add_argument("--alarm", type=int, action="append", required=True, help="minutes before; repeatable")
    parser.add_argument("--zone", default="", help="IANA time zone, e.g. America/New_York (default floating)")
    args = parser.parse_args()

    day = datetime.date.fromisoformat(args.date) if args.date else datetime.date.today()
    folder = os.path.join(args.sd, "CrossPDA")
    logs = [(int(m.group(1)), p) for p in glob.glob(os.path.join(folder, "records-*.log"))
            if (m := re.search(r"records-(\d+)\.log$", p))]
    if not logs:
        raise SystemExit(f"no records-<N>.log in {folder}: open the organiser once first")
    path = max(logs)[1]
    with open(path, "rb") as f:
        entries = list(read_entries(f.read()))
    if not entries or entries[0]["type"] != HEADER:
        raise SystemExit(f"{path} does not start with a log header")
    origin = entries[0]["origin"]
    version = max(max(e["version"] for e in entries) + 1, int(time.time() * 1000) << 16)
    now_ms = int(time.time() * 1000)
    date = struct.pack("<I", day.year * 10000 + day.month * 100 + day.day)
    fields = [(1, args.title.encode()), (3, struct.pack("<q", now_ms)), (4, struct.pack("<q", now_ms)),
              (5, bytes([4])), (6, bytes(16))]
    if args.time:
        hour, minute = (int(x) for x in args.time.split(":"))
        start = hour * 60 + minute
        if not 0 <= start < 1440:
            raise SystemExit("--time is HH:MM, 00:00 to 23:59")
        fields += [(769, date), (770, struct.pack("<H", start)), (772, struct.pack("<H", min(start + 30, 1439)))]
    else:
        fields += [(768, bytes([1])), (769, date)]
    if args.zone:
        fields.append((773, args.zone.encode()))
    fields += [(775, struct.pack("<I", a)) for a in args.alarm]
    with open(path, "ab") as f:
        f.write(entry(ITEM, os.urandom(16), origin, version, fields))
    print(f"added {args.title} on {day} {args.time or 'all day'}, alarms {args.alarm}, in {path}")


if __name__ == "__main__":
    main()
