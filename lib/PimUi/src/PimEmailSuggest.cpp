#include "PimEmailSuggest.h"

#include <cstring>

namespace pim::ui {

namespace {

// The first three are the owner's, in the owner's order (2026-12-14); then
// common endings, most used first, so a typed letter keeps the likeliest.
constexpr const char* kEndings[] = {".co.uk",  ".com",  ".mail", ".net",   ".org",    ".org.uk", ".uk", ".me",
                                    ".io",     ".info", ".edu",  ".ac.uk", ".gov.uk", ".de",     ".fr", ".ie",
                                    ".com.au", ".ca",   ".co",   ".us",    ".nl",     ".es",     ".it"};

bool isSpace(const char c) { return c == ' ' || c == '\t'; }

// Whether `typed` (ASCII letters in either case) starts `ending` (lower case).
bool startsEnding(const char* ending, const char* typed, const size_t length) {
  for (size_t i = 0; i < length; ++i) {
    const char c = typed[i] >= 'A' && typed[i] <= 'Z' ? static_cast<char>(typed[i] - 'A' + 'a') : typed[i];
    if (ending[i] != c) return false;  // also stops at the ending's NUL
  }
  return true;
}

}  // namespace

size_t suggestEmail(const char* text, const size_t length, const char** out, const size_t max, size_t& from) {
  from = length;
  if (length == 0 || max == 0 || isSpace(text[length - 1])) return 0;
  const void* at = std::memchr(text, '@', length);
  if (at == nullptr) {
    out[0] = "@";
    return 1;
  }
  const size_t atIndex = static_cast<size_t>(static_cast<const char*>(at) - text);
  const void* dot = std::memchr(text + atIndex + 1, '.', length - atIndex - 1);
  if (dot == nullptr) return 0;
  from = static_cast<size_t>(static_cast<const char*>(dot) - text);
  if (from == atIndex + 1) return 0;  // "@." has no domain name yet
  const char* typed = text + from;
  const size_t typedLength = length - from;
  size_t count = 0;
  for (const char* ending : kEndings) {
    if (count == max) break;
    const size_t endingLength = std::strlen(ending);
    // An ending already typed in full is no suggestion.
    if (endingLength > typedLength && startsEnding(ending, typed, typedLength)) out[count++] = ending;
  }
  return count;
}

}  // namespace pim::ui
