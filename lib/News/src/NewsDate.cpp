#if !defined(ARDUINO) || CROSSPDA_NEWS

// Feed dates (FORMAT.md "Dates"): one grammar, written out here and in
// news-core.js parseDateMs(), so the plugin in any browser and the app give
// an item the same date. Each matcher below is one of the two patterns
// there, step by step.

#include <cstdio>

#include "NewsFeed.h"

namespace news {

namespace {

constexpr size_t kMaxDateBytes = 64;

bool digit(char c) { return c >= '0' && c <= '9'; }
bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
char lowerAscii(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

// clean(s) into `buf`; false when it is longer than kMaxDateBytes.
bool cleanSmall(std::string_view s, char* buf, size_t& len) {
  len = 0;
  bool pending = false;
  for (const char c : s) {
    if (c == '\t' || c == '\n' || c == '\f' || c == '\r' || c == ' ') {
      pending = len > 0;
      continue;
    }
    if (len + (pending ? 2 : 1) > kMaxDateBytes) return false;
    if (pending) buf[len++] = ' ';
    pending = false;
    buf[len++] = c;
  }
  return true;
}

// Reads exactly `n` digits at `i`.
bool digits(std::string_view s, size_t& i, size_t n, int& out) {
  if (i + n > s.size()) return false;
  out = 0;
  for (size_t k = 0; k < n; k++) {
    if (!digit(s[i + k])) return false;
    out = out * 10 + (s[i + k] - '0');
  }
  i += n;
  return true;
}

size_t digitRun(std::string_view s, size_t i) {
  size_t n = 0;
  while (i + n < s.size() && digit(s[i + n])) n++;
  return n;
}

int64_t daysFromCivil(int64_t y, int64_t m, int64_t d) {
  y -= m <= 2 ? 1 : 0;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * ((m + 9) % 12) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

int daysInMonth(int y, int m) {
  if (m == 2) return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0 ? 29 : 28;
  return m == 4 || m == 6 || m == 9 || m == 11 ? 30 : 31;
}

// A zone's offset in minutes: a name, "+hh:mm", "+hhmm" or "+hh".
bool zoneMinutes(std::string_view z, int& out) {
  out = 0;
  if (z.empty()) return true;
  struct Named {
    const char* name;
    int hours;
  };
  constexpr Named kZones[] = {{"gmt", 0},  {"ut", 0},   {"utc", 0},  {"z", 0},    {"est", -5}, {"edt", -4},
                              {"cst", -6}, {"cdt", -5}, {"mst", -7}, {"mdt", -6}, {"pst", -8}, {"pdt", -7}};
  for (const Named& n : kZones) {
    const std::string_view name(n.name);
    if (name.size() != z.size()) continue;
    bool same = true;
    for (size_t k = 0; k < z.size() && same; k++) same = lowerAscii(z[k]) == name[k];
    if (same) {
      out = n.hours * 60;
      return true;
    }
  }
  if (z[0] != '+' && z[0] != '-') return false;
  size_t i = 1;
  int h = 0;
  int mi = 0;
  if (!digits(z, i, 2, h)) return false;
  if (i < z.size() && z[i] == ':') i++;
  if (i < z.size() && !digits(z, i, 2, mi)) return false;
  if (i != z.size() || h > 23 || mi > 59) return false;
  out = (z[0] == '-' ? -1 : 1) * (h * 60 + mi);
  return true;
}

bool composeMs(int y, int mo, int d, int h, int mi, int sec, int milli, std::string_view zone, int64_t& ms) {
  if (mo < 1 || mo > 12 || d < 1 || d > daysInMonth(y, mo) || h > 23 || mi > 59 || sec > 59) return false;
  int off = 0;
  if (!zoneMinutes(zone, off)) return false;
  ms = daysFromCivil(y, mo, d) * 86400000LL + ((h * 60LL + mi) * 60 + sec) * 1000 + milli - off * 60000LL;
  return true;
}

// ^(\d{4})-(\d{2})-(\d{2})(?:[Tt ](\d{2}):(\d{2})(?::(\d{2})(?:[.,](\d+))?)?
//  ?([Zz]|[+-]\d{2}(?::?\d{2})?)?)?$
bool isoForm(std::string_view s, int64_t& ms) {
  size_t i = 0;
  int y = 0, mo = 0, d = 0, h = 0, mi = 0, sec = 0, milli = 0;
  if (!digits(s, i, 4, y) || i >= s.size() || s[i++] != '-' || !digits(s, i, 2, mo) || i >= s.size() || s[i++] != '-' ||
      !digits(s, i, 2, d)) {
    return false;
  }
  std::string_view zone;
  if (i < s.size()) {
    if (s[i] != 'T' && s[i] != 't' && s[i] != ' ') return false;
    i++;
    if (!digits(s, i, 2, h) || i >= s.size() || s[i++] != ':' || !digits(s, i, 2, mi)) return false;
    if (i < s.size() && s[i] == ':') {
      i++;
      if (!digits(s, i, 2, sec)) return false;
      if (i < s.size() && (s[i] == '.' || s[i] == ',')) {
        i++;
        const size_t n = digitRun(s, i);
        if (n == 0) return false;
        for (size_t k = 0; k < 3; k++) milli = milli * 10 + (k < n ? s[i + k] - '0' : 0);
        i += n;
      }
    }
    if (i < s.size() && s[i] == ' ') i++;
    zone = s.substr(i);
    if (!zone.empty()) {
      // [Zz] or [+-]\d{2}(?::?\d{2})?
      const bool z = zone.size() == 1 && (zone[0] == 'Z' || zone[0] == 'z');
      const bool offset = (zone[0] == '+' || zone[0] == '-') &&
                          (zone.size() == 3 || zone.size() == 5 || (zone.size() == 6 && zone[3] == ':'));
      if (!z && !offset) return false;
    }
  }
  return composeMs(y, mo, d, h, mi, sec, milli, zone, ms);
}

// ^(?:[A-Za-z]+,? )?(\d{1,2})[ -]([A-Za-z]+)[ -](\d{4}|\d{2})
//  (?: (\d{1,2}):(\d{2})(?::(\d{2}))?(?: ?([A-Za-z]+|[+-]\d{2}:?\d{2}))?)?$
bool rfcForm(std::string_view s, int64_t& ms) {
  size_t i = 0;
  if (i < s.size() && letter(s[i])) {
    while (i < s.size() && letter(s[i])) i++;
    if (i < s.size() && s[i] == ',') i++;
    if (i >= s.size() || s[i++] != ' ') return false;
  }
  int d = 0, y = 0, h = 0, mi = 0, sec = 0;
  const size_t dayLen = digitRun(s, i);
  if (dayLen < 1 || dayLen > 2 || !digits(s, i, dayLen, d)) return false;
  if (i >= s.size() || (s[i] != ' ' && s[i] != '-')) return false;
  i++;
  const size_t monthStart = i;
  while (i < s.size() && letter(s[i])) i++;
  const std::string_view month = s.substr(monthStart, i - monthStart);
  if (month.empty() || i >= s.size() || (s[i] != ' ' && s[i] != '-')) return false;
  i++;
  const size_t yearLen = digitRun(s, i);
  if ((yearLen != 4 && yearLen != 2) || !digits(s, i, yearLen, y)) return false;
  if (yearLen == 2) y += y < 50 ? 2000 : 1900;
  std::string_view zone;
  if (i < s.size()) {
    if (s[i++] != ' ') return false;
    const size_t hourLen = digitRun(s, i);
    if (hourLen < 1 || hourLen > 2 || !digits(s, i, hourLen, h)) return false;
    if (i >= s.size() || s[i++] != ':' || !digits(s, i, 2, mi)) return false;
    if (i < s.size() && s[i] == ':') {
      i++;
      if (!digits(s, i, 2, sec)) return false;
    }
    if (i < s.size() && s[i] == ' ') i++;
    zone = s.substr(i);
    if (!zone.empty()) {
      bool letters = true;
      for (const char c : zone) letters = letters && letter(c);
      const bool offset =
          (zone[0] == '+' || zone[0] == '-') && (zone.size() == 5 || (zone.size() == 6 && zone[3] == ':'));
      if (!letters && !offset) return false;
    }
  }
  constexpr const char* kMonths[] = {"january", "february", "march",     "april",   "may",      "june",
                                     "july",    "august",   "september", "october", "november", "december"};
  int mo = 0;
  for (int k = 0; k < 12 && mo == 0; k++) {
    const std::string_view full(kMonths[k]);
    if (month.size() != full.size() && month.size() != 3) continue;
    bool same = true;
    for (size_t c = 0; c < month.size() && same; c++) same = lowerAscii(month[c]) == full[c];
    if (same) mo = k + 1;
  }
  if (mo == 0) return false;
  return composeMs(y, mo, d, h, mi, sec, 0, zone, ms);
}

}  // namespace

bool parseDateMs(std::string_view s, int64_t& ms) {
  char buf[kMaxDateBytes];
  size_t len = 0;
  if (!cleanSmall(s, buf, len)) return false;
  const std::string_view v(buf, len);
  return isoForm(v, ms) || rfcForm(v, ms);
}

Str isoFromMs(int64_t ms) {
  int64_t days = ms / 86400000LL;
  int64_t rem = ms % 86400000LL;
  if (rem < 0) {
    rem += 86400000LL;
    days--;
  }
  // civil from days
  const int64_t z = days + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int64_t y = yoe + era * 400;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int64_t d = doy - (153 * mp + 2) / 5 + 1;
  const int64_t m = mp < 10 ? mp + 3 : mp - 9;
  y += m <= 2;
  char buf[40];
  const int h = static_cast<int>(rem / 3600000);
  const int mi = static_cast<int>(rem / 60000 % 60);
  const int s = static_cast<int>(rem / 1000 % 60);
  const int milli = static_cast<int>(rem % 1000);
  if (y >= 0 && y <= 9999) {
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", static_cast<int>(y), static_cast<int>(m),
                  static_cast<int>(d), h, mi, s, milli);
  } else {
    std::snprintf(buf, sizeof(buf), "%c%06lld-%02d-%02dT%02d:%02d:%02d.%03dZ", y < 0 ? '-' : '+',
                  static_cast<long long>(y < 0 ? -y : y), static_cast<int>(m), static_cast<int>(d), h, mi, s, milli);
  }
  return Str(buf);
}

Str isoDate(std::string_view s) {
  int64_t ms = 0;
  return parseDateMs(s, ms) ? isoFromMs(ms) : Str();
}

}  // namespace news

#endif
