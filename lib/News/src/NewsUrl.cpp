#if !defined(ARDUINO) || CROSSPDA_NEWS

// resolveUrl(): news-core.js uses `new URL(href, base).href`, so this follows
// the WHATWG URL parser for the cases feeds use. Not covered: international
// host names (IDNA) and IPv4 number forms such as "127.1", which keep the
// cleaned text unchanged instead.

#include <cstdio>

#include "NewsFeed.h"

namespace news {

namespace {

struct Url {
  Str scheme;  // lower case, without ':'
  bool special = false;
  bool hasAuthority = false;
  Str userinfo;  // encoded, without '@'
  Str host;
  Str port;  // empty: default or none
  bool opaque = false;
  Str opaquePath;
  Vec<Str> path;
  bool hasQuery = false;
  Str query;
  bool hasFragment = false;
  Str fragment;
};

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
bool isAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

bool isSpecial(std::string_view s) {
  return s == "http" || s == "https" || s == "ws" || s == "wss" || s == "ftp" || s == "file";
}
const char* defaultPort(std::string_view s) {
  if (s == "http" || s == "ws") return "80";
  if (s == "https" || s == "wss") return "443";
  if (s == "ftp") return "21";
  return nullptr;
}

enum class Set : uint8_t { C0, Fragment, Query, SpecialQuery, Path, Userinfo };

bool inSet(Set set, uint8_t b) {
  if (b < 0x20 || b > 0x7e) return true;
  switch (set) {
    case Set::C0:
      return false;
    case Set::Fragment:
      return b == ' ' || b == '"' || b == '<' || b == '>' || b == '`';
    case Set::Query:
      return b == ' ' || b == '"' || b == '#' || b == '<' || b == '>';
    case Set::SpecialQuery:
      return b == ' ' || b == '"' || b == '#' || b == '<' || b == '>' || b == '\'';
    case Set::Path:
      return b == ' ' || b == '"' || b == '#' || b == '<' || b == '>' || b == '?' || b == '`' || b == '{' || b == '}';
    case Set::Userinfo:
      return b == ' ' || b == '"' || b == '#' || b == '<' || b == '>' || b == '?' || b == '`' || b == '{' || b == '}' ||
             b == '/' || b == ':' || b == ';' || b == '=' || b == '@' || b == '[' || b == '\\' || b == ']' ||
             b == '^' || b == '|';
  }
  return false;
}

void encodeInto(Str& out, std::string_view s, Set set) {
  static const char* hex = "0123456789ABCDEF";
  for (const char c : s) {
    const auto b = static_cast<uint8_t>(c);
    if (inSet(set, b)) {
      out.push_back('%');
      out.push_back(hex[b >> 4]);
      out.push_back(hex[b & 15]);
    } else {
      out.push_back(c);
    }
  }
}

bool isSingleDot(std::string_view s) {
  return s == "." || (s.size() == 3 && s[0] == '%' && s[1] == '2' && lower(s[2]) == 'e');
}
bool isDoubleDot(std::string_view s) {
  if (s == "..") return true;
  Str f = fold(s);
  return f == ".%2e" || f == "%2e." || f == "%2e%2e";
}

int hexValue(char c) {
  if (isDigit(c)) return c - '0';
  const char l = lower(c);
  return l >= 'a' && l <= 'f' ? l - 'a' + 10 : -1;
}

// The WHATWG IPv4 number parser: decimal, 0x hex or 0 octal; false when
// it isn't a number.
bool ipv4Number(std::string_view s, uint64_t& value) {
  if (s.empty()) return false;
  unsigned radix = 10;
  if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
    s.remove_prefix(2);
    radix = 16;
  } else if (s.size() >= 2 && s[0] == '0') {
    s.remove_prefix(1);
    radix = 8;
  }
  value = 0;
  for (const char c : s) {
    const int d = hexValue(c);
    if (d < 0 || static_cast<unsigned>(d) >= radix) return false;
    value = value * radix + static_cast<unsigned>(d);
    if (value > 0xffffffffffULL) value = 0xffffffffffULL;  // already too large; stop growing
  }
  return true;
}

Vec<std::string_view> splitDots(std::string_view host) {
  Vec<std::string_view> parts;
  size_t start = 0;
  while (true) {
    const size_t dot = host.find('.', start);
    parts.push_back(host.substr(start, dot == std::string_view::npos ? std::string_view::npos : dot - start));
    if (dot == std::string_view::npos) break;
    start = dot + 1;
  }
  return parts;
}

// The host's last label is a number, so it must be an IPv4 address.
bool endsInNumber(const Str& host) {
  Vec<std::string_view> parts = splitDots(std::string_view(host.data(), host.size()));
  if (parts.back().empty()) {
    if (parts.size() == 1) return false;
    parts.pop_back();
  }
  const std::string_view last = parts.back();
  bool digits = !last.empty();
  for (const char c : last) digits = digits && isDigit(c);
  uint64_t v = 0;
  return digits || ipv4Number(last, v);
}

// Rewrites `host` as a dotted IPv4 address ("1.2.3" is 1.2.0.3).
bool parseIpv4(Str& host) {
  Vec<std::string_view> parts = splitDots(std::string_view(host.data(), host.size()));
  if (parts.back().empty() && parts.size() > 1) parts.pop_back();
  if (parts.size() > 4) return false;
  uint64_t numbers[4] = {0, 0, 0, 0};
  for (size_t k = 0; k < parts.size(); k++) {
    if (!ipv4Number(parts[k], numbers[k])) return false;
    if (k + 1 < parts.size() && numbers[k] > 255) return false;
  }
  const size_t n = parts.size();
  if (numbers[n - 1] >= (1ULL << (8 * (5 - n)))) return false;
  uint64_t address = numbers[n - 1];
  for (size_t k = 0; k + 1 < n; k++) address += numbers[k] << (8 * (3 - k));
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", static_cast<unsigned>(address >> 24 & 255),
                static_cast<unsigned>(address >> 16 & 255), static_cast<unsigned>(address >> 8 & 255),
                static_cast<unsigned>(address & 255));
  host = buf;
  return true;
}

// The host of a special URL: percent-decoded, lower case, ASCII only.
// Simple lower-casing for IDNA: ASCII, Latin-1, Latin Extended-A, Greek and
// Cyrillic capitals, and full-width ASCII to ASCII. Unicode's full UTS 46
// mapping and NFC are not applied.
uint32_t idnaMap(uint32_t cp) {
  if (cp >= 'A' && cp <= 'Z') return cp + 32;
  if (cp >= 0xff01 && cp <= 0xff5e) return idnaMap(cp - 0xff01 + 0x21);
  if (cp == 0x3002 || cp == 0xff0e || cp == 0xff61) return '.';
  if (cp >= 0xc0 && cp <= 0xde && cp != 0xd7) return cp + 32;
  if ((cp >= 0x100 && cp <= 0x137) || (cp >= 0x14a && cp <= 0x177)) return cp | 1;
  if ((cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17e)) return cp % 2 ? cp + 1 : cp;
  if (cp == 0x178) return 0xff;
  if (cp == 0x17f) return 's';
  if (cp >= 0x391 && cp <= 0x3a9 && cp != 0x3a2) return cp + 32;
  if (cp >= 0x410 && cp <= 0x42f) return cp + 32;
  if (cp >= 0x400 && cp <= 0x40f) return cp + 0x50;
  return cp;
}

// RFC 3492 punycode of one label's code points.
bool punycode(const uint32_t* cps, size_t n, Str& out) {
  constexpr uint32_t kBase = 36, kTMin = 1, kTMax = 26, kSkew = 38, kDamp = 700;
  auto digitChar = [](uint32_t d) { return static_cast<char>(d < 26 ? 'a' + d : '0' + d - 26); };
  auto adapt = [&](uint32_t delta, uint32_t points, bool first) {
    delta = first ? delta / kDamp : delta / 2;
    delta += delta / points;
    uint32_t k = 0;
    while (delta > ((kBase - kTMin) * kTMax) / 2) {
      delta /= kBase - kTMin;
      k += kBase;
    }
    return k + (kBase - kTMin + 1) * delta / (delta + kSkew);
  };
  size_t basic = 0;
  for (size_t k = 0; k < n; k++) {
    if (cps[k] < 0x80) {
      out.push_back(static_cast<char>(cps[k]));
      basic++;
    }
  }
  if (basic) out.push_back('-');
  uint32_t next = 0x80, delta = 0, bias = 72;
  size_t handled = basic;
  while (handled < n) {
    uint32_t m = 0xffffffffu;
    for (size_t k = 0; k < n; k++) {
      if (cps[k] >= next && cps[k] < m) m = cps[k];
    }
    if ((m - next) > (0xffffffffu - delta) / (handled + 1)) return false;
    delta += (m - next) * static_cast<uint32_t>(handled + 1);
    next = m;
    for (size_t k = 0; k < n; k++) {
      if (cps[k] < next && ++delta == 0) return false;
      if (cps[k] != next) continue;
      uint32_t q = delta;
      for (uint32_t t = kBase;; t += kBase) {
        const uint32_t th = t <= bias ? kTMin : (t >= bias + kTMax ? kTMax : t - bias);
        if (q < th) break;
        out.push_back(digitChar(th + (q - th) % (kBase - th)));
        q = (q - th) / (kBase - th);
      }
      out.push_back(digitChar(q));
      bias = adapt(delta, static_cast<uint32_t>(handled + 1), handled == basic);
      delta = 0;
      handled++;
    }
    delta++;
    next++;
  }
  return true;
}

// Domain to ASCII for a host with non-ASCII bytes (valid UTF-8 required):
// mapped as idnaMap() says, then each label with non-ASCII code points
// becomes "xn--" + punycode.
bool hostToAscii(std::string_view host, Str& out) {
  out.clear();
  uint32_t label[128];
  size_t n = 0;
  bool wide = false;
  auto flush = [&]() {
    if (!wide) {
      for (size_t k = 0; k < n; k++) out.push_back(static_cast<char>(label[k]));
    } else {
      out.append("xn--");
      if (!punycode(label, n, out)) return false;
    }
    n = 0;
    wide = false;
    return true;
  };
  size_t i = 0;
  while (i < host.size()) {
    const auto b = static_cast<uint8_t>(host[i]);
    size_t len = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : (b >> 3) == 30 ? 4 : 0;
    if (len == 0 || i + len > host.size()) return false;
    uint32_t cp = len == 1 ? b : b & (0xff >> (len + 1));
    for (size_t k = 1; k < len; k++) {
      const auto c = static_cast<uint8_t>(host[i + k]);
      if ((c & 0xc0) != 0x80) return false;
      cp = (cp << 6) | (c & 0x3f);
    }
    // Overlong forms, surrogates and out-of-range values are not UTF-8.
    constexpr uint32_t kMin[5] = {0, 0, 0x80, 0x800, 0x10000};
    if (cp < kMin[len] || (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return false;
    i += len;
    if (cp == 0x130) {  // İ maps to i and a combining dot
      if (n + 2 > sizeof(label) / sizeof(label[0])) return false;
      label[n++] = 'i';
      label[n++] = 0x307;
      wide = true;
      continue;
    }
    cp = idnaMap(cp);
    if (cp == '.') {
      if (!flush()) return false;
      out.push_back('.');
      continue;
    }
    if (n == sizeof(label) / sizeof(label[0])) return false;
    label[n++] = cp;
    wide = wide || cp >= 0x80;
  }
  return flush();
}

bool parseHost(std::string_view in, Str& out) {
  if (in.empty()) return false;
  if (in[0] == '[') {
    if (in.back() != ']') return false;
    out = fold(in);
    return true;
  }
  Str decoded;
  for (size_t i = 0; i < in.size(); i++) {
    if (in[i] == '%' && i + 2 < in.size() + 0 && i + 2 <= in.size() - 1 + 0 && hexValue(in[i + 1]) >= 0 &&
        hexValue(in[i + 2]) >= 0) {
      decoded.push_back(static_cast<char>(hexValue(in[i + 1]) * 16 + hexValue(in[i + 2])));
      i += 2;
    } else {
      decoded.push_back(in[i]);
    }
  }
  for (const char c : decoded) {
    if (static_cast<uint8_t>(c) >= 0x80) {
      Str ascii;
      if (!hostToAscii(std::string_view(decoded.data(), decoded.size()), ascii)) return false;
      decoded = ascii;
      break;
    }
  }
  for (const char c : decoded) {
    const auto b = static_cast<uint8_t>(c);
    if (b < 0x21 || b == 0x7f || c == '#' || c == '%' || c == '/' || c == ':' || c == '<' || c == '>' || c == '?' ||
        c == '@' || c == '[' || c == '\\' || c == ']' || c == '^' || c == '|') {
      return false;
    }
  }
  out = fold(decoded);
  if (out.empty()) return false;
  if (endsInNumber(out)) return parseIpv4(out);
  return true;
}

// Pushes the path segments of `in` (already without query and fragment).
void parsePath(std::string_view in, bool special, Vec<Str>& path) {
  size_t start = 0;
  // A path starting with a separator is absolute; the caller cleared `path`.
  if (!in.empty() && (in[0] == '/' || (special && in[0] == '\\'))) start = 1;
  while (true) {
    size_t end = start;
    while (end < in.size() && !(in[end] == '/' || (special && in[end] == '\\'))) end++;
    const std::string_view seg = in.substr(start, end - start);
    const bool last = end >= in.size();
    if (isDoubleDot(seg)) {
      if (!path.empty()) path.pop_back();
      if (last) path.emplace_back();
    } else if (isSingleDot(seg)) {
      if (last) path.emplace_back();
    } else {
      Str enc;
      encodeInto(enc, seg, Set::Path);
      path.push_back(enc);
    }
    if (last) break;
    start = end + 1;
  }
}

// Splits off the query and fragment of `rest` into `u`; returns the part before.
std::string_view splitTail(std::string_view rest, Url& u) {
  const size_t hash = rest.find('#');
  if (hash != std::string_view::npos) {
    u.hasFragment = true;
    u.fragment.clear();
    encodeInto(u.fragment, rest.substr(hash + 1), Set::Fragment);
    rest = rest.substr(0, hash);
  } else {
    u.hasFragment = false;
    u.fragment.clear();
  }
  const size_t q = rest.find('?');
  if (q != std::string_view::npos) {
    u.hasQuery = true;
    u.query.clear();
    encodeInto(u.query, rest.substr(q + 1), u.special ? Set::SpecialQuery : Set::Query);
    rest = rest.substr(0, q);
  }
  return rest;
}

// "//authority/path?query#fragment" style remainder for a special scheme,
// with leading slashes already skipped.
bool parseAuthorityAndRest(std::string_view rest, Url& u) {
  size_t end = 0;
  while (end < rest.size() && rest[end] != '/' && rest[end] != '\\' && rest[end] != '?' && rest[end] != '#') end++;
  std::string_view authority = rest.substr(0, end);
  const size_t at = authority.rfind('@');
  u.userinfo.clear();
  if (at != std::string_view::npos) {
    const std::string_view info = authority.substr(0, at);
    const size_t colon = info.find(':');
    encodeInto(u.userinfo, info.substr(0, colon), Set::Userinfo);
    if (colon != std::string_view::npos && colon + 1 < info.size()) {
      u.userinfo.push_back(':');
      encodeInto(u.userinfo, info.substr(colon + 1), Set::Userinfo);
    }
    authority = authority.substr(at + 1);
  }
  // Port: after the last ':' outside brackets.
  std::string_view hostPart = authority;
  u.port.clear();
  const size_t close = authority.rfind(']');
  const size_t colon = authority.rfind(':');
  if (colon != std::string_view::npos && (close == std::string_view::npos || colon > close)) {
    const std::string_view port = authority.substr(colon + 1);
    hostPart = authority.substr(0, colon);
    for (const char c : port) {
      if (!isDigit(c)) return false;
    }
    if (!port.empty()) {
      unsigned long value = 0;
      for (const char c : port) {
        value = value * 10 + static_cast<unsigned long>(c - '0');
        if (value > 65535) return false;
      }
      char buf[8];
      std::snprintf(buf, sizeof(buf), "%lu", value);
      const char* def = defaultPort(std::string_view(u.scheme.data(), u.scheme.size()));
      if (!def || Str(buf) != def) u.port = buf;
    }
  }
  if (!parseHost(hostPart, u.host)) {
    if (!(u.scheme == "file" && hostPart.empty())) return false;
    u.host.clear();
  }
  if (u.scheme == "file" && u.host == "localhost") u.host.clear();
  u.hasAuthority = true;
  u.hasQuery = false;
  u.query.clear();
  std::string_view tail = splitTail(rest.substr(end), u);
  u.path.clear();
  parsePath(tail.empty() ? std::string_view("/") : tail, true, u.path);
  return true;
}

// The length of the scheme before ':' at the start of `in`; 0 when none.
size_t schemeLength(std::string_view in) {
  if (in.empty() || !isAlpha(in[0])) return 0;
  size_t k = 0;
  while (k < in.size() && (isAlpha(in[k]) || isDigit(in[k]) || in[k] == '+' || in[k] == '-' || in[k] == '.')) k++;
  return k < in.size() && in[k] == ':' ? k : 0;
}

// The path of a non-special URL: only '/' separates segments.
void parseNonSpecialPath(std::string_view in, Vec<Str>& path) {
  path.clear();
  if (in.empty()) return;
  parsePath(in, false, path);
}

// "foo://host/path" for a scheme other than http(s) and the like: the host
// is opaque, percent-encoded rather than lower-cased.
bool parseOpaqueAuthority(std::string_view rest, Url& u) {
  size_t end = 0;
  while (end < rest.size() && rest[end] != '/' && rest[end] != '?' && rest[end] != '#') end++;
  std::string_view authority = rest.substr(0, end);
  const size_t at = authority.rfind('@');
  if (at != std::string_view::npos) {
    const std::string_view info = authority.substr(0, at);
    const size_t colon = info.find(':');
    encodeInto(u.userinfo, info.substr(0, colon), Set::Userinfo);
    if (colon != std::string_view::npos && colon + 1 < info.size()) {
      u.userinfo.push_back(':');
      encodeInto(u.userinfo, info.substr(colon + 1), Set::Userinfo);
    }
    authority = authority.substr(at + 1);
  }
  std::string_view host = authority;
  const size_t close = authority.rfind(']');
  const size_t colon = authority.rfind(':');
  if (colon != std::string_view::npos && (close == std::string_view::npos || colon > close)) {
    const std::string_view port = authority.substr(colon + 1);
    host = authority.substr(0, colon);
    unsigned long value = 0;
    for (const char c : port) {
      if (!isDigit(c)) return false;
      value = value * 10 + static_cast<unsigned long>(c - '0');
      if (value > 65535) return false;
    }
    if (!port.empty()) {
      char buf[8];
      std::snprintf(buf, sizeof(buf), "%lu", value);
      u.port = buf;
    }
  }
  if (!host.empty() && host[0] == '[') {
    if (host.back() != ']') return false;
    u.host = fold(host);
  } else {
    for (const char c : host) {
      if (c == '\0' || c == '\t' || c == '\n' || c == '\r' || c == ' ' || c == '#' || c == '/' || c == ':' ||
          c == '<' || c == '>' || c == '?' || c == '@' || c == '[' || c == '\\' || c == ']' || c == '^' || c == '|') {
        return false;
      }
    }
    encodeInto(u.host, host, Set::C0);
  }
  u.hasAuthority = true;
  parseNonSpecialPath(splitTail(rest.substr(end), u), u.path);
  return true;
}

// An absolute URL; false when `in` has no scheme or doesn't parse.
bool parseAbsolute(std::string_view in, Url& u) {
  const size_t k = schemeLength(in);
  if (k == 0) return false;
  u = Url{};
  u.scheme = fold(in.substr(0, k));
  u.special = isSpecial(std::string_view(u.scheme.data(), u.scheme.size()));
  std::string_view rest = in.substr(k + 1);
  if (u.special) {
    size_t s = 0;
    while (s < rest.size() && (rest[s] == '/' || rest[s] == '\\')) s++;
    return parseAuthorityAndRest(rest.substr(s), u);
  }
  if (rest.substr(0, 2) == "//") return parseOpaqueAuthority(rest.substr(2), u);
  if (!rest.empty() && rest[0] == '/') {
    parseNonSpecialPath(splitTail(rest, u), u.path);
    return true;
  }
  // Otherwise an opaque path ("mailto:x"), kept mostly as written.
  u.opaque = true;
  const std::string_view head = splitTail(rest, u);
  encodeInto(u.opaquePath, head, Set::C0);
  return true;
}

Str serializeUrl(const Url& u) {
  Str out = u.scheme;
  out.push_back(':');
  if (u.opaque) {
    out.append(u.opaquePath);
  } else {
    if (u.hasAuthority) {
      out.append("//");
      if (!u.userinfo.empty()) {
        out.append(u.userinfo);
        out.push_back('@');
      }
      out.append(u.host);
      if (!u.port.empty()) {
        out.push_back(':');
        out.append(u.port);
      }
    }
    for (const Str& seg : u.path) {
      out.push_back('/');
      out.append(seg);
    }
    if (u.path.empty() && u.special) out.push_back('/');
  }
  if (u.hasQuery) {
    out.push_back('?');
    out.append(u.query);
  }
  if (u.hasFragment) {
    out.push_back('#');
    out.append(u.fragment);
  }
  return out;
}

bool resolve(std::string_view h, const Url& base, Url& u) {
  const size_t schemeLen = schemeLength(h);
  if (schemeLen) {
    const Str scheme = fold(h.substr(0, schemeLen));
    const std::string_view rest = h.substr(schemeLen + 1);
    // "http:foo" against an http base is relative; anything else with a
    // scheme stands alone, and fails if it doesn't parse.
    const bool relative = isSpecial(std::string_view(scheme.data(), scheme.size())) && scheme == base.scheme &&
                          (rest.empty() || (rest[0] != '/' && rest[0] != '\\'));
    if (!relative) return parseAbsolute(h, u);
    h = rest;
  }
  if (base.opaque) {
    if (!h.empty() && h[0] == '#') {
      u = base;
      splitTail(h, u);
      return true;
    }
    return false;
  }
  u = base;
  const bool special = base.special;
  auto sep = [&](char c) { return c == '/' || (special && c == '\\'); };
  if (h.size() >= 2 && sep(h[0]) && sep(h[1])) {
    size_t s = 0;
    while (s < h.size() && sep(h[s])) s++;
    if (!special) s = 2;
    return parseAuthorityAndRest(h.substr(s), u);
  }
  if (!h.empty() && h[0] == '#') {
    splitTail(h, u);
    return true;
  }
  if (!h.empty() && h[0] == '?') {
    u.hasFragment = false;
    u.fragment.clear();
    splitTail(h, u);
    return true;
  }
  u.hasQuery = false;
  u.query.clear();
  u.hasFragment = false;
  u.fragment.clear();
  const std::string_view tail = splitTail(h, u);
  if (!tail.empty() && sep(tail[0])) {
    u.path.clear();
  } else if (!u.path.empty()) {
    u.path.pop_back();
  }
  if (tail.empty()) {
    // Only a query or fragment: the base path stays whole.
    u.path = base.path;
    return true;
  }
  parsePath(tail, special, u.path);
  return true;
}

}  // namespace

Str resolveUrl(std::string_view href, std::string_view base) {
  Str h = clean(href);
  if (h.empty()) return h;
  const std::string_view hv(h.data(), h.size());
  Url u;
  if (base.empty()) {
    return parseAbsolute(hv, u) ? serializeUrl(u) : h;
  }
  Url b;
  if (!parseAbsolute(base, b)) return h;
  if (!resolve(hv, b, u)) return h;
  return serializeUrl(u);
}

}  // namespace news

#endif
