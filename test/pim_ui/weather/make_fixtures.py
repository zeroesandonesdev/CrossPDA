#!/usr/bin/env python3
"""Writes the hand-made Open-Meteo responses used by PimWeatherTest.

The values are chosen to drive the tests; they are not real forecasts. The
shape follows Open-Meteo's /v1/forecast documentation: `utc_offset_seconds`,
`hourly` and `daily` objects of parallel arrays with a `time` array, plus
the `*_units` objects, which the parser ignores.
"""
import calendar, json

HOURLY = ["temperature_2m", "apparent_temperature", "weather_code", "is_day", "precipitation_probability",
          "precipitation", "wind_speed_10m", "wind_direction_10m", "wind_gusts_10m", "uv_index", "pressure_msl",
          "relative_humidity_2m", "dew_point_2m", "visibility", "cloud_cover"]


def hour_values(i):
    day, h = divmod(i, 24)
    # Rain and its chance describe the hour before the reading: rain from
    # 15:00 to 19:00 is the readings 16:00 to 19:00, Saturday's 13:00-14:00
    # shower the 14:00 reading.
    wet = (day == 0 and 16 <= h <= 19) or (day == 1 and h == 14)
    temp = 9.4 if (day == 0 and h == 14) else round(4.0 + 4 * (1 - abs(h - 14) / 14), 1)
    return {
        "temperature_2m": temp, "apparent_temperature": round(temp - 2.5, 1),
        "weather_code": 63 if wet else (45 if h == 8 else 2), "is_day": 1 if 8 <= h < 16 else 0,
        "precipitation_probability": 80 if wet else 10, "precipitation": 1.2 if wet else 0.0,
        "wind_speed_10m": 14.4, "wind_direction_10m": 250, "wind_gusts_10m": 31.7, "uv_index": 0.8,
        "pressure_msl": 1012.3, "relative_humidity_2m": 87, "dew_point_2m": 2.1,
        "visibility": 200.0 if h == 8 else 24140.0, "cloud_cover": 100 if h == 8 else 60,
    }


def daily(times, sunrise, sunset):
    return {
        "time": times, "weather_code": [63, 61, 3], "temperature_2m_max": [9.4, 8.0, 7.5],
        "temperature_2m_min": [4.0, 3.1, None], "precipitation_probability_max": [70, 80, None],
        "precipitation_sum": [4.8, 1.2, 0.0], "wind_speed_10m_max": [18.0, 20.5, 12.0],
        "wind_gusts_10m_max": [35.3, 40.0, 25.0], "wind_direction_10m_dominant": [250, 240, 230],
        "uv_index_max": [0.9, 1.1, 0.7], "sunrise": sunrise, "sunset": sunset,
    }


def unix_fixture():
    # Europe/London in December: UTC+0. 48 hours from Fri 11 Dec 2026 00:00.
    start = calendar.timegm((2026, 12, 11, 0, 0, 0))
    hourly = {"time": [start + 3600 * i for i in range(48)]}
    rows = [hour_values(i) for i in range(48)]
    for key in HOURLY:
        hourly[key] = [r[key] for r in rows]
    days = [start + 86400 * d for d in range(3)]
    return {
        "latitude": 52.78, "longitude": -1.22, "generationtime_ms": 0.5, "utc_offset_seconds": 0,
        "timezone": "Europe/London", "timezone_abbreviation": "GMT", "elevation": 61.0,
        "hourly_units": {"time": "unixtime", "temperature_2m": "°C"},
        "hourly": hourly,
        "daily_units": {"time": "unixtime"},
        "daily": daily(days, [d + 8 * 3600 + 10 * 60 for d in days], [d + 15 * 3600 + 52 * 60 for d in days]),
    }


def iso_fixture():
    # Europe/Paris in December: UTC+1, local ISO times, 24 hours; one
    # visibility reading is missing (null).
    hourly = {"time": ["2026-12-11T%02d:00" % h for h in range(24)]}
    rows = [hour_values(i) for i in range(24)]
    for key in HOURLY:
        hourly[key] = [r[key] for r in rows]
    hourly["visibility"][3] = None
    return {
        "latitude": 48.86, "longitude": 2.35, "utc_offset_seconds": 3600, "timezone": "Europe/Paris",
        "timezone_abbreviation": "CET",
        "hourly_units": {"time": "iso8601"}, "hourly": hourly,
        "daily_units": {"time": "iso8601"},
        "daily": daily(["2026-12-11", "2026-12-12", "2026-12-13"], ["2026-12-11T08:30"] * 3,
                       ["2026-12-11T16:55"] * 3),
    }


def dst_fixture():
    # Europe/Paris across the spring change (Sun 29 Mar 2026, 02:00 CET ->
    # 03:00 CEST), Unix times, fetched on 27 Mar at UTC+1. Local midnights
    # from 30 Mar are 22:00 UTC, an hour off the fetch-time offset.
    start = calendar.timegm((2026, 3, 26, 23, 0, 0))
    hourly = {"time": [start + 3600 * i for i in range(120)]}
    rows = [hour_values(i) for i in range(120)]
    for key in HOURLY:
        hourly[key] = [r[key] for r in rows]
    days = [calendar.timegm((2026, 3, d - 1, 23, 0, 0)) for d in (27, 28, 29)]
    days += [calendar.timegm((2026, 3, d - 1, 22, 0, 0)) for d in (30, 31)]
    data = daily(days[:3], [d + 7 * 3600 for d in days[:3]], [d + 19 * 3600 for d in days[:3]])
    for key, values in list(data.items()):
        if key == "time":
            data[key] = days
        else:
            data[key] = (values + values[-1:] * 2)[:5]
    data["sunrise"] = [d + 7 * 3600 for d in days]
    data["sunset"] = [d + 19 * 3600 for d in days]
    return {
        "latitude": 48.86, "longitude": 2.35, "utc_offset_seconds": 3600, "timezone": "Europe/Paris",
        "timezone_abbreviation": "CET", "hourly_units": {"time": "unixtime"}, "hourly": hourly,
        "daily_units": {"time": "unixtime"}, "daily": data,
    }


def dev_fixture():
    # Dummy weather for CROSSPDA_DEV_WEATHER builds (design D40): 7 days of
    # mixed weather, UTC+0, from Mon 14 Dec 2026. The firmware moves the days
    # so the first is today; the dates here do not matter.
    start = calendar.timegm((2026, 12, 14, 0, 0, 0))
    codes = [2, 63, 3, 0, 71, 45, 80]  # partly cloudy, rain, overcast, clear, snow, fog, showers
    highs = [9.0, 7.5, 8.0, 6.0, 1.5, 4.0, 10.5]
    lows = [3.0, 4.5, 2.0, -2.0, -3.5, 0.5, 5.0]
    rain_days = {1: (10, 18), 4: (6, 12), 6: (13, 16)}
    hourly = {"time": [start + 3600 * i for i in range(168)]}
    rows = []
    for i in range(168):
        day, h = divmod(i, 24)
        span = rain_days.get(day)
        wet = span is not None and span[0] < h <= span[1]
        temp = round(lows[day] + (highs[day] - lows[day]) * (1 - abs(h - 14) / 14), 1)
        code = codes[day] if wet or day not in rain_days else 3
        if day == 5 and 6 <= h <= 10:
            code = 45
        rows.append({
            "temperature_2m": temp, "apparent_temperature": round(temp - 2.5, 1), "weather_code": code,
            "is_day": 1 if 8 <= h < 16 else 0, "precipitation_probability": 80 if wet else 10,
            "precipitation": 1.4 if wet else 0.0, "wind_speed_10m": 12.0 + day * 2, "wind_direction_10m": 240,
            "wind_gusts_10m": 28.0 + day * 3, "uv_index": 0.6 if 9 <= h <= 14 else 0.0, "pressure_msl": 1010.0 + day,
            "relative_humidity_2m": 85, "dew_point_2m": round(temp - 2.0, 1),
            "visibility": 300.0 if code == 45 else 24140.0, "cloud_cover": 20 if code == 0 else 75,
        })
    for key in HOURLY:
        hourly[key] = [r[key] for r in rows]
    days = [start + 86400 * d for d in range(7)]
    return {
        "latitude": 52.78, "longitude": -1.22, "generationtime_ms": 0.5, "utc_offset_seconds": 0,
        "timezone": "Europe/London", "timezone_abbreviation": "GMT", "elevation": 61.0,
        "hourly_units": {"time": "unixtime", "temperature_2m": "°C"}, "hourly": hourly,
        "daily_units": {"time": "unixtime"},
        "daily": {
            "time": days, "weather_code": codes, "temperature_2m_max": highs, "temperature_2m_min": lows,
            "precipitation_probability_max": [10, 80, 10, 5, 80, 10, 80],
            "precipitation_sum": [0.0, 11.2, 0.0, 0.0, 8.4, 0.0, 4.2],
            "wind_speed_10m_max": [14.0 + d * 2 for d in range(7)],
            "wind_gusts_10m_max": [30.0 + d * 3 for d in range(7)],
            "wind_direction_10m_dominant": [240] * 7, "uv_index_max": [0.8] * 7,
            "sunrise": [d + 8 * 3600 + 10 * 60 for d in days], "sunset": [d + 15 * 3600 + 52 * 60 for d in days],
        },
    }


for name, data in (("forecast-unixtime.json", unix_fixture()), ("forecast-iso.json", iso_fixture()),
                   ("forecast-dst.json", dst_fixture()), ("dev-forecast.json", dev_fixture())):
    with open(name, "w") as f:
        json.dump(data, f, indent=1, ensure_ascii=False)
        f.write("\n")
