# Shared PimStore fixtures

Example data for every implementation of the CrossPDA store format
(`docs/pim-record-format.md`). The firmware's C++ tests check these now
(`test/pim_store/FixtureTest.cpp`); the Kotlin apps will check the same files,
so both read the format the same way (design D12 in
`openspec/changes/core-data-model/design.md`).

## `logs/`

Each `<name>.log` is a complete store log as the firmware writes it, and
`<name>.json` is what a reader must see after opening it on 2027-01-07 UTC:

- `open`: the open result: `status` (`ok`, `readOnlyNewer`, …), `tornTail`
  (the last save was cut short and dropped), `damagedRegions` and
  `writable`.
- `notebooks`: in tree order, parents before children.
- `items`: sorted by ID, trashed items included. Optional fields appear only
  when set. Dates are `YYYYMMDD`, times are minutes since local midnight, and
  `created`, `changed`, `completedAt` and `trashedAt` are ms since 1970 UTC.
  `unknownFields` lists fields this version doesn't know, kept as bytes.
- `links`: links between visible items, sorted by ID; `originalDate` is set
  for `occurrenceOf`.
- `tags`: tags in use, sorted by ID.
- `about`: what the fixture shows (not part of the comparison).

| Fixture | Shows |
| --- | --- |
| `basic` | Nested notebooks, one item of each role, a note that is also a task, an attachment, a subtask, a tag used with two spellings |
| `edits` | An edited item, a deleted one (marker only), a trashed one, a done task, an unknown field kept |
| `repeats` | A weekly event with a deleted and a changed occurrence; a repeating task with one occurrence completed |
| `torn-tail` | The last save cut short: dropped, the rest loads |
| `newer-format` | A header with format version 2: readable, saves refused |

The logs are made by `FixtureTest.cpp`. After a deliberate format change, run
`PIM_FIXTURES_REGENERATE=1 build/test/pim_store/PimStoreTest
--gtest_filter=Fixtures.*` and review the diff. A change to an existing
fixture's JSON means old logs read differently, so it needs a format version
decision (see the format document).

## `rrule/cases.json`

RRULE subset cases. Each case gives a rule, the series start, the event
length in extra days (`spanDays`), excluded dates and a range; `occurrences`
lists the start dates of occurrences whose days overlap the range. `invalid`
lists rules a reader must refuse. All rules are in writer order, so writing a
parsed rule must give the same text.

The expected dates come from `make_rrule_cases.py`, a day-by-day calendar walk
in Python written separately from the C++ engine. Add cases there and run
`python3 test/pim_fixtures/make_rrule_cases.py`.
