#include "PimWords.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "PimSettings.h"

namespace pim::ui {

namespace {

char fold(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
bool isUpper(const char c) { return c >= 'A' && c <= 'Z'; }
bool isLower(const char c) { return c >= 'a' && c <= 'z'; }

// Compares the folded bytes only: equal for "May" and "may".
int compareFolded(const char* a, const size_t aLength, const char* b, const size_t bLength) {
  const size_t n = std::min(aLength, bLength);
  for (size_t i = 0; i < n; ++i) {
    const auto x = static_cast<unsigned char>(fold(a[i]));
    const auto y = static_cast<unsigned char>(fold(b[i]));
    if (x != y) return x < y ? -1 : 1;
  }
  if (aLength == bLength) return 0;
  return aLength < bLength ? -1 : 1;
}

bool hasCapitals(const char* word, const size_t length) {
  for (size_t i = 0; i < length; ++i) {
    if (isUpper(word[i])) return true;
  }
  return false;
}

// FNV-1a over the folded bytes: a word's identity when comparing two versions.
uint32_t foldedHash(const char* word, const size_t length) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < length; ++i) {
    h ^= static_cast<unsigned char>(fold(word[i]));
    h *= 16777619u;
  }
  return h;
}

// Keeps the `max` best (word, rank) pairs, best first; ties keep the earlier.
struct Best {
  PString* out;
  uint32_t ranks[kSuggestions + 1] = {};
  size_t max;
  size_t count = 0;

  void offer(const char* word, const size_t length, const uint32_t rank) {
    size_t at = count;
    while (at > 0 && ranks[at - 1] < rank) --at;
    if (at >= max) return;
    const size_t last = std::min(count, max - 1);
    for (size_t i = last; i > at; --i) {
      out[i] = out[i - 1];
      ranks[i] = ranks[i - 1];
    }
    out[at].assign(word, length);
    ranks[at] = rank;
    if (count < max) ++count;
  }
};

}  // namespace

bool isWordChar(const char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
         static_cast<unsigned char>(c) >= 0x80;
}

size_t wordStartBefore(const char* text, const size_t end) {
  size_t start = end;
  while (start > 0) {
    if (isWordChar(text[start - 1])) {
      --start;
    } else if (text[start - 1] == '\'' && start >= 2 && start < end && isWordChar(text[start - 2])) {
      --start;  // "don't": an apostrophe inside the word
    } else {
      break;
    }
  }
  return start;
}

void copyCapitals(const char* typed, const size_t typedLength, const char* word, const size_t wordLength,
                  PString& out) {
  out.assign(word, wordLength);
  if (typedLength == 0 || !isUpper(typed[0])) return;
  size_t letters = 0;
  bool allUpper = true;
  for (size_t i = 0; i < typedLength; ++i) {
    if (isLower(typed[i])) allUpper = false;
    if (isUpper(typed[i]) || isLower(typed[i])) ++letters;
  }
  if (allUpper && letters >= 2) {
    for (char& c : out) {
      if (isLower(c)) c = static_cast<char>(c - 'a' + 'A');
    }
  } else if (isLower(out[0])) {
    out[0] = static_cast<char>(out[0] - 'a' + 'A');
  }
}

int compareWords(const char* a, const size_t aLength, const char* b, const size_t bLength) {
  const int folded = compareFolded(a, aLength, b, bLength);
  if (folded != 0) return folded;
  const int bytes = std::memcmp(a, b, aLength);  // same length here
  return bytes < 0 ? -1 : (bytes > 0 ? 1 : 0);
}

bool hasPrefix(const char* word, const size_t wordLength, const char* prefix, const size_t prefixLength) {
  if (wordLength < prefixLength) return false;
  for (size_t i = 0; i < prefixLength; ++i) {
    if (fold(word[i]) != fold(prefix[i])) return false;
  }
  return true;
}

// --- Learned words ---

void LearnedWords::load(const char* data, const size_t length) {
  list.clear();
  size_t i = 0;
  while (i < length) {
    const char* line = data + i;
    const void* found = std::memchr(line, '\n', length - i);
    const size_t lineLength = found ? static_cast<size_t>(static_cast<const char*>(found) - line) : length - i;
    i += lineLength + 1;
    const void* tab = std::memchr(line, '\t', lineLength);
    if (!tab) continue;
    const auto wordLength = static_cast<size_t>(static_cast<const char*>(tab) - line);
    if (wordLength == 0 || wordLength > kWordMax) continue;
    uint32_t count = 0;
    for (size_t j = wordLength + 1; j < lineLength && line[j] >= '0' && line[j] <= '9'; ++j) {
      count = count * 10 + static_cast<uint32_t>(line[j] - '0');
    }
    if (count == 0) continue;
    LearnedWord word;
    word.word.assign(line, wordLength);
    word.count = count;
    list.push_back(std::move(word));
  }
  // Written sorted; sorted again so a hand-edited or damaged record still works.
  std::sort(list.begin(), list.end(), [](const LearnedWord& a, const LearnedWord& b) {
    return compareFolded(a.word.data(), a.word.size(), b.word.data(), b.word.size()) < 0;
  });
  list.erase(std::unique(list.begin(), list.end(),
                         [](const LearnedWord& a, const LearnedWord& b) {
                           return compareFolded(a.word.data(), a.word.size(), b.word.data(), b.word.size()) == 0;
                         }),
             list.end());
}

void LearnedWords::save(PString& out) const {
  out.clear();
  char number[12];
  for (const LearnedWord& w : list) {
    out.append(w.word.data(), w.word.size());
    out.push_back('\t');
    const int n = std::snprintf(number, sizeof(number), "%u\n", static_cast<unsigned>(w.count));
    out.append(number, static_cast<size_t>(n));
  }
}

bool LearnedWords::learn(const char* before, const size_t beforeLength, const char* after, const size_t afterLength) {
  // Words are compared by a hash of their folded bytes, so two versions of a
  // long body cost a few bytes a word rather than a copy of each word.
  PVector<uint32_t> old;
  forEachWord(before, beforeLength, [&old](const char* w, const size_t n) { old.push_back(foldedHash(w, n)); });
  std::sort(old.begin(), old.end());
  struct New {
    uint32_t hash;
    uint32_t at;
    uint8_t length;
  };
  PVector<New> added;
  forEachWord(after, afterLength, [&](const char* w, const size_t n) {
    const uint32_t h = foldedHash(w, n);
    if (std::binary_search(old.begin(), old.end(), h)) return;
    added.push_back(New{h, static_cast<uint32_t>(w - after), static_cast<uint8_t>(n)});
  });
  // Once per word: a lower-case spelling first, so it is the one kept.
  std::stable_sort(added.begin(), added.end(), [after](const New& a, const New& b) {
    if (a.hash != b.hash) return a.hash < b.hash;
    return !hasCapitals(after + a.at, a.length) && hasCapitals(after + b.at, b.length);
  });
  bool changed = false;
  for (size_t i = 0; i < added.size(); ++i) {
    if (i > 0 && added[i].hash == added[i - 1].hash) continue;
    const char* w = after + added[i].at;
    const size_t n = added[i].length;
    auto it = std::lower_bound(list.begin(), list.end(), 0, [w, n](const LearnedWord& e, int) {
      return compareFolded(e.word.data(), e.word.size(), w, n) < 0;
    });
    if (it != list.end() && compareFolded(it->word.data(), it->word.size(), w, n) == 0) {
      changed = true;
      ++it->count;
      if (!hasCapitals(w, n)) it->word.assign(w, n);  // a lower-case spelling wins
      continue;
    }
    if (list.size() >= kLearnedMax) {
      // Full: the least used word makes room (the first of them, if tied).
      auto least = std::min_element(list.begin(), list.end(),
                                    [](const LearnedWord& a, const LearnedWord& b) { return a.count < b.count; });
      if (least->count > 1) continue;  // keep the list's used words; a new one waits
      // Positions, not iterators: erase moves the words after it.
      size_t at = static_cast<size_t>(it - list.begin());
      const auto leastAt = static_cast<size_t>(least - list.begin());
      list.erase(list.begin() + leastAt);
      if (leastAt < at) --at;
      it = list.begin() + at;
    }
    changed = true;
    LearnedWord entry;
    entry.word.assign(w, n);
    entry.count = 1;
    list.insert(it, std::move(entry));
  }
  return changed;
}

bool LearnedWords::remove(const char* word, const size_t length) {
  for (auto it = list.begin(); it != list.end(); ++it) {
    if (compareFolded(it->word.data(), it->word.size(), word, length) == 0) {
      list.erase(it);
      return true;
    }
  }
  return false;
}

size_t LearnedWords::suggest(const char* prefix, const size_t length, PString* out, const size_t max) const {
  Best best{out, {}, std::min(max, kSuggestions)};
  auto it = std::lower_bound(list.begin(), list.end(), 0, [prefix, length](const LearnedWord& e, int) {
    return compareFolded(e.word.data(), e.word.size(), prefix, length) < 0;
  });
  for (; it != list.end() && hasPrefix(it->word.data(), it->word.size(), prefix, length); ++it) {
    best.offer(it->word.data(), it->word.size(), it->count);
  }
  return best.count;
}

namespace {

void appendLearnable(const Item& item, PString& out) {
  const PString* fields[] = {&item.title,   &item.body,      &item.location,  &item.firstName, &item.lastName,
                             &item.company, &item.jobTitle,  &item.street,    &item.city,      &item.region,
                             &item.country, &item.custom[0], &item.custom[1], &item.custom[2], &item.custom[3]};
  for (const PString* f : fields) {
    if (f->empty()) continue;
    out.append(f->data(), f->size());
    out.push_back('\n');
  }
}

}  // namespace

bool learnFromItem(LearnedWords& words, const Item* before, const Item& after) {
  if (after.isPrivate) return false;
  if (after.sourceKind == static_cast<uint8_t>(SourceKind::Book)) return false;  // a book's words, not the user's
  PString old;
  if (before) appendLearnable(*before, old);
  PString now;
  appendLearnable(after, now);
  return words.learn(old.data(), old.size(), now.data(), now.size());
}

constexpr uint16_t kTagLearnedWords = 1;

bool loadLearnedWords(const PimStore& store, LearnedWords& words) {
  PVector<RawField> fields;
  words.load("", 0);
  if (!store.readSettings(kAreaLearnedWords, fields)) return false;
  for (const RawField& field : fields) {
    if (field.tag == kTagLearnedWords) {
      words.load(reinterpret_cast<const char*>(field.value.data()), field.value.size());
      return true;
    }
  }
  return false;
}

bool saveLearnedWords(PimStore& store, const LearnedWords& words) {
  PString text;
  words.save(text);
  PVector<RawField> fields(1);
  fields[0].tag = kTagLearnedWords;
  fields[0].value.assign(text.begin(), text.end());
  return store.writeSettings(kAreaLearnedWords, fields);
}

// --- Common words ---

namespace {

// Collects up to `capacity` bytes of a file range.
class Collect final : public ReadSink {
 public:
  Collect(char* buffer, const size_t capacity) : buffer(buffer), capacity(capacity) {}
  bool onData(const uint8_t* data, const size_t len) override {
    const size_t n = std::min(len, capacity - size);
    std::memcpy(buffer + size, data, n);
    size += n;
    return size < capacity;
  }
  char* buffer;
  size_t capacity;
  size_t size = 0;
};

// Parses "word<TAB>frequency" lines streamed from a block and keeps the best.
class Scan final : public ReadSink {
 public:
  Scan(const char* prefix, const size_t length, Best& best, const size_t scanMax)
      : prefix(prefix), length(length), best(best), left(scanMax) {}
  bool onData(const uint8_t* data, const size_t len) override {
    for (size_t i = 0; i < len; ++i) {
      const auto c = static_cast<char>(data[i]);
      if (c != '\n') {
        if (lineLength < sizeof(line)) line[lineLength] = c;
        ++lineLength;
        continue;
      }
      const bool more = takeLine();
      lineLength = 0;
      if (!more) return false;
    }
    return true;
  }
  bool takeLine() {
    const size_t n = std::min(lineLength, sizeof(line));
    const void* tab = std::memchr(line, '\t', n);
    if (!tab) return true;  // too long or damaged: skipped
    const auto wordLength = static_cast<size_t>(static_cast<const char*>(tab) - line);
    if (!hasPrefix(line, wordLength, prefix, length)) return false;  // past the prefix's block
    uint32_t frequency = 0;
    for (size_t j = wordLength + 1; j < n && line[j] >= '0' && line[j] <= '9'; ++j) {
      frequency = frequency * 10 + static_cast<uint32_t>(line[j] - '0');
    }
    if (wordLength <= kWordMax) best.offer(line, wordLength, frequency);
    return --left > 0;
  }

 private:
  const char* prefix;
  size_t length;
  Best& best;
  size_t left;
  char line[64] = {};
  size_t lineLength = 0;
};

constexpr size_t kProbe = 128;  // bytes read per binary-search step: more than a line

}  // namespace

CommonWords::CommonWords(FileSystem& fs, const char* path) : fs(fs), path(path) {}

bool CommonWords::available() {
  if (!checked) {
    checked = true;
    if (!fs.fileSize(path.c_str(), size)) size = 0;
  }
  return size > 0;
}

// The line that starts at or after `offset`: its start, word, frequency and
// the start of the line after it. False at the end of the file or on a read
// error.
bool CommonWords::lineAt(const uint64_t offset, uint64_t& lineStart, PString& word, uint32_t& frequency,
                         uint64_t& next) {
  if (offset >= size) return false;
  char buffer[kProbe];
  uint8_t chunk[kProbe];
  const uint64_t from = offset == 0 ? 0 : offset - 1;
  Collect collect(buffer, sizeof(buffer));
  if (!fs.readRange(path.c_str(), from, sizeof(buffer), chunk, sizeof(chunk), collect)) return false;
  size_t i = 0;
  if (offset > 0) {  // skip to the start of the next line
    while (i < collect.size && buffer[i] != '\n') ++i;
    ++i;
  }
  if (i >= collect.size) return false;
  lineStart = from + i;
  size_t end = i;
  while (end < collect.size && buffer[end] != '\n') ++end;
  const void* tab = std::memchr(buffer + i, '\t', end - i);
  if (!tab) return false;
  const auto tabAt = static_cast<size_t>(static_cast<const char*>(tab) - buffer);
  word.assign(buffer + i, tabAt - i);
  frequency = 0;
  for (size_t j = tabAt + 1; j < end && buffer[j] >= '0' && buffer[j] <= '9'; ++j) {
    frequency = frequency * 10 + static_cast<uint32_t>(buffer[j] - '0');
  }
  next = from + end + 1;
  return true;
}

size_t CommonWords::suggest(const char* prefix, const size_t length, PString* out, const size_t max,
                            const size_t scanMax) {
  if (length == 0 || length > kWordMax || !available()) return 0;
  // Binary search for the first line not below the prefix: every line starting
  // before `lo` is below it, and every line starting at or after `hi` is not.
  uint64_t lo = 0;
  uint64_t hi = size;
  PString word;
  uint32_t frequency = 0;
  while (lo < hi) {
    const uint64_t mid = lo + (hi - lo) / 2;
    uint64_t start = 0;
    uint64_t next = 0;
    if (!lineAt(mid, start, word, frequency, next)) {
      hi = mid;  // no whole line from here on
      continue;
    }
    if (compareFolded(word.data(), word.size(), prefix, length) < 0) {
      lo = next;
    } else {
      hi = mid;
    }
  }
  uint64_t first = 0;
  uint64_t next = 0;
  if (!lineAt(lo, first, word, frequency, next)) return 0;
  Best best{out, {}, std::min(max, kSuggestions)};
  Scan scan(prefix, length, best, scanMax);
  uint8_t chunk[512];
  fs.readRange(path.c_str(), first, size - first, chunk, sizeof(chunk), scan);
  return best.count;
}

// --- Merging and typing aids ---

size_t mergeSuggestions(const char* typed, const size_t typedLength, const PString* learned, const size_t learnedCount,
                        const PString* common, const size_t commonCount, const PString* dictionary,
                        const size_t dictionaryCount, PString* out) {
  size_t count = 0;
  auto add = [&](const PString* words, const size_t n) {
    for (size_t i = 0; i < n && count < kSuggestions; ++i) {
      const PString& w = words[i];
      if (compareFolded(w.data(), w.size(), typed, typedLength) == 0) continue;  // already typed
      bool seen = false;
      for (size_t j = 0; j < count && !seen; ++j) {
        seen = compareFolded(out[j].data(), out[j].size(), w.data(), w.size()) == 0;
      }
      if (seen) continue;
      copyCapitals(typed, typedLength, w.data(), w.size(), out[count++]);
    }
  };
  add(learned, learnedCount);
  add(common, commonCount);
  add(dictionary, dictionaryCount);
  return count;
}

bool startsSentence(const char* before, const size_t length) {
  size_t i = length;
  while (i > 0 && (before[i - 1] == ' ' || before[i - 1] == '\t')) --i;
  if (i == 0) return true;        // the start of the field or line
  if (i == length) return false;  // inside a word
  const char c = before[i - 1];
  return c == '.' || c == '!' || c == '?';
}

bool wantsFullStop(const char* before, const size_t length) {
  return length >= 2 && before[length - 1] == ' ' && isWordChar(before[length - 2]);
}

}  // namespace pim::ui
