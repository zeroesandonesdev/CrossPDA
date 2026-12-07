#include "PimRecurrence.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace pim {

namespace {

constexpr const char* kDayNames[7] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
constexpr int kMaxEmptyPeriods = 1000;  // e.g. the 31st in a series that only hits short months

bool isLeapYear(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

bool validDate(int y, int m, int d) {
  return y >= 1 && y <= 9999 && m >= 1 && m <= 12 && d >= 1 && d <= daysInMonth(y, m);
}

uint32_t makeDate(int y, int m, int d) { return static_cast<uint32_t>(y * 10000 + m * 100 + d); }

bool parseUint(const char* p, size_t len, uint32_t& out) {
  if (len == 0 || len > 9) return false;
  uint32_t v = 0;
  for (size_t i = 0; i < len; ++i) {
    if (p[i] < '0' || p[i] > '9') return false;
    v = v * 10 + static_cast<uint32_t>(p[i] - '0');
  }
  out = v;
  return true;
}

int dayIndex(const char* p, size_t len) {
  if (len != 2) return -1;
  for (int i = 0; i < 7; ++i) {
    if (p[0] == kDayNames[i][0] && p[1] == kDayNames[i][1]) return i;
  }
  return -1;
}

bool sameKey(const char* p, size_t len, const char* key) {
  return std::strlen(key) == len && std::memcmp(p, key, len) == 0;
}

// BYDAY: a comma list of "MO".."SU", each with an optional ordinal 1-4.
bool parseByDay(const char* p, size_t len, RepeatRule& out, bool& anyOrdinal, int& count) {
  size_t i = 0;
  while (i <= len) {
    size_t j = i;
    while (j < len && p[j] != ',') ++j;
    const char* part = p + i;
    size_t partLen = j - i;
    uint8_t ordinal = 0;
    if (partLen == 3 && part[0] >= '1' && part[0] <= '4') {
      ordinal = static_cast<uint8_t>(part[0] - '0');
      ++part;
      --partLen;
    }
    const int day = dayIndex(part, partLen);
    if (day < 0) return false;
    if (ordinal != 0) {
      anyOrdinal = true;
      out.ordinal = ordinal;
      out.ordinalDay = static_cast<uint8_t>(day);
    } else {
      if (out.weekdays & (1u << day)) return false;  // listed twice
      out.weekdays |= static_cast<uint8_t>(1u << day);
    }
    ++count;
    i = j + 1;
  }
  return true;
}

}  // namespace

int daysInMonth(int year, int month) {
  static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 0;
  return month == 2 && isLeapYear(year) ? 29 : kDays[month - 1];
}

// Howard Hinnant's days_from_civil.
int32_t dayNumber(uint32_t date) {
  int y = static_cast<int>(date / 10000);
  const int m = static_cast<int>(date / 100 % 100);
  const int d = static_cast<int>(date % 100);
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

uint32_t dateFromDay(int32_t z) {
  z += 719468;
  const int era = (z >= 0 ? z : z - 146096) / 146097;
  const int doe = z - era * 146097;
  const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int y = yoe + era * 400;
  const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int mp = (5 * doy + 2) / 153;
  const int d = doy - (153 * mp + 2) / 5 + 1;
  const int m = mp + (mp < 10 ? 3 : -9);
  y += m <= 2;
  return makeDate(y, m, d);
}

int weekdayOf(uint32_t date) {
  // 1970-01-01 was a Thursday (3 with Monday = 0).
  const int32_t days = dayNumber(date);
  return static_cast<int>(((days % 7) + 7 + 3) % 7);
}

uint32_t addDays(uint32_t date, int32_t days) { return dateFromDay(dayNumber(date) + days); }

bool parseRule(const char* text, size_t len, RepeatRule& out) {
  RepeatRule rule;
  bool haveFreq = false, haveInterval = false, haveByDay = false, haveMonthDay = false, haveUntil = false;
  bool anyOrdinal = false;
  int byDayCount = 0;
  if (len > 0 && text[len - 1] == ';') return false;  // an empty last part
  size_t i = 0;
  while (i < len) {
    size_t j = i;
    while (j < len && text[j] != ';') ++j;
    const char* part = text + i;
    const size_t partLen = j - i;
    const char* eq = static_cast<const char*>(std::memchr(part, '=', partLen));
    if (eq == nullptr) return false;
    const size_t keyLen = static_cast<size_t>(eq - part);
    const char* value = eq + 1;
    const size_t valueLen = partLen - keyLen - 1;
    uint32_t n = 0;
    if (sameKey(part, keyLen, "FREQ") && !haveFreq) {
      haveFreq = true;
      if (sameKey(value, valueLen, "DAILY")) {
        rule.freq = RepeatRule::Freq::Daily;
      } else if (sameKey(value, valueLen, "WEEKLY")) {
        rule.freq = RepeatRule::Freq::Weekly;
      } else if (sameKey(value, valueLen, "MONTHLY")) {
        rule.freq = RepeatRule::Freq::Monthly;
      } else if (sameKey(value, valueLen, "YEARLY")) {
        rule.freq = RepeatRule::Freq::Yearly;
      } else {
        return false;
      }
    } else if (sameKey(part, keyLen, "INTERVAL") && !haveInterval) {
      haveInterval = true;
      if (!parseUint(value, valueLen, n) || n < 1 || n > 99) return false;
      rule.interval = static_cast<uint8_t>(n);
    } else if (sameKey(part, keyLen, "BYDAY") && !haveByDay) {
      haveByDay = true;
      if (!parseByDay(value, valueLen, rule, anyOrdinal, byDayCount)) return false;
    } else if (sameKey(part, keyLen, "BYMONTHDAY") && !haveMonthDay) {
      haveMonthDay = true;
      if (!parseUint(value, valueLen, n) || n < 1 || n > 31) return false;
      rule.monthDay = static_cast<uint8_t>(n);
    } else if (sameKey(part, keyLen, "UNTIL") && !haveUntil) {
      haveUntil = true;
      if (valueLen != 8 || !parseUint(value, valueLen, n)) return false;
      if (!validDate(static_cast<int>(n / 10000), static_cast<int>(n / 100 % 100), static_cast<int>(n % 100))) {
        return false;
      }
      rule.until = n;
    } else {
      return false;  // an unsupported or repeated part
    }
    i = j + 1;
  }
  if (!haveFreq) return false;
  switch (rule.freq) {
    case RepeatRule::Freq::Daily:
    case RepeatRule::Freq::Yearly:
      if (haveByDay || haveMonthDay) return false;
      break;
    case RepeatRule::Freq::Weekly:
      if (anyOrdinal || haveMonthDay || (haveByDay && rule.weekdays == 0)) return false;
      break;
    case RepeatRule::Freq::Monthly:
      // One day of the month, or one "nth weekday", or neither (the start's day).
      if (haveByDay && (!anyOrdinal || byDayCount != 1 || haveMonthDay)) return false;
      break;
  }
  out = rule;
  return true;
}

size_t formatRule(const RepeatRule& rule, char* out, size_t outLen) {
  static constexpr const char* kFreq[4] = {"DAILY", "WEEKLY", "MONTHLY", "YEARLY"};
  char buf[kMaxRuleText];
  int n = std::snprintf(buf, sizeof(buf), "FREQ=%s", kFreq[static_cast<int>(rule.freq)]);
  if (rule.interval > 1) n += std::snprintf(buf + n, sizeof(buf) - n, ";INTERVAL=%u", rule.interval);
  if (rule.weekdays != 0) {
    n += std::snprintf(buf + n, sizeof(buf) - n, ";BYDAY=");
    bool first = true;
    for (int d = 0; d < 7; ++d) {
      if (!(rule.weekdays & (1u << d))) continue;
      n += std::snprintf(buf + n, sizeof(buf) - n, "%s%s", first ? "" : ",", kDayNames[d]);
      first = false;
    }
  } else if (rule.ordinal != 0) {
    n += std::snprintf(buf + n, sizeof(buf) - n, ";BYDAY=%u%s", rule.ordinal, kDayNames[rule.ordinalDay % 7]);
  }
  if (rule.monthDay != 0) n += std::snprintf(buf + n, sizeof(buf) - n, ";BYMONTHDAY=%u", rule.monthDay);
  if (rule.until != 0)
    n += std::snprintf(buf + n, sizeof(buf) - n, ";UNTIL=%08lu", static_cast<unsigned long>(rule.until));
  const size_t len = static_cast<size_t>(n);
  if (len >= outLen) return 0;
  std::memcpy(out, buf, len + 1);
  return len;
}

namespace detail {

OccurrenceWalker::OccurrenceWalker(const RepeatRule& r, uint32_t s, uint32_t lb)
    : rule(r), start(s), startDay(dayNumber(s)), lowerBound(std::max(lb, s)) {
  const int sy = static_cast<int>(start / 10000), sm = static_cast<int>(start / 100 % 100);
  const int ly = static_cast<int>(lowerBound / 10000), lm = static_cast<int>(lowerBound / 100 % 100);
  int64_t p = 0;
  switch (rule.freq) {
    case RepeatRule::Freq::Daily:
      p = dayNumber(lowerBound) - startDay;
      break;
    case RepeatRule::Freq::Weekly:
      p = (dayNumber(lowerBound) - (startDay - weekdayOf(start))) / 7;
      break;
    case RepeatRule::Freq::Monthly:
      p = (ly * 12 + lm) - (sy * 12 + sm);
      break;
    case RepeatRule::Freq::Yearly:
      p = ly - sy;
      break;
  }
  period = std::max<int64_t>(0, p) / rule.interval * rule.interval;
}

bool OccurrenceWalker::fillPeriod() {
  pendingCount = 0;
  pendingIndex = 0;
  const int sy = static_cast<int>(start / 10000), sm = static_cast<int>(start / 100 % 100);
  const int sd = static_cast<int>(start % 100);
  switch (rule.freq) {
    case RepeatRule::Freq::Daily:
      pending[pendingCount++] = dateFromDay(startDay + static_cast<int32_t>(period));
      break;
    case RepeatRule::Freq::Weekly: {
      const int32_t monday = startDay - weekdayOf(start) + static_cast<int32_t>(period) * 7;
      const uint8_t days = rule.weekdays != 0 ? rule.weekdays : static_cast<uint8_t>(1u << weekdayOf(start));
      for (int d = 0; d < 7; ++d) {
        if (days & (1u << d)) pending[pendingCount++] = dateFromDay(monday + d);
      }
      break;
    }
    case RepeatRule::Freq::Monthly: {
      const int64_t index = static_cast<int64_t>(sy) * 12 + (sm - 1) + period;
      const int y = static_cast<int>(index / 12), m = static_cast<int>(index % 12) + 1;
      if (y > 9999) return false;
      int d = sd;
      if (rule.monthDay != 0) d = rule.monthDay;
      if (rule.ordinal != 0) {
        const int first = weekdayOf(makeDate(y, m, 1));
        d = 1 + (rule.ordinalDay - first + 7) % 7 + 7 * (rule.ordinal - 1);
      }
      if (validDate(y, m, d)) pending[pendingCount++] = makeDate(y, m, d);  // the 31st skips short months
      break;
    }
    case RepeatRule::Freq::Yearly: {
      const int64_t y = sy + period;
      if (y > 9999) return false;
      if (validDate(static_cast<int>(y), sm, sd)) pending[pendingCount++] = makeDate(static_cast<int>(y), sm, sd);
      break;
    }
  }
  return true;
}

uint32_t OccurrenceWalker::next() {
  while (true) {
    if (pendingIndex >= pendingCount) {
      if (started) period += rule.interval;
      started = true;
      if (!fillPeriod()) return 0;  // past year 9999
      if (pendingCount == 0) {
        if (++emptyPeriods > kMaxEmptyPeriods) return 0;
        continue;
      }
    }
    const uint32_t date = pending[pendingIndex++];
    if (date < start || date < lowerBound) continue;
    if (rule.until != 0 && date > rule.until) return 0;
    emptyPeriods = 0;
    return date;
  }
}

}  // namespace detail

uint32_t nextOccurrence(const RepeatRule& rule, uint32_t start, uint32_t date) {
  detail::OccurrenceWalker walker(rule, start, date);
  return walker.next();
}

uint32_t previousOccurrence(const RepeatRule& rule, uint32_t start, uint32_t date) {
  if (start == 0 || date < start) return 0;
  // Look back over a window that grows until it holds an occurrence.
  int32_t window = 8 * rule.interval;
  while (true) {
    const int32_t back = dayNumber(date) - window;
    const uint32_t lower = back > dayNumber(start) ? dateFromDay(back) : start;
    detail::OccurrenceWalker walker(rule, start, lower);
    uint32_t last = 0;
    for (uint32_t d = walker.next(); d != 0 && d <= date; d = walker.next()) last = d;
    if (last != 0 || lower == start) return last;
    window *= 4;
  }
}

}  // namespace pim
