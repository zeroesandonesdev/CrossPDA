#if !defined(ARDUINO) || CROSSPDA_NEWS

#include "NewsJson.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace news {

namespace {

// Each block keeps its size in front: ArduinoJson needs reallocate.
class PsramJsonAllocator final : public ArduinoJson::Allocator {
 public:
  void* allocate(size_t size) override {
    auto* block = static_cast<uint8_t*>(pim::psramTryAlloc(size + kHeader));
    if (block == nullptr) return nullptr;
    std::memcpy(block, &size, sizeof(size));
    return block + kHeader;
  }
  void deallocate(void* pointer) override {
    if (pointer != nullptr) pim::psramFree(static_cast<uint8_t*>(pointer) - kHeader);
  }
  void* reallocate(void* pointer, size_t size) override {
    if (pointer == nullptr) return allocate(size);
    size_t old = 0;
    std::memcpy(&old, static_cast<uint8_t*>(pointer) - kHeader, sizeof(old));
    // Shrinking keeps the block (ArduinoJson's shrinkToFit expects success).
    if (size <= old) return pointer;
    void* moved = allocate(size);
    if (moved == nullptr) return nullptr;
    std::memcpy(moved, pointer, old);
    deallocate(pointer);
    return moved;
  }

 private:
  static constexpr size_t kHeader = sizeof(size_t) > 8 ? sizeof(size_t) : 8;
};

PsramJsonAllocator allocatorInstance;

}  // namespace

ArduinoJson::Allocator* jsonAllocator() { return &allocatorInstance; }

std::string_view withoutBom(std::string_view text) {
  if (text.substr(0, 3) == "\xef\xbb\xbf") text.remove_prefix(3);
  return text;
}

namespace {

class StrictJson {
 public:
  explicit StrictJson(std::string_view s) : s(s) {}

  bool run() {
    bool expectValue = true;
    while (true) {
      skipSpace();
      if (expectValue) {
        if (i >= s.size()) return false;
        const char c = s[i];
        if (c == '{' || c == '[') {
          if (depth >= kJsonNesting) return false;
          open[depth++] = c;
          i++;
          skipSpace();
          const char close = c == '{' ? '}' : ']';
          if (i < s.size() && s[i] == close) {
            i++;
            depth--;
            expectValue = false;
          } else if (c == '{' && !memberKey()) {
            return false;
          }
          continue;
        }
        if (!scalar()) return false;
        expectValue = false;
        continue;
      }
      if (depth == 0) return i == s.size();
      if (i >= s.size()) return false;
      const char top = open[depth - 1];
      const char c = s[i++];
      if (c == ',') {
        skipSpace();
        if (top == '{' && !memberKey()) return false;
        expectValue = true;
      } else if ((top == '{' && c == '}') || (top == '[' && c == ']')) {
        depth--;
      } else {
        return false;
      }
    }
  }

 private:
  void skipSpace() {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
  }
  // `"key"`, spaces, `:`.
  bool memberKey() {
    if (i >= s.size() || s[i] != '"' || !string()) return false;
    skipSpace();
    if (i >= s.size() || s[i] != ':') return false;
    i++;
    return true;
  }
  bool hex4(uint32_t& v) {
    if (i + 4 > s.size()) return false;
    v = 0;
    for (int k = 0; k < 4; k++) {
      const char c = s[i++];
      v <<= 4;
      if (c >= '0' && c <= '9') {
        v |= static_cast<uint32_t>(c - '0');
      } else if ((c | 0x20) >= 'a' && (c | 0x20) <= 'f') {
        v |= static_cast<uint32_t>((c | 0x20) - 'a' + 10);
      } else {
        return false;
      }
    }
    return true;
  }
  bool string() {
    i++;  // the opening quote
    while (i < s.size()) {
      const auto c = static_cast<uint8_t>(s[i]);
      if (c == '"') {
        i++;
        return true;
      }
      if (c < 0x20) return false;
      if (c == '\\') {
        if (++i >= s.size()) return false;
        const char e = s[i++];
        if (e == 'u') {
          uint32_t v;
          if (!hex4(v)) return false;
          if (v >= 0xdc00 && v <= 0xdfff) return false;  // a lone low surrogate
          if (v >= 0xd800 && v <= 0xdbff) {
            uint32_t low;
            if (i + 2 > s.size() || s[i] != '\\' || s[i + 1] != 'u') return false;
            i += 2;
            if (!hex4(low) || low < 0xdc00 || low > 0xdfff) return false;
          }
        } else if (e != '"' && e != '\\' && e != '/' && e != 'b' && e != 'f' && e != 'n' && e != 'r' && e != 't') {
          return false;
        }
        continue;
      }
      if (c < 0x80) {
        i++;
        continue;
      }
      const size_t start = i;
      if (nextCodePoint(s, i) == 0xfffd && s.substr(start, 3) != "\xef\xbf\xbd") return false;
    }
    return false;
  }
  bool digits() {
    const size_t start = i;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') i++;
    return i > start;
  }
  bool scalar() {
    const char c = s[i];
    if (c == '"') return string();
    for (const char* word : {"true", "false", "null"}) {
      const size_t len = std::strlen(word);
      if (s.substr(i, len) == word) {
        i += len;
        return true;
      }
    }
    if (c == '-') i++;
    if (i >= s.size()) return false;
    if (s[i] == '0') {
      i++;
    } else if (s[i] < '1' || s[i] > '9' || !digits()) {
      return false;
    }
    if (i < s.size() && s[i] == '.') {
      i++;
      if (!digits()) return false;
    }
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
      i++;
      if (i < s.size() && (s[i] == '+' || s[i] == '-')) i++;
      if (!digits()) return false;
    }
    return true;
  }

  std::string_view s;
  size_t i = 0;
  char open[kJsonNesting] = {};
  uint8_t depth = 0;
};

}  // namespace

bool strictJson(std::string_view text) { return StrictJson(withoutBom(text)).run(); }

std::string_view jsonView(JsonString s) {
  return s.c_str() ? std::string_view(s.c_str(), s.size()) : std::string_view();
}

std::string_view jsonView(JsonVariantConst v) { return v.is<JsonString>() ? jsonView(v.as<JsonString>()) : ""; }

bool jsTruthy(JsonVariantConst v) {
  if (v.isNull()) return false;
  if (v.is<bool>()) return v.as<bool>();
  if (v.is<JsonString>()) return v.as<JsonString>().size() > 0;
  if (v.is<double>()) {
    const double d = v.as<double>();
    return d != 0 && !std::isnan(d);
  }
  return true;  // objects and arrays
}

Str jsString(JsonVariantConst v) {
  Str out;
  if (v.isNull()) {
    out = "null";
  } else if (v.is<bool>()) {
    out = v.as<bool>() ? "true" : "false";
  } else if (v.is<JsonString>()) {
    const std::string_view s = jsonView(v);
    out.assign(s.data(), s.size());
  } else if (v.is<double>()) {
    char buf[32];
    out.append(buf, formatJsonNumber(v, buf));
  } else if (v.is<JsonArrayConst>()) {
    // Array#join(","): null elements are empty.
    bool first = true;
    for (JsonVariantConst e : v.as<JsonArrayConst>()) {
      if (!first) out.push_back(',');
      first = false;
      if (!e.isNull()) out.append(jsString(e));
    }
  } else {
    out = "[object Object]";
  }
  return out;
}

namespace {

// `single`: d is a float's value; the fewest digits that read back as that
// float (ArduinoJson keeps short decimals like 0.1 as floats).
size_t formatNumber(double d, char (&buf)[32], bool single) {
  if (std::isnan(d) || std::isinf(d)) {
    std::memcpy(buf, "null", 5);  // JSON.stringify; JSON input never holds them
    return 4;
  }
  size_t len = 0;
  if (d == 0) {
    buf[len++] = '0';  // -0 too
    buf[len] = '\0';
    return len;
  }
  if (d < 0) {
    buf[len++] = '-';
    d = -d;
  }
  // The fewest significant digits that read back as d (ECMA-262
  // Number::toString takes the closest such digits, as %.*e rounds).
  char sci[40];
  for (int precision = 1; precision <= 17; precision++) {
    std::snprintf(sci, sizeof(sci), "%.*e", precision - 1, d);
    if (single ? static_cast<double>(std::strtof(sci, nullptr)) == d : std::strtod(sci, nullptr) == d) break;
  }
  char digits[20];
  int k = 0;
  const char* p = sci;
  for (; *p != 'e'; p++) {
    if (*p >= '0' && *p <= '9') digits[k++] = *p;
  }
  const int n = std::atoi(p + 1) + 1;  // d = 0.<digits> * 10^n
  while (k > 1 && digits[k - 1] == '0') k--;
  const auto put = [&](char c) { buf[len++] = c; };
  if (k <= n && n <= 21) {
    for (int i = 0; i < k; i++) put(digits[i]);
    for (int i = k; i < n; i++) put('0');
  } else if (0 < n && n <= 21) {
    for (int i = 0; i < n; i++) put(digits[i]);
    put('.');
    for (int i = n; i < k; i++) put(digits[i]);
  } else if (-6 < n && n <= 0) {
    put('0');
    put('.');
    for (int i = 0; i < -n; i++) put('0');
    for (int i = 0; i < k; i++) put(digits[i]);
  } else {
    put(digits[0]);
    if (k > 1) {
      put('.');
      for (int i = 1; i < k; i++) put(digits[i]);
    }
    put('e');
    put(n - 1 < 0 ? '-' : '+');
    len += static_cast<size_t>(std::snprintf(buf + len, 32 - len, "%d", n - 1 < 0 ? 1 - n : n - 1));
  }
  buf[len] = '\0';
  return len;
}

}  // namespace

size_t formatJsNumber(double d, char (&buf)[32]) { return formatNumber(d, buf, false); }

size_t formatJsonNumber(JsonVariantConst v, char (&buf)[32]) {
  const double d = v.as<double>();
  if (!v.is<int64_t>() && !v.is<uint64_t>() && std::isfinite(d) && static_cast<double>(v.as<float>()) == d) {
    return formatNumber(d, buf, true);
  }
  return formatNumber(d, buf, false);
}

void appendJsNumber(Str& out, double d) {
  char buf[32];
  out.append(buf, formatJsNumber(d, buf));
}

bool jsLess(std::string_view a, std::string_view b) {
  size_t i = 0;
  size_t j = 0;
  // UTF-8 byte order equals code point order; UTF-16 differs only where a
  // surrogate pair (code points past U+FFFF) meets U+E000-U+FFFF.
  while (i < a.size() && j < b.size()) {
    if (a[i] == b[j]) {
      i++;
      j++;
      continue;
    }
    // Back up to the start of the differing characters.
    while (i > 0 && (static_cast<uint8_t>(a[i]) & 0xc0) == 0x80) i--;
    while (j > 0 && (static_cast<uint8_t>(b[j]) & 0xc0) == 0x80) j--;
    uint32_t x = nextCodePoint(a, i);
    uint32_t y = nextCodePoint(b, j);
    const auto unit = [](uint32_t cp) { return cp >= 0x10000 ? 0xd800 + ((cp - 0x10000) >> 10) : cp; };
    if (unit(x) != unit(y)) return unit(x) < unit(y);
    return x < y;  // same high surrogate: the low ones keep code point order
  }
  return a.size() - i < b.size() - j;
}

bool jsIndexKey(std::string_view key, uint32_t& index) {
  if (key.empty() || key.size() > 10 || (key[0] == '0' && key.size() > 1)) return false;
  uint64_t n = 0;
  for (char c : key) {
    if (c < '0' || c > '9') return false;
    n = n * 10 + static_cast<uint64_t>(c - '0');
  }
  if (n >= 0xffffffffULL) return false;
  index = static_cast<uint32_t>(n);
  return true;
}

void JsonWriter::put(char c) {
  count++;
  if (out) out->push_back(c);
}

void JsonWriter::put(const char* s) { put(s, std::strlen(s)); }

void JsonWriter::put(const char* s, size_t n) {
  count += n;
  if (out) out->append(s, n);
}

void JsonWriter::number(double d) {
  char buf[32];
  put(buf, formatJsNumber(d, buf));
}

void JsonWriter::newline(int depth) {
  if (!pretty) return;
  put('\n');
  for (int i = 0; i < depth; i++) put("  ", 2);
}

void JsonWriter::string(std::string_view s) {
  static const char hex[] = "0123456789abcdef";
  put('"');
  size_t run = 0;  // plain bytes not yet written
  for (size_t i = 0; i < s.size(); i++) {
    const auto c = static_cast<uint8_t>(s[i]);
    const char* esc = nullptr;
    switch (c) {
      case '"':
        esc = "\\\"";
        break;
      case '\\':
        esc = "\\\\";
        break;
      case '\b':
        esc = "\\b";
        break;
      case '\f':
        esc = "\\f";
        break;
      case '\n':
        esc = "\\n";
        break;
      case '\r':
        esc = "\\r";
        break;
      case '\t':
        esc = "\\t";
        break;
      default:
        if (c >= 0x20) {
          run++;
          continue;
        }
    }
    put(s.data() + i - run, run);
    run = 0;
    if (esc) {
      put(esc);
    } else {
      const char u[6] = {'\\', 'u', '0', '0', hex[c >> 4], hex[c & 15]};
      put(u, 6);
    }
  }
  put(s.data() + s.size() - run, run);
  put('"');
}

void JsonWriter::key(std::string_view k, bool first, int depth) {
  if (!first) put(',');
  newline(depth + 1);
  string(k);
  if (pretty) {
    put(": ", 2);
  } else {
    put(':');
  }
}

void JsonWriter::endObject(bool empty, int depth) {
  if (!empty) newline(depth);
  put('}');
}

void JsonWriter::element(bool first, int depth) {
  if (!first) put(',');
  newline(depth + 1);
}

void JsonWriter::endArray(bool empty, int depth) {
  if (!empty) newline(depth);
  put(']');
}

void JsonWriter::value(JsonVariantConst v, int depth) {
  if (v.isNull()) {
    put("null", 4);
  } else if (v.is<bool>()) {
    boolean(v.as<bool>());
  } else if (v.is<JsonString>()) {
    string(jsonView(v));
  } else if (v.is<double>()) {
    char buf[32];
    put(buf, formatJsonNumber(v, buf));
  } else if (v.is<JsonArrayConst>()) {
    beginArray();
    bool first = true;
    for (JsonVariantConst e : v.as<JsonArrayConst>()) {
      element(first, depth);
      value(e, depth + 1);
      first = false;
    }
    endArray(first, depth);
  } else {
    const JsonObjectConst obj = v.as<JsonObjectConst>();
    beginObject();
    bool indexKeys = false;
    size_t count = 0;
    for (JsonPairConst kv : obj) {
      uint32_t n;
      indexKeys = indexKeys || jsIndexKey(jsonView(kv.key()), n);
      count++;
    }
    if (!indexKeys) {
      bool first = true;
      for (JsonPairConst kv : obj) {
        key(jsonView(kv.key()), first, depth);
        value(kv.value(), depth + 1);
        first = false;
      }
    } else {
      Vec<JsonPairConst> pairs;
      pairs.reserve(count);
      for (JsonPairConst kv : obj) pairs.push_back(kv);
      Vec<uint32_t> order;
      jsKeyOrder(pairs.size(), [&](size_t i) { return jsonView(pairs[i].key()); }, order);
      for (size_t i = 0; i < order.size(); i++) {
        key(jsonView(pairs[order[i]].key()), i == 0, depth);
        value(pairs[order[i]].value(), depth + 1);
      }
    }
    endObject(count == 0, depth);
  }
}

}  // namespace news

#endif
