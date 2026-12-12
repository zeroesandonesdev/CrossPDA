#!/usr/bin/env python3
"""Test data for the weather screens, without the network.

`cache` writes a forecast cache file (w_<lat>_<lon>.bin, the format in
docs/pim-record-format.md "Weather cache") into a folder: the emulator's
/CrossPDA/cache/weather. The forecast is made up, from local midnight of
--date for --days days, so the pim-weather scenarios can be checked:
  - rain from 15:00 until 19:00 on the first day,
  - fog at 08:00 every day (visibility 200 m, cloud cover 100%),
  - an 80% shower from 13:00 to 14:00 on any Saturday,
  - fetched --age hours before now (default 5: "5 h").

`place` saves a weather place in a store on the card (area 5 of the
settings, docs/pim-record-format.md "0x14 Settings") by appending a new
version of that record to the newest records-<N>.log. The source is set to
this device; other weather settings are kept, and a position already saved
is renamed. Run it only while the emulator (or reader) is off.

Examples, from the repository root:
  python3 test/pim_ui/weather/make_cache.py cache --lat 52.78 --lon -1.21 \\
      --out <sdcard>/CrossPDA/cache/weather
  python3 test/pim_ui/weather/make_cache.py place --sd <sdcard> --name Club \\
      --lat 52.78 --lon -1.21 --default
"""
import argparse
import calendar
import datetime
import glob
import os
import re
import struct
import time
import zlib

NO16 = 0xFFFF


def hundredths(degrees):
    # As roundCoordinate(): half away from zero.
    value = abs(degrees) * 100 + 0.5
    return int(value) if degrees >= 0 else -int(value)


def utf8_cut(text, limit):
    """`text` as UTF-8, cut to at most `limit` bytes without splitting a character."""
    data = text.encode("utf-8")
    if len(data) <= limit:
        return data
    cut = limit
    while cut > 0 and (data[cut] & 0xC0) == 0x80:  # a continuation byte: back to the character's start
        cut -= 1
    return data[:cut]


def check_position(lat, lon):
    if not -90 <= lat <= 90 or not -180 <= lon <= 180:
        raise SystemExit(f"position out of range: {lat}, {lon} (latitude -90 to 90, longitude -180 to 180)")


def u16(value):
    return value & 0xFFFF


def hour_values(local_day, weekday, h):
    """One reading. Rain and its chance describe the hour before it."""
    wet = (local_day == 0 and 16 <= h <= 19) or (weekday == 5 and h == 14)
    temp = round(4.0 + 6 * (1 - abs(h - 14) / 14), 1)
    fog = h == 8
    return {
        "temp": temp, "feels": round(temp - 2.5, 1), "dew": 2.1,
        "rain": 1.2 if wet else 0.0, "wind": 14.4, "gusts": 31.7, "dir": 250, "pressure": 1012.3,
        "visibility": 200.0 if fog else 24140.0,
        "code": 63 if wet else (45 if fog else 2), "is_day": 1 if 8 <= h < 16 else 0,
        "chance": 80 if wet else 10, "humidity": 87, "cloud": 100 if fog else 60, "uv": 0.8,
    }


def encode(fetched_ms, lat, lon, offset, first_hour, hours, days):
    out = bytearray(b"PWF\x01")
    out += struct.pack("<qiiiqHH", fetched_ms, lat, lon, offset, first_hour, len(hours), len(days))
    for v in hours:
        out += struct.pack("<9H6B",
                           u16(round(v["temp"] * 10)), u16(round(v["feels"] * 10)), u16(round(v["dew"] * 10)),
                           round(v["rain"] * 10), round(v["wind"] * 10), round(v["gusts"] * 10), v["dir"],
                           round(v["pressure"] * 10), round(v["visibility"] / 10),
                           v["code"], v["is_day"], v["chance"], v["humidity"], v["cloud"], round(v["uv"] * 10))
    for d in days:
        out += struct.pack("<IqqHHHHHH3B", d["date"], d["sunrise"], d["sunset"], u16(d["high"]), u16(d["low"]),
                           d["rain"], d["wind"], d["gusts"], d["dir"], d["code"], d["chance"], d["uv"])
    return bytes(out)


def make_cache(args):
    check_position(args.lat, args.lon)
    lat, lon = hundredths(args.lat), hundredths(args.lon)
    offset = round(args.utc_offset * 3600)
    start = datetime.date.fromisoformat(args.date) if args.date else datetime.date.today()
    midnight = calendar.timegm(start.timetuple()) - offset  # local midnight, in UTC seconds
    hours, days = [], []
    for d in range(args.days):
        date = start + datetime.timedelta(days=d)
        readings = [hour_values(d, date.weekday(), h) for h in range(24)]
        hours += readings
        day_start = midnight + d * 86400
        days.append({
            "date": date.year * 10000 + date.month * 100 + date.day,
            "sunrise": day_start + 7 * 3600 + 59 * 60, "sunset": day_start + 15 * 3600 + 52 * 60,
            "high": round(max(r["temp"] for r in readings) * 10), "low": round(min(r["temp"] for r in readings) * 10),
            "rain": round(sum(r["rain"] for r in readings) * 10), "wind": 144, "gusts": 317, "dir": 250,
            "code": 63 if any(r["code"] == 63 for r in readings) else 2,
            "chance": max(r["chance"] for r in readings), "uv": 8,
        })
    fetched_ms = int((time.time() - args.age * 3600) * 1000)
    data = encode(fetched_ms, lat, lon, offset, midnight, hours, days)
    os.makedirs(args.out, exist_ok=True)
    path = os.path.join(args.out, f"w_{lat}_{lon}.bin")
    with open(path, "wb") as f:
        f.write(data)
    print(f"wrote {path}: {len(hours)} hours, {len(days)} days from {start}, {args.age} h old")


# --- The store: entries are magic, length, type, flags, ID, origin, version, fields, CRC32.
MAGIC = b"\xD7\x3A"
SETTINGS = 0x14
WEATHER_ID = bytes(15) + b"\x05"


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
        kind, flags = data[at + 6], data[at + 7]
        ident, origin = data[at + 8:at + 24], data[at + 24:at + 32]
        version = struct.unpack_from("<Q", data, at + 32)[0]
        fields, f = [], at + 40
        while f + 6 <= end - 4:
            tag, size = struct.unpack_from("<HI", data, f)
            fields.append((tag, data[f + 6:f + 6 + size]))
            f += 6 + size
        yield {"type": kind, "flags": flags, "id": ident, "origin": origin, "version": version, "fields": fields}
        at = end


def entry(origin, version, fields):
    body = bytearray()
    for tag, value in fields:
        body += struct.pack("<HI", tag, len(value)) + value
    length = 40 + len(body) + 4
    head = MAGIC + struct.pack("<IBB", length, SETTINGS, 0) + WEATHER_ID + origin + struct.pack("<Q", version)
    raw = head + bytes(body)
    return raw + struct.pack("<I", zlib.crc32(raw))


def save_place(args):
    check_position(args.lat, args.lon)
    name = utf8_cut(args.name.strip(), 40)
    if not name:
        raise SystemExit("the place needs a name")
    folder = os.path.join(args.sd, "CrossPDA")
    logs = [(int(m.group(1)), p) for p in glob.glob(os.path.join(folder, "records-*.log"))
            if (m := re.search(r"records-(\d+)\.log$", p))]
    if not logs:
        raise SystemExit(f"no records-<N>.log in {folder}: open the organiser once first")
    path = max(logs)[1]
    with open(path, "rb") as f:
        data = f.read()
    entries = list(read_entries(data))
    if not entries or entries[0]["type"] != 0x01:
        raise SystemExit(f"{path} does not start with a log header")
    origin = entries[0]["origin"]
    newest = max(e["version"] for e in entries)
    current = None
    for e in entries:
        if e["type"] == SETTINGS and e["id"] == WEATHER_ID and (current is None or e["version"] >= current["version"]):
            current = e
    fields = [] if current is None or current["flags"] & 1 else list(current["fields"])
    lat, lon = hundredths(args.lat), hundredths(args.lon)
    # A position already saved is renamed in its place; a new one goes last.
    saved = struct.pack("<hh", lat, lon) + name
    places = [v for t, v in fields if t == 3]
    at = next((i for i, v in enumerate(places) if struct.unpack_from("<hh", v) == (lat, lon)), None)
    if at is not None:
        places[at] = saved
    elif len(places) < 10:
        places.append(saved)
        at = len(places) - 1
    else:
        raise SystemExit("10 places are saved already")
    kept = [(t, v) for t, v in fields if t not in (1, 3, 4)]
    out = [(1, bytes([1]))]  # source: this device
    out += [(3, p) for p in places]
    if args.default:
        out.append((4, bytes([at])))
    else:
        out += [(t, v) for t, v in fields if t == 4]
    out = sorted(out + kept, key=lambda f: f[0])  # ascending tags; repeated ones keep their order
    version = max(newest + 1, int(time.time() * 1000) << 16)
    with open(path, "ab") as f:
        f.write(entry(origin, version, out))
    print(f"saved {args.name} ({lat}, {lon}) in {path}; {len(places)} place(s)")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    cache = sub.add_parser("cache", help="write a forecast cache file")
    cache.add_argument("--lat", type=float, required=True)
    cache.add_argument("--lon", type=float, required=True)
    cache.add_argument("--out", required=True, help="the cache folder, e.g. <sdcard>/CrossPDA/cache/weather")
    cache.add_argument("--date", help="the first local day, YYYY-MM-DD (default today)")
    cache.add_argument("--days", type=int, default=7)
    cache.add_argument("--age", type=float, default=5, help="hours since the made-up fetch")
    cache.add_argument("--utc-offset", type=float, default=0, help="the place's offset from UTC, hours")
    cache.set_defaults(run=make_cache)
    place = sub.add_parser("place", help="save a weather place in the store on the card")
    place.add_argument("--sd", required=True, help="the card's root folder")
    place.add_argument("--name", required=True)
    place.add_argument("--lat", type=float, required=True)
    place.add_argument("--lon", type=float, required=True)
    place.add_argument("--default", action="store_true", help="make it the default place")
    place.set_defaults(run=save_place)
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()
