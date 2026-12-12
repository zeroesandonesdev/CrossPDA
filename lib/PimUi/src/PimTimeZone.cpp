#include "PimTimeZone.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace pim::ui {

namespace {

constexpr int64_t kDay = 86400;

int64_t floorDiv(const int64_t value, const int64_t by) {
  return value / by - ((value % by != 0) && ((value < 0) != (by < 0)) ? 1 : 0);
}

bool isLeap(const int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

// A zone name: three or more letters, or <...> with letters, digits, + and -.
bool parseName(const char*& at, char* out) {
  int length = 0;
  if (*at == '<') {
    ++at;
    while (*at != '\0' && *at != '>') {
      const char c = *at;
      if (!std::isalnum(static_cast<unsigned char>(c)) && c != '+' && c != '-') return false;
      if (length >= PosixZone::kNameSize - 1) return false;
      out[length++] = c;
      ++at;
    }
    if (*at != '>') return false;
    ++at;
  } else {
    while (std::isalpha(static_cast<unsigned char>(*at))) {
      if (length >= PosixZone::kNameSize - 1) return false;
      out[length++] = *at++;
    }
  }
  out[length] = '\0';
  return length >= 3;
}

// [+|-]hh[:mm[:ss]] in seconds; hh at most `maxHours`.
bool parseTime(const char*& at, const int maxHours, int32_t& seconds) {
  int sign = 1;
  if (*at == '+' || *at == '-') sign = *at++ == '-' ? -1 : 1;
  int32_t parts[3] = {0, 0, 0};
  for (int part = 0; part < 3; ++part) {
    if (part > 0) {
      if (*at != ':') break;
      ++at;
    }
    if (!std::isdigit(static_cast<unsigned char>(*at))) return false;
    int32_t value = 0;
    int digits = 0;
    while (std::isdigit(static_cast<unsigned char>(*at)) && digits < 3) {
      value = value * 10 + (*at++ - '0');
      ++digits;
    }
    if (std::isdigit(static_cast<unsigned char>(*at))) return false;
    parts[part] = value;
  }
  if (parts[0] > maxHours || parts[1] > 59 || parts[2] > 59) return false;
  seconds = sign * (parts[0] * 3600 + parts[1] * 60 + parts[2]);
  return true;
}

bool parseNumber(const char*& at, const int low, const int high, int& value) {
  if (!std::isdigit(static_cast<unsigned char>(*at))) return false;
  value = 0;
  int digits = 0;
  while (std::isdigit(static_cast<unsigned char>(*at))) {
    if (++digits > 3) return false;
    value = value * 10 + (*at++ - '0');
  }
  return value >= low && value <= high;
}

// Jn, n or Mm.w.d, then an optional /time (POSIX allows -167 to 167 hours).
bool parseRule(const char*& at, TzRule& rule) {
  int value = 0;
  if (*at == 'J') {
    ++at;
    if (!parseNumber(at, 1, 365, value)) return false;
    rule.kind = TzRule::Kind::Julian;
    rule.day = static_cast<uint16_t>(value);
  } else if (*at == 'M') {
    ++at;
    int month = 0, week = 0, weekday = 0;
    if (!parseNumber(at, 1, 12, month) || *at++ != '.') return false;
    if (!parseNumber(at, 1, 5, week) || *at++ != '.') return false;
    if (!parseNumber(at, 0, 6, weekday)) return false;
    rule.kind = TzRule::Kind::MonthWeekDay;
    rule.month = static_cast<uint8_t>(month);
    rule.week = static_cast<uint8_t>(week);
    rule.weekday = static_cast<uint8_t>(weekday);
  } else {
    if (!parseNumber(at, 0, 365, value)) return false;
    rule.kind = TzRule::Kind::ZeroBased;
    rule.day = static_cast<uint16_t>(value);
  }
  rule.time = 7200;
  if (*at == '/') {
    ++at;
    if (!parseTime(at, 167, rule.time)) return false;
  }
  return true;
}

// The day number of a rule's date in `year`.
int64_t ruleDay(const TzRule& rule, const int year) {
  const int64_t january1 = dayNumber(static_cast<uint32_t>(year) * 10000 + 101);
  switch (rule.kind) {
    case TzRule::Kind::Julian:
      return january1 + rule.day - 1 + (isLeap(year) && rule.day >= 60 ? 1 : 0);
    case TzRule::Kind::ZeroBased:
      return january1 + rule.day;
    case TzRule::Kind::MonthWeekDay:
      break;
  }
  const int64_t first = dayNumber(static_cast<uint32_t>(year) * 10000 + rule.month * 100 + 1);
  // weekdayOf counts from Monday; POSIX from Sunday.
  const int firstWeekday = (weekdayOf(static_cast<uint32_t>(year) * 10000 + rule.month * 100 + 1) + 1) % 7;
  int64_t day = first + (rule.weekday - firstWeekday + 7) % 7 + (rule.week - 1) * 7;
  const int64_t length = daysInMonth(year, rule.month);
  while (day >= first + length) day -= 7;  // week 5: the last one
  return day;
}

// The UTC second a rule fires in `year`; its time is in the offset before it.
int64_t transition(const TzRule& rule, const int year, const int32_t offsetBefore) {
  return ruleDay(rule, year) * kDay + rule.time - offsetBefore;
}

}  // namespace

bool parsePosixZone(const char* text, PosixZone& zone) {
  if (text == nullptr) return false;
  PosixZone parsed;
  const char* at = text;
  int32_t west = 0;
  if (!parseName(at, parsed.stdName) || !parseTime(at, 24, west)) return false;
  parsed.stdOffset = -west;
  if (*at == '\0') {
    zone = parsed;
    return true;
  }
  if (!parseName(at, parsed.dstName)) return false;
  parsed.hasDst = true;
  parsed.dstOffset = parsed.stdOffset + 3600;
  if (*at == '+' || *at == '-' || std::isdigit(static_cast<unsigned char>(*at))) {
    if (!parseTime(at, 24, west)) return false;
    parsed.dstOffset = -west;
  }
  if (*at == '\0') {
    // No rules: the US ones, as glibc applies.
    const char* us = ",M3.2.0,M11.1.0";
    at = us;
  }
  if (*at++ != ',' || !parseRule(at, parsed.start) || *at++ != ',' || !parseRule(at, parsed.end) || *at != '\0') {
    return false;
  }
  zone = parsed;
  return true;
}

int32_t zoneOffsetAt(const PosixZone& zone, const int64_t utcSeconds, bool* dst) {
  bool on = false;
  if (zone.hasDst) {
    // The rules are applied to the year of the standard local time.
    const uint32_t date = dateFromDay(static_cast<int32_t>(floorDiv(utcSeconds + zone.stdOffset, kDay)));
    const int year = static_cast<int>(date / 10000);
    const int64_t start = transition(zone.start, year, zone.stdOffset);
    const int64_t end = transition(zone.end, year, zone.dstOffset);
    // Southern zones start later in the year than they end.
    on = start < end ? (utcSeconds >= start && utcSeconds < end) : (utcSeconds >= start || utcSeconds < end);
  }
  if (dst != nullptr) *dst = on;
  return on ? zone.dstOffset : zone.stdOffset;
}

int32_t ZoneTime::offsetAt(const int64_t ms) const { return zoneOffsetAt(zone, floorDiv(ms, 1000)); }

const char* ZoneTime::abbreviation(const int64_t ms) const {
  bool dst = false;
  zoneOffsetAt(zone, floorDiv(ms, 1000), &dst);
  return dst ? zone.dstName : zone.stdName;
}

void ZoneTime::splitSeconds(const int64_t ms, uint32_t& date, uint32_t& seconds) const {
  const int64_t local = floorDiv(ms, 1000) + offsetAt(ms);
  const int64_t day = floorDiv(local, kDay);
  date = dateFromDay(static_cast<int32_t>(day));
  seconds = static_cast<uint32_t>(local - day * kDay);
}

void ZoneTime::split(const int64_t ms, uint32_t& date, uint16_t& minute) const {
  uint32_t seconds = 0;
  splitSeconds(ms, date, seconds);
  minute = static_cast<uint16_t>(seconds / 60);
}

int64_t ZoneTime::join(const uint32_t date, const uint16_t minute) const {
  const int64_t local = static_cast<int64_t>(dayNumber(date)) * kDay + static_cast<int64_t>(minute) * 60;
  if (!zone.hasDst) return (local - zone.stdOffset) * 1000;
  const int32_t high = std::max(zone.stdOffset, zone.dstOffset);
  const int32_t low = std::min(zone.stdOffset, zone.dstOffset);
  const int64_t earlier = local - high;
  const int64_t later = local - low;
  if (zoneOffsetAt(zone, earlier) == high) return earlier * 1000;  // also the first of a repeated time
  // Valid with the lower offset, or skipped: then the lower offset moves it
  // on by the gap.
  return later * 1000;
}

}  // namespace pim::ui
