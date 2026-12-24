#pragma once

// Text rules shared by the News plugin and the built-in app
// (plugins/news/FORMAT.md "Text rules", "Names"). Each function matches the
// function of the same name in plugins/news/news-core.js; strings are UTF-8.
#include <PimMemory.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace news {

// News text lives in PSRAM: a feed is up to 512 KB and a page 1 MB.
using Str = std::basic_string<char, std::char_traits<char>, pim::PsramAllocator<char>>;

constexpr size_t kFeedCap = 512 * 1024;  // raw bytes; the fetcher refuses more
constexpr size_t kPageCap = 1024 * 1024;
constexpr size_t kFolderMaxBytes = 80;
constexpr size_t kTitleMaxBytes = 64;
// Limits shared with news-core.js (FORMAT.md "Limits"), so a hostile feed or
// page stays within PSRAM and both sides still read it the same way.
constexpr size_t kMaxItems = 200;
constexpr size_t kFieldMaxBytes = 2048;
constexpr size_t kItemsHtmlCap = 1024 * 1024;
constexpr size_t kOutputCap = 512 * 1024;
constexpr size_t kFallbackMaxBytes = 65536;

// Outcome of work that can run out of PSRAM.
enum class Result : uint8_t { Ok, Invalid, NoMemory };

// Reserves `n` bytes in `s`, or returns false (and leaves `s` as it was)
// when PSRAM has no block that big: string growth would abort instead.
bool tryReserve(Str& s, size_t n);

// Writes markup into `out` up to `cap` bytes, as news-core.js CappedWriter:
// an opening tag goes in only if it and its closing tag fit (the closing
// tag's bytes are counted at once); text goes in, escaped, one character at
// a time while it fits. After the first refusal nothing more is written
// except the closing tags already counted, so `out` never passes `cap`.
class CappedWriter {
 public:
  CappedWriter(Str& out, size_t cap) : out(out), cap(cap) {}
  // Counts a tag pair of these lengths; false (and full) when it won't fit.
  bool open(size_t openBytes, size_t closeBytes);
  void text(std::string_view s);
  bool full() const { return isFull; }
  Str& out;

 private:
  size_t cap;
  size_t bytes = 0;
  bool isFull = false;
};

// ASCII whitespace (tab, LF, FF, CR, space) runs become one space; the
// leading and trailing space go.
Str clean(std::string_view s);
// utf8Cut(clean(s), maxBytes), reading only as much of `s` as it needs.
Str cleanCut(std::string_view s, size_t maxBytes);
// ASCII-only lower case, as FAT compares names.
Str fold(std::string_view s);
// JavaScript's String.prototype.trim(): Unicode white space and line ends.
std::string_view jsTrim(std::string_view s);
// Whole UTF-8 characters, at most `maxBytes` bytes.
Str utf8Cut(std::string_view s, size_t maxBytes);
// The length in UTF-16 code units, as JavaScript counts it.
size_t utf16Length(std::string_view s);
// & < > " ' escaped; the control characters XML 1.0 forbids removed.
// escapeXml(s) cut to `cap` bytes between characters.
Str escapeCapped(std::string_view s, size_t cap);
Str escapeXml(std::string_view s);
void appendEscapedXml(Str& out, std::string_view s);
// Numeric references and the named entities news-core.js knows.
Str decodeEntities(std::string_view s);
void appendDecodedEntities(Str& out, std::string_view s);
// A FAT-safe single path component of at most `maxBytes` (FORMAT.md "Names").
Str safeName(std::string_view name, size_t maxBytes = kFolderMaxBytes);
// Appends `cp` as UTF-8.
void appendUtf8(Str& out, uint32_t cp);
// Decodes one UTF-8 character at `i` and moves past it; invalid bytes give
// U+FFFD one byte at a time.
uint32_t nextCodePoint(std::string_view s, size_t& i);
// JavaScript's \s, for one code point.
bool isJsSpace(uint32_t cp);

}  // namespace news
