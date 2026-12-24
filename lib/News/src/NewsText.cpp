#if !defined(ARDUINO) || CROSSPDA_NEWS

#include "NewsText.h"

#include <cstring>

#include "NewsInternal.h"

namespace news {

namespace {

bool isAsciiSpace(char c) { return c == '\t' || c == '\n' || c == '\f' || c == '\r' || c == ' '; }

struct Entity {
  const char* name;
  uint32_t cp;
};
// The same table as news-core.js ENTITIES; looked up case-folded.
constexpr Entity kEntities[] = {
    {"amp", '&'},       {"lt", '<'},       {"gt", '>'},       {"quot", '"'},     {"apos", '\''},    {"nbsp", 0xa0},
    {"hellip", 0x2026}, {"mdash", 0x2014}, {"ndash", 0x2013}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201c},
    {"rdquo", 0x201d},  {"copy", 0xa9},    {"reg", 0xae},     {"trade", 0x2122}, {"middot", 0xb7},  {"bull", 0x2022},
    {"eacute", 0xe9},   {"egrave", 0xe8},  {"agrave", 0xe0},  {"uuml", 0xfc},    {"ouml", 0xf6},    {"auml", 0xe4},
    {"szlig", 0xdf},    {"euro", 0x20ac},  {"pound", 0xa3},   {"deg", 0xb0},     {"times", 0xd7},
};

bool isHex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

// One match of news-core.js's entity pattern at s[amp] == '&': its length
// and the replacement (U+FFFD for a bad number); 0 when none matches.
template <typename Out>
size_t matchEntity(std::string_view s, size_t amp, Out& out) {
  const size_t n = s.size();
  size_t i = amp + 1;
  if (i < n && s[i] == '#') {
    // #x[0-9a-f]{1,8};
    if (i + 1 < n && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
      size_t j = i + 2;
      while (j < n && j - (i + 2) < 9 && isHex(s[j])) j++;
      const size_t digits = j - (i + 2);
      if (digits >= 1 && digits <= 8 && j < n && s[j] == ';') {
        uint64_t code = 0;
        for (size_t k = i + 2; k < j; k++) {
          const char c = s[k];
          code = code * 16 + static_cast<uint64_t>(isDigit(c) ? c - '0' : lower(c) - 'a' + 10);
        }
        putUtf8(out, code == 0 || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff) ? 0xfffd
                                                                                        : static_cast<uint32_t>(code));
        return j + 1 - amp;
      }
    }
    // #[0-9]{1,9};
    size_t j = i + 1;
    while (j < n && j - (i + 1) < 10 && isDigit(s[j])) j++;
    const size_t digits = j - (i + 1);
    if (digits >= 1 && digits <= 9 && j < n && s[j] == ';') {
      uint64_t code = 0;
      for (size_t k = i + 1; k < j; k++) code = code * 10 + static_cast<uint64_t>(s[k] - '0');
      putUtf8(out, code == 0 || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff) ? 0xfffd
                                                                                      : static_cast<uint32_t>(code));
      return j + 1 - amp;
    }
    return 0;
  }
  // [a-z][a-z0-9]{0,31};
  if (i >= n || !isAlpha(s[i])) return 0;
  size_t j = i;
  while (j < n && j - i < 33 && (isAlpha(s[j]) || isDigit(s[j]))) j++;
  const size_t len = j - i;
  if (len > 32 || j >= n || s[j] != ';') return 0;
  char name[33];
  for (size_t k = 0; k < len; k++) name[k] = lower(s[i + k]);
  name[len] = '\0';
  for (const Entity& e : kEntities) {
    if (std::strcmp(e.name, name) == 0) {
      putUtf8(out, e.cp);
      return j + 1 - amp;
    }
  }
  out.append(s.data() + amp, j + 1 - amp);  // unknown: kept as written
  return j + 1 - amp;
}

bool reservedName(std::string_view s) {
  const size_t dot = s.find('.');
  const std::string_view head = dot == std::string_view::npos ? s : s.substr(0, dot);
  char buf[5] = {0};
  if (head.size() < 3 || head.size() > 4) return false;
  for (size_t k = 0; k < head.size(); k++) buf[k] = lower(head[k]);
  const std::string_view h(buf, head.size());
  if (h == "con" || h == "prn" || h == "aux" || h == "nul") return true;
  if (h.size() == 4 && (h.substr(0, 3) == "com" || h.substr(0, 3) == "lpt") && h[3] >= '1' && h[3] <= '9') return true;
  return false;
}

}  // namespace

bool isJsSpace(uint32_t cp) {
  return cp == 0x09 || cp == 0x0a || cp == 0x0b || cp == 0x0c || cp == 0x0d || cp == 0x20 || cp == 0xa0 ||
         cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200a) || cp == 0x2028 || cp == 0x2029 || cp == 0x202f ||
         cp == 0x205f || cp == 0x3000 || cp == 0xfeff;
}

void appendUtf8(Str& out, uint32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
  } else {
    out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
  }
}

uint32_t nextCodePoint(std::string_view s, size_t& i) {
  const auto b = static_cast<uint8_t>(s[i]);
  if (b < 0x80) {
    i++;
    return b;
  }
  size_t len = 0;
  uint32_t cp = 0;
  if ((b & 0xe0) == 0xc0) {
    len = 2;
    cp = b & 0x1f;
  } else if ((b & 0xf0) == 0xe0) {
    len = 3;
    cp = b & 0x0f;
  } else if ((b & 0xf8) == 0xf0) {
    len = 4;
    cp = b & 0x07;
  } else {
    i++;
    return 0xfffd;
  }
  if (i + len > s.size()) {
    i++;
    return 0xfffd;
  }
  for (size_t k = 1; k < len; k++) {
    const auto c = static_cast<uint8_t>(s[i + k]);
    if ((c & 0xc0) != 0x80) {
      i++;
      return 0xfffd;
    }
    cp = (cp << 6) | (c & 0x3f);
  }
  i += len;
  return cp;
}

Str clean(std::string_view s) {
  Str out;
  out.reserve(s.size());
  bool space = false;
  for (const char c : s) {
    if (isAsciiSpace(c)) {
      space = true;
      continue;
    }
    if (space && !out.empty()) out.push_back(' ');
    space = false;
    out.push_back(c);
  }
  return out;
}

Str fold(std::string_view s) {
  Str out(s.data(), s.size());
  for (char& c : out) c = lower(c);
  return out;
}

std::string_view jsTrim(std::string_view s) {
  size_t start = 0;
  while (start < s.size()) {
    size_t next = start;
    if (!isJsSpace(nextCodePoint(s, next))) break;
    start = next;
  }
  size_t end = s.size();
  while (end > start) {
    // Step back one UTF-8 character.
    size_t back = end - 1;
    while (back > start && (static_cast<uint8_t>(s[back]) & 0xc0) == 0x80) back--;
    size_t probe = back;
    if (!isJsSpace(nextCodePoint(s, probe))) break;
    end = back;
  }
  return s.substr(start, end - start);
}

Str utf8Cut(std::string_view s, size_t maxBytes) {
  size_t i = 0;
  size_t keep = 0;
  while (i < s.size()) {
    size_t next = i;
    nextCodePoint(s, next);
    if (next > maxBytes) break;
    i = next;
    keep = i;
  }
  return Str(s.data(), keep);
}

size_t utf16Length(std::string_view s) {
  size_t units = 0;
  size_t i = 0;
  while (i < s.size()) units += nextCodePoint(s, i) >= 0x10000 ? 2 : 1;
  return units;
}

void appendEscapedXml(Str& out, std::string_view s) {
  for (size_t i = 0; i < s.size(); i++) {
    const char c = s[i];
    switch (c) {
      case '&':
        out.append("&amp;");
        continue;
      case '<':
        out.append("&lt;");
        continue;
      case '>':
        out.append("&gt;");
        continue;
      case '"':
        out.append("&quot;");
        continue;
      case '\'':
        out.append("&apos;");
        continue;
      default:
        break;
    }
    const auto b = static_cast<uint8_t>(c);
    if (b < 0x20 && b != 0x09 && b != 0x0a && b != 0x0d) continue;
    // U+FFFE and U+FFFF (EF BF BE / EF BF BF).
    if (b == 0xef && i + 2 < s.size() && static_cast<uint8_t>(s[i + 1]) == 0xbf &&
        (static_cast<uint8_t>(s[i + 2]) == 0xbe || static_cast<uint8_t>(s[i + 2]) == 0xbf)) {
      i += 2;
      continue;
    }
    out.push_back(c);
  }
}

Str escapeXml(std::string_view s) {
  Str out;
  out.reserve(s.size());
  appendEscapedXml(out, s);
  return out;
}

Str decodeEntities(std::string_view s) {
  Str out;
  out.reserve(s.size());
  appendDecodedEntities(out, s);
  return out;
}

template <typename Out>
void decodeEntitiesTo(Out& out, std::string_view s) {
  size_t i = 0;
  while (i < s.size()) {
    const size_t amp = s.find('&', i);
    if (amp == std::string_view::npos) {
      out.append(s.data() + i, s.size() - i);
      break;
    }
    out.append(s.data() + i, amp - i);
    const size_t used = matchEntity(s, amp, out);
    if (used == 0) {
      out.push_back('&');
      i = amp + 1;
    } else {
      i = amp + used;
    }
  }
}

template void decodeEntitiesTo<Str>(Str&, std::string_view);
template void decodeEntitiesTo<PoolSink>(PoolSink&, std::string_view);
template void decodeEntitiesTo<CountSink>(CountSink&, std::string_view);

void appendDecodedEntities(Str& out, std::string_view s) { decodeEntitiesTo(out, s); }

Str safeName(std::string_view name, size_t maxBytes) {
  Str spaced(name.data(), name.size());
  for (char& c : spaced) {
    const auto b = static_cast<uint8_t>(c);
    if (b < 0x20 || b == 0x7f || c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' ||
        c == '>' || c == '|') {
      c = ' ';
    }
  }
  Str s = utf8Cut(clean(spaced), maxBytes);
  size_t start = 0;
  while (start < s.size() && (s[start] == '.' || s[start] == ' ')) start++;
  size_t end = s.size();
  while (end > start && (s[end - 1] == '.' || s[end - 1] == ' ')) end--;
  s = s.substr(start, end - start);
  if (s.empty()) s = "Untitled";
  if (reservedName(s)) {
    s.insert(s.begin(), '_');
    if (s.size() > maxBytes) {
      s = utf8Cut(s, maxBytes);
      while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back();
    }
  }
  return s;
}

Str cleanCut(std::string_view s, size_t maxBytes) {
  Str out;
  bool pending = false;
  for (const char c : s) {
    if (c == '\t' || c == '\n' || c == '\f' || c == '\r' || c == ' ') {
      pending = !out.empty();
      continue;
    }
    if (out.size() > maxBytes + 4) break;  // the cut is known
    if (pending) out.push_back(' ');
    pending = false;
    out.push_back(c);
  }
  return out.size() > maxBytes ? utf8Cut(out, maxBytes) : out;
}

bool headroom() {
  void* probe = pim::psramTryAlloc(64 * 1024);
  if (probe == nullptr) return false;
  pim::psramFree(probe);
  return true;
}

bool tryReserve(Str& s, size_t n) {
  if (n <= s.capacity()) return true;
  // Probe for the block first: Str's allocator aborts when PSRAM is short.
  void* probe = pim::psramTryAlloc(n + 1);
  if (probe == nullptr) return false;
  pim::psramFree(probe);
  s.reserve(n);
  return true;
}

namespace {

// escapeXml()'s output for one character (a whole UTF-8 sequence).
size_t escapedCharLength(std::string_view ch) {
  switch (ch[0]) {
    case '&':
      return 5;
    case '<':
    case '>':
      return 4;
    case '"':
    case '\'':
      return 6;
    default:
      break;
  }
  const auto b = static_cast<uint8_t>(ch[0]);
  if (b < 0x20 && b != 0x09 && b != 0x0a && b != 0x0d) return 0;
  if (ch.size() == 3 && b == 0xef && static_cast<uint8_t>(ch[1]) == 0xbf &&
      (static_cast<uint8_t>(ch[2]) == 0xbe || static_cast<uint8_t>(ch[2]) == 0xbf)) {
    return 0;
  }
  return ch.size();
}

}  // namespace

size_t escapedLength(std::string_view s) {
  size_t n = 0;
  size_t i = 0;
  while (i < s.size()) {
    size_t next = i;
    nextCodePoint(s, next);
    n += escapedCharLength(s.substr(i, next - i));
    i = next;
  }
  return n;
}

bool CappedWriter::open(size_t openBytes, size_t closeBytes) {
  if (isFull) return false;
  if (openBytes + closeBytes > cap - bytes) {
    isFull = true;
    return false;
  }
  bytes += openBytes + closeBytes;
  return true;
}

void CappedWriter::text(std::string_view s) {
  if (isFull) return;
  const size_t n = escapedLength(s);
  if (n <= cap - bytes) {
    bytes += n;
    appendEscapedXml(out, s);
    return;
  }
  // Whole characters while they fit.
  size_t i = 0;
  while (i < s.size()) {
    size_t next = i;
    nextCodePoint(s, next);
    const std::string_view ch = s.substr(i, next - i);
    const size_t cn = escapedCharLength(ch);
    if (cn > cap - bytes) break;
    bytes += cn;
    appendEscapedXml(out, ch);
    i = next;
  }
  isFull = true;
}

Str escapeCapped(std::string_view s, size_t cap) {
  Str out;
  const size_t n = escapedLength(s);
  if (!tryReserve(out, n < cap ? n : cap)) return out;
  CappedWriter w(out, cap);
  w.text(s);
  return out;
}

}  // namespace news

#endif
