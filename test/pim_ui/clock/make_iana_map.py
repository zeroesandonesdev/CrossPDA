#!/usr/bin/env python3
"""Writes the IANA name list in lib/PimUi/src/PimIanaZones.cpp.

Each entry of ZONES is a time zone table index (src/util/Timezones.cpp,
append only) and the IANA names it stands for. A name goes in only if its
current rules match the table's rule (PimWakeTest checks this against the
host's zoneinfo with PIM_TZDATA_CHECK=1). Names left out are floating.

Run from the repository root after editing ZONES:
  python3 test/pim_ui/clock/make_iana_map.py
"""
import re

ZONES = {
0: "Pacific/Midway Pacific/Pago_Pago Pacific/Niue US/Samoa",
1: "Pacific/Honolulu US/Hawaii",
2: "America/Anchorage America/Juneau US/Alaska",
3: "America/Los_Angeles America/Tijuana US/Pacific PST8PDT",
4: "America/Denver America/Boise US/Mountain MST7MDT",
5: "America/Phoenix US/Arizona",
6: "America/Chicago US/Central CST6CDT",
7: "America/Mexico_City America/Monterrey America/Guatemala America/Costa_Rica America/El_Salvador America/Regina",
8: "America/New_York America/Toronto America/Detroit America/Montreal US/Eastern EST5EDT",
9: "America/Bogota America/Lima America/Panama America/Cancun America/Guayaquil",
10: "America/Halifax Atlantic/Bermuda",
11: "America/Caracas America/La_Paz America/Puerto_Rico America/Santo_Domingo America/Manaus",
12: "America/Santiago",
13: "America/St_Johns",
14: "America/Argentina/Buenos_Aires America/Buenos_Aires America/Montevideo",
15: "America/Sao_Paulo",
16: "Atlantic/Azores",
17: "UTC Etc/UTC Etc/GMT GMT Etc/Universal Africa/Abidjan Africa/Accra Africa/Dakar Atlantic/Reykjavik",
18: "Europe/London Europe/Dublin Europe/Lisbon Europe/Belfast Europe/Guernsey Europe/Jersey Europe/Isle_of_Man Atlantic/Canary Atlantic/Madeira Atlantic/Faroe GB",
19: "Europe/Berlin Europe/Paris Europe/Madrid Europe/Rome Europe/Amsterdam Europe/Brussels Europe/Vienna Europe/Zurich Europe/Stockholm Europe/Oslo Europe/Copenhagen Europe/Warsaw Europe/Prague Europe/Budapest Europe/Belgrade Europe/Zagreb Europe/Ljubljana Europe/Bratislava Europe/Luxembourg Europe/Monaco Europe/Malta Europe/Andorra Europe/Tirane Europe/Sarajevo Europe/Skopje Europe/Podgorica Europe/Gibraltar Africa/Ceuta CET",
20: "Africa/Lagos Africa/Algiers Africa/Tunis Africa/Kinshasa Africa/Luanda Africa/Douala",
21: "Europe/Athens Europe/Helsinki Europe/Kiev Europe/Kyiv Europe/Bucharest Europe/Sofia Europe/Riga Europe/Tallinn Europe/Vilnius Asia/Nicosia Europe/Nicosia EET",
22: "Africa/Cairo Egypt",
23: "Asia/Jerusalem Asia/Tel_Aviv Israel",
24: "Africa/Johannesburg Africa/Harare Africa/Maputo Africa/Lusaka Africa/Gaborone Africa/Kigali Africa/Tripoli",
25: "Europe/Moscow Europe/Istanbul Asia/Istanbul Asia/Riyadh Asia/Baghdad Asia/Kuwait Asia/Qatar Asia/Bahrain Europe/Minsk Turkey",
26: "Africa/Nairobi Africa/Addis_Ababa Africa/Dar_es_Salaam Africa/Kampala Africa/Mogadishu",
27: "Asia/Tehran Iran",
28: "Asia/Dubai Asia/Tbilisi Asia/Muscat Asia/Baku Asia/Yerevan Indian/Mauritius",
29: "Asia/Kabul",
30: "Asia/Karachi Asia/Tashkent Asia/Yekaterinburg Indian/Maldives",
31: "Asia/Kolkata Asia/Calcutta Asia/Colombo",
32: "Asia/Kathmandu Asia/Katmandu",
33: "Asia/Dhaka Asia/Thimphu Asia/Bishkek",
34: "Asia/Yangon Asia/Rangoon",
35: "Asia/Bangkok Asia/Jakarta Asia/Ho_Chi_Minh Asia/Saigon Asia/Phnom_Penh Asia/Vientiane Asia/Novosibirsk Asia/Krasnoyarsk",
36: "Asia/Shanghai Asia/Hong_Kong Asia/Taipei Asia/Macau PRC ROC Hongkong",
37: "Asia/Singapore Asia/Manila Asia/Kuala_Lumpur Asia/Brunei Asia/Makassar Asia/Irkutsk Singapore",
38: "Australia/Perth Australia/West",
39: "Asia/Tokyo Asia/Seoul Asia/Pyongyang Asia/Yakutsk Pacific/Palau Japan ROK",
40: "Australia/Darwin Australia/North",
41: "Australia/Adelaide Australia/Broken_Hill Australia/South",
42: "Australia/Brisbane Australia/Lindeman Australia/Queensland Pacific/Guam Pacific/Port_Moresby Asia/Vladivostok",
43: "Australia/Sydney Australia/Melbourne Australia/Canberra Australia/Hobart Australia/ACT Australia/NSW Australia/Victoria Australia/Tasmania",
44: "Pacific/Guadalcanal Pacific/Noumea Pacific/Efate Asia/Magadan Asia/Sakhalin",
45: "Pacific/Auckland Antarctica/McMurdo NZ",
46: "Pacific/Fiji Pacific/Tarawa Pacific/Majuro Pacific/Funafuti Asia/Kamchatka",
47: "Pacific/Tongatapu Pacific/Apia Pacific/Fakaofo Pacific/Kanton",
48: "Pacific/Kiritimati",
}


TARGET = "lib/PimUi/src/PimIanaZones.cpp"
BEGIN = "// BEGIN make_iana_map.py\n"
END = "// END make_iana_map.py\n"


def main():
    pairs = [(name, index) for index, names in ZONES.items() for name in names.split()]
    names = [p[0] for p in pairs]
    duplicates = sorted({n for n in names if names.count(n) > 1})
    if duplicates:
        raise SystemExit(f"listed twice: {duplicates}")
    pairs.sort(key=lambda p: p[0].encode())
    body = "".join(f'    {{"{name}", {index}}},\n' for name, index in pairs)
    with open(TARGET) as f:
        text = f.read()
    start, end = text.index(BEGIN) + len(BEGIN), text.index(END)
    with open(TARGET, "w") as f:
        f.write(text[:start] + body + text[end:])
    print(f"{len(pairs)} names written to {TARGET}")


if __name__ == "__main__":
    main()
