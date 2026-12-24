#pragma once

// Helpers shared by the lib/News sources; not part of the API.
#include <PimMemory.h>

#include <cstdint>
#include <cstring>
#include <string_view>
#include <type_traits>

#include "NewsBuffer.h"
#include "NewsText.h"

namespace news {

// Room for the small strings and walk stacks that use the aborting
// allocator, checked after the big buffers are taken: true when a 64 KB
// block is still free.
bool headroom();

// Counts bytes instead of storing them, for sizing a buffer first.
struct CountSink {
  size_t n = 0;
  void push_back(char) { n++; }
  void append(const char*, size_t len) { n += len; }
};

template <typename Out>
void putUtf8(Out& out, uint32_t cp) {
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

// A char TryBuf as an output for the templates above; writes past its
// reserved size are dropped (callers reserve the bound first).
struct PoolSink {
  TryBuf<char>& buf;
  bool ok = true;
  void push_back(char c) { ok = buf.push(c) && ok; }
  void append(const char* s, size_t n) { ok = buf.append(s, n) && ok; }
};

// Entity decoding into any output (see decodeEntities()).
template <typename Out>
void decodeEntitiesTo(Out& out, std::string_view s);

// The UTF-8 bytes escapeXml() writes for `s`.
size_t escapedLength(std::string_view s);

inline char asciiLower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

// /^https?:\/\//i (defined in NewsStore.cpp).
bool isHttpUrl(std::string_view s);

}  // namespace news
