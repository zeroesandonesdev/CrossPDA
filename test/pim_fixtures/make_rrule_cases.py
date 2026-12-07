#!/usr/bin/env python3
"""Writes rrule/cases.json: RRULE cases with their expected occurrences.

The expected dates come from a day-by-day walk of the calendar using only the
standard library, written separately from the C++ engine (design D12). Run it
from anywhere after changing CASES; the C++ and Kotlin tests read the output.
"""
import datetime as dt
import json
import pathlib

WEEKDAYS = ["MO", "TU", "WE", "TH", "FR", "SA", "SU"]

# (name, rule, start, span days, excluded dates, from, to)
CASES = [
    ("daily", "FREQ=DAILY", 20270101, 0, [], 20270101, 20270110),
    ("daily every 3 days", "FREQ=DAILY;INTERVAL=3", 20270105, 0, [], 20270101, 20270131),
    ("daily until", "FREQ=DAILY;UNTIL=20270104", 20270101, 0, [], 20270101, 20270131),
    ("daily with excluded dates", "FREQ=DAILY", 20270101, 0, [20270103, 20270105], 20270101, 20270107),
    ("daily from long ago", "FREQ=DAILY;INTERVAL=7", 19700101, 0, [], 20991201, 20991231),
    ("weekly on the start's day", "FREQ=WEEKLY", 20270106, 0, [], 20270101, 20270228),
    ("weekly on weekdays", "FREQ=WEEKLY;BYDAY=MO,TU,WE,TH,FR", 20270104, 0, [], 20270101, 20270117),
    ("fortnightly, weeks start Monday", "FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,SU", 20270103, 0, [], 20270101, 20270215),
    ("weekly, start not a rule day", "FREQ=WEEKLY;BYDAY=TU,TH", 20270104, 0, [], 20270101, 20270117),
    ("every 99 weeks, all days", "FREQ=WEEKLY;INTERVAL=99;BYDAY=MO,TU,WE,TH,FR,SA,SU;UNTIL=20290731",
     20270104, 0, [], 20270101, 20291231),
    ("weekly across a year end", "FREQ=WEEKLY;INTERVAL=3;BYDAY=FR", 20261204, 0, [], 20261201, 20270301),
    ("monthly on the start's day", "FREQ=MONTHLY", 20270115, 0, [], 20270101, 20271231),
    ("monthly on the 31st skips short months", "FREQ=MONTHLY;BYMONTHDAY=31", 20270131, 0, [], 20270101,
     20271231),
    ("every 2 months on the 31st", "FREQ=MONTHLY;INTERVAL=2;BYMONTHDAY=31", 20270131, 0, [], 20270101,
     20281231),
    ("monthly on the 30th in February", "FREQ=MONTHLY;BYMONTHDAY=30", 20270130, 0, [], 20270101, 20270430),
    ("second Tuesday", "FREQ=MONTHLY;BYDAY=2TU", 20270112, 0, [], 20270101, 20271231),
    ("fourth Sunday every 3 months", "FREQ=MONTHLY;INTERVAL=3;BYDAY=4SU", 20270124, 0, [], 20270101, 20281231),
    ("first Monday until", "FREQ=MONTHLY;BYDAY=1MO;UNTIL=20270601", 20270104, 0, [], 20270101, 20271231),
    ("yearly", "FREQ=YEARLY", 20270315, 0, [], 20270101, 20311231),
    ("yearly on 29 February", "FREQ=YEARLY", 20280229, 0, [], 20280101, 20361231),
    ("every 4 years", "FREQ=YEARLY;INTERVAL=4", 20000101, 0, [], 20000101, 20301231),
    ("three-day event overlapping the range", "FREQ=WEEKLY;BYDAY=SA", 20270102, 2, [], 20270111, 20270120),
    ("multi-day event with an excluded date", "FREQ=WEEKLY;BYDAY=SA", 20270102, 2, [20270109], 20270104,
     20270120),
    ("monthly multi-day near a month end", "FREQ=MONTHLY;BYMONTHDAY=30", 20270130, 3, [], 20270201, 20270205),
    ("range before the start", "FREQ=DAILY", 20270201, 0, [], 20270101, 20270131),
    ("range after the end", "FREQ=DAILY;UNTIL=20270110", 20270101, 0, [], 20270201, 20270228),
]

# Rules the store must refuse, with the reason (docs/pim-record-format.md).
INVALID = [
    ("", "empty"),
    ("FREQ=HOURLY", "unsupported frequency"),
    ("FREQ=DAILY;COUNT=5", "COUNT is not in the subset"),
    ("FREQ=DAILY;", "empty last part"),
    ("freq=daily", "names are upper case"),
    ("INTERVAL=2", "no FREQ"),
    ("FREQ=DAILY;FREQ=WEEKLY", "repeated part"),
    ("FREQ=DAILY;INTERVAL=0", "interval below 1"),
    ("FREQ=DAILY;INTERVAL=100", "interval above 99"),
    ("FREQ=DAILY;BYDAY=MO", "BYDAY needs WEEKLY or MONTHLY"),
    ("FREQ=YEARLY;BYMONTHDAY=1", "BYMONTHDAY needs MONTHLY"),
    ("FREQ=WEEKLY;BYDAY=1MO", "no ordinals in a weekly rule"),
    ("FREQ=MONTHLY;BYDAY=MO", "monthly BYDAY needs an ordinal"),
    ("FREQ=MONTHLY;BYDAY=5MO", "ordinal above 4"),
    ("FREQ=MONTHLY;BYDAY=-1MO", "negative ordinal"),
    ("FREQ=MONTHLY;BYDAY=1MO,3MO", "more than one ordinal day"),
    ("FREQ=MONTHLY;BYDAY=2TU;BYMONTHDAY=9", "both BYDAY and BYMONTHDAY"),
    ("FREQ=MONTHLY;BYMONTHDAY=32", "day above 31"),
    ("FREQ=MONTHLY;BYMONTHDAY=-1", "negative day"),
    ("FREQ=DAILY;UNTIL=20270230", "not a real date"),
    ("FREQ=DAILY;UNTIL=20270101T000000Z", "UNTIL with a time"),
    ("FREQ=WEEKLY;BYSETPOS=1", "unsupported part"),
]


def to_date(n):
    return dt.date(n // 10000, n // 100 % 100, n % 100)


def to_int(d):
    return d.year * 10000 + d.month * 100 + d.day


def parse(rule):
    parts = dict(p.split("=", 1) for p in rule.split(";"))
    return {
        "freq": parts["FREQ"],
        "interval": int(parts.get("INTERVAL", "1")),
        "byday": parts.get("BYDAY"),
        "monthday": int(parts["BYMONTHDAY"]) if "BYMONTHDAY" in parts else None,
        "until": to_date(int(parts["UNTIL"])) if "UNTIL" in parts else None,
    }


def matches(r, start, d):
    """True if the rule gives date d, by RFC 5545 with weeks starting Monday."""
    if d < start or (r["until"] and d > r["until"]):
        return False
    n = r["interval"]
    if r["freq"] == "DAILY":
        return (d - start).days % n == 0
    if r["freq"] == "WEEKLY":
        week = ((d - dt.timedelta(d.weekday())) - (start - dt.timedelta(start.weekday()))).days // 7
        days = r["byday"].split(",") if r["byday"] else [WEEKDAYS[start.weekday()]]
        return week % n == 0 and WEEKDAYS[d.weekday()] in days
    if r["freq"] == "MONTHLY":
        if ((d.year - start.year) * 12 + d.month - start.month) % n:
            return False
        if r["byday"]:
            ordinal, day = int(r["byday"][0]), r["byday"][1:]
            return WEEKDAYS[d.weekday()] == day and (d.day - 1) // 7 + 1 == ordinal
        return d.day == (r["monthday"] or start.day)
    # YEARLY: the start's month and day; a missing 29 February is skipped.
    return (d.year - start.year) % n == 0 and (d.month, d.day) == (start.month, start.day)


def occurrences(rule, start, span, excluded, lo, hi):
    r, start = parse(rule), to_date(start)
    first, last = to_date(lo) - dt.timedelta(span), to_date(hi)
    d, out = max(start, first), []
    while d <= last:
        if matches(r, start, d) and to_int(d) not in excluded:
            out.append(to_int(d))
        d += dt.timedelta(1)
    return out


def main():
    cases = [
        {"name": name, "rule": rule, "start": start, "spanDays": span, "excluded": excluded, "from": lo, "to": hi,
         "occurrences": occurrences(rule, start, span, excluded, lo, hi)}
        for name, rule, start, span, excluded, lo, hi in CASES
    ]
    doc = {
        "about": "RRULE subset cases (docs/pim-record-format.md). Each case lists the start dates of occurrences "
                 "whose days [date, date + spanDays] overlap [from, to]. Made by make_rrule_cases.py.",
        "cases": cases,
        "invalid": [{"rule": rule, "why": why} for rule, why in INVALID],
    }
    out = pathlib.Path(__file__).resolve().parent / "rrule" / "cases.json"
    out.write_text(json.dumps(doc, indent=1) + "\n")


if __name__ == "__main__":
    main()
