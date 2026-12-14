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
- `dev-forecast.json`: dummy weather (below), 7 days of mixed weather, 168
  hours, UTC+0.

To change them, edit `make_fixtures.py` and run it in this folder.

## Emulator test data: `make_cache.py`

`make_cache.py` lets the weather screens be checked in the emulator without
the network. `cache` writes a made-up forecast cache file
(`w_<lat>_<lon>.bin`): 7 days from today, 5 hours old, with rain from 15:00
to 19:00 on the first day, fog at 08:00 and an 80% shower at 13:00 on
Saturdays. `place` saves a weather place (area 5 of the settings) in the
store on the card by appending a new version of that record to the newest
`records-<N>.log`.

Use it on the emulator's card only, with the emulator (and so the organiser)
closed: the store is read at start-up and a running copy would write over
the change. Back up the log first.

```sh
python3 test/pim_ui/weather/make_cache.py place --sd <sdcard> --name Club \
    --lat 52.78 --lon -1.21 --default
python3 test/pim_ui/weather/make_cache.py cache --lat 52.78 --lon -1.21 \
    --out <sdcard>/CrossPDA/cache/weather
```

The tool writes the formats in `docs/pim-record-format.md` ("Weather cache"
and "0x14 Settings", area 5) by hand. Update it with any change to the cache
format or to area 5.

## Dummy weather: `dev-forecast.json`

Builds with `CROSSPDA_DEV_WEATHER=1` (on in the emulator by default; a
device build needs `-DCROSSPDA_DEV_WEATHER=1` in `platformio.local.ini`;
the flag must be `=1`, as the code tests `#if CROSSPDA_DEV_WEATHER`) show
dummy weather without the network (design D40). Copy the file to the card
as `/CrossPDA/dev/forecast.json`:

```sh
mkdir -p <sdcard>/CrossPDA/dev
cp test/pim_ui/weather/dev-forecast.json <sdcard>/CrossPDA/dev/forecast.json
```

Any Open-Meteo `/v1/forecast` response works (for example a real one saved
from the URL in `forecastUrl`). When a screen reads a saved place's
forecast, the firmware parses the file with `parseForecast`, moves its days
so the first is today, and saves it as that place's cache. It does this
again when the cached forecast starts on another day. A place must still be
saved (Weather > Places, or `make_cache.py place`). Remove the file to go
back to real forecasts; the dummy cache stays until the next fetch.

The dummy cache is saved with `fetchedAt` set to now, so a device build
does not fetch at sleep until that cache is stale (the Device source's
hours). Update, on the Weather screen or the places screen, fetches at once. While a
weather job runs, the dummy forecast is shown but not saved.
