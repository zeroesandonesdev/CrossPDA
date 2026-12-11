# Weather test responses

Hand-made Open-Meteo `/v1/forecast` responses for `PimWeatherTest`. They were
not fetched: the values are chosen to drive the tests (rain from 15:00 to 19:00
on Fri 11 Dec 2026, a wet Saturday 13:00, fog at 08:00). Rain and its chance
describe the hour before each reading, as in Open-Meteo. The shape follows
Open-Meteo's documentation: `utc_offset_seconds` and parallel `hourly` and
`daily` arrays with the fields design D14 requests.

- `forecast-unixtime.json`: `timeformat=unixtime`, UTC+0, 48 hours, 3 days.
- `forecast-iso.json`: local ISO times, UTC+1, 24 hours, one null reading.
- `forecast-dst.json`: Unix times, Europe/Paris across the 29 Mar 2026
  daylight-saving change, fetched at UTC+1, 120 hours, 5 days.

To change them, edit `make_fixtures.py` and run it in this folder.
