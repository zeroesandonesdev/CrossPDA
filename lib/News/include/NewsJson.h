#pragma once

// JSON as news-core.js reads and writes it (plugins/news/FORMAT.md): parsed
// with ArduinoJson into PSRAM, written back as JSON.stringify() writes it
// (key order, escapes, numbers), so a file the app rewrites is byte for byte
// what the plugin would write.
#include <ArduinoJson.h>

#include <algorithm>
#include <string_view>

#include "NewsMarkup.h"
#include "NewsText.h"

namespace news {

// ArduinoJson memory from psramTryAlloc: a document that doesn't fit fails
// with NoMemory instead of taking internal RAM. One shared, stateless
// instance.
ArduinoJson::Allocator* jsonAllocator();

// Deepest nesting read; JSON.parse has no limit, but deeper files are not
// ours and are refused rather than walked on a small task stack.
constexpr uint8_t kJsonNesting = 32;

// True when JSON.parse() would accept `text` (after a leading byte-order
// mark, which the plugin's text reads drop) and it nests at most
// kJsonNesting deep. Stricter than ArduinoJson, which also takes single
// quotes, unquoted keys and trailing text: the app must never rewrite a file
// the plugin calls invalid. Lone surrogate escapes and bad UTF-8 are refused
// too (JavaScript would keep them; the app leaves such a file alone).
bool strictJson(std::string_view text);
// `text` without a leading UTF-8 byte-order mark.
std::string_view withoutBom(std::string_view text);

std::string_view jsonView(JsonString s);
std::string_view jsonView(JsonVariantConst v);  // "" unless a string

// JavaScript's truthiness and String() for a parsed JSON value.
bool jsTruthy(JsonVariantConst v);
Str jsString(JsonVariantConst v);
// Number#toString(): the shortest digits that read back as `d`. Returns
// the length written into `buf`.
size_t formatJsNumber(double d, char (&buf)[32]);
// A parsed JSON number as JSON.parse() then Number#toString() give it.
size_t formatJsonNumber(JsonVariantConst v, char (&buf)[32]);
void appendJsNumber(Str& out, double d);
// `a < b` in UTF-16 code unit order, as JavaScript compares strings.
bool jsLess(std::string_view a, std::string_view b);
// A key JavaScript lists first, in numeric order ("0", "1", ... up to
// 2^32 - 2); false for any other key.
bool jsIndexKey(std::string_view key, uint32_t& index);

// JSON.stringify(value) (compact) or JSON.stringify(value, null, 2).
// Objects list integer-like keys first, as JavaScript does. With no `out`
// it only counts, so the caller can reserve the exact size first (string
// growth would abort when PSRAM runs out).
class JsonWriter {
 public:
  JsonWriter(Str* out, bool pretty) : out(out), pretty(pretty) {}
  size_t size() const { return count; }

  void value(JsonVariantConst v, int depth);
  void string(std::string_view s);
  void number(double d);
  void boolean(bool b) { put(b ? "true" : "false"); }
  // Object members: beginObject(), then key() and a value per member,
  // then endObject().
  void beginObject() { put('{'); }
  void key(std::string_view k, bool first, int depth);
  void endObject(bool empty, int depth);
  void beginArray() { put('['); }
  void element(bool first, int depth);
  void endArray(bool empty, int depth);

 private:
  void put(char c);
  void put(const char* s);
  void put(const char* s, size_t n);
  void newline(int depth);
  Str* out;
  bool pretty;
  size_t count = 0;
};

// Runs `write(writer)` twice: once counting, then into `out` after reserving
// the exact size. False when PSRAM has no room.
template <typename Write>
bool writeJson(Str& out, bool pretty, Write write) {
  JsonWriter counter(nullptr, pretty);
  write(counter);
  out.clear();
  if (!tryReserve(out, counter.size())) return false;
  JsonWriter writer(&out, pretty);
  write(writer);
  return true;
}

// Orders `count` keys as JavaScript lists an object's members: the
// integer-like ones first by value, then the rest as given. `order` gets
// the positions.
template <typename KeyAt>
void jsKeyOrder(size_t count, KeyAt keyAt, Vec<uint32_t>& order) {
  order.clear();
  order.reserve(count);
  for (size_t i = 0; i < count; i++) {
    uint32_t n;
    if (jsIndexKey(keyAt(i), n)) order.push_back(static_cast<uint32_t>(i));
  }
  std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
    uint32_t x = 0, y = 0;
    jsIndexKey(keyAt(a), x);
    jsIndexKey(keyAt(b), y);
    return x < y;
  });
  for (size_t i = 0; i < count; i++) {
    uint32_t n;
    if (!jsIndexKey(keyAt(i), n)) order.push_back(static_cast<uint32_t>(i));
  }
}

}  // namespace news
