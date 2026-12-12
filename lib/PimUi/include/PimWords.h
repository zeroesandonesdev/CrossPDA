#pragma once

// Word suggestions while typing (pim-apps-ui design D12, spec pim-text-entry):
// the user's learned words, the common-words list on the SD card and StarDict
// headwords, merged into at most three suggestions. Also the typing aids:
// auto-capitalise and the double-space full stop.

#include <PimFileSystem.h>
#include <PimItem.h>
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

namespace pim::ui {

constexpr size_t kSuggestions = 3;
constexpr size_t kWordMax = 40;          // bytes; longer words are not learned or suggested
constexpr size_t kLearnedMax = 3000;     // learned words kept; the least used go first
constexpr size_t kSuggestFromBytes = 2;  // suggestions start from the second letter

// Letters, digits and any byte of a UTF-8 character. An apostrophe between
// two of them is part of the word too ("don't").
bool isWordChar(char c);

// The word ending at `end` (the caret): where it starts. `end` if the byte
// before is not part of a word.
size_t wordStartBefore(const char* text, size_t end);

// `word` with the typed capitals copied on: an upper-case first letter makes
// the first letter upper case, and two or more typed letters all upper case
// make the whole word upper case. The word's own capitals are kept.
void copyCapitals(const char* typed, size_t typedLength, const char* word, size_t wordLength, PString& out);

// Calls `visit` for each word in Markdown text that could be learned: 2 to
// kWordMax bytes, at least one letter and no digits. The target of a link,
// "](...)", and of an autolink, "<...>", is skipped.
template <typename Visit>
void forEachWord(const char* text, size_t length, Visit&& visit);

struct LearnedWord {
  PString word;
  uint32_t count = 0;
};

// The user's own words (spec "The user's words are learned, except private
// ones"), sorted by sortKey order. Kept in a store settings record (area 10)
// as "word<TAB>count" lines.
class LearnedWords {
 public:
  void load(const char* data, size_t length);
  void save(PString& out) const;
  // Adds 1 to each word that is in `after` but not in `before`, once per word.
  // A word seen in other capitals is one word: a lower-case spelling wins.
  // True if the list changed.
  bool learn(const char* before, size_t beforeLength, const char* after, size_t afterLength);
  bool remove(const char* word, size_t length);
  const PVector<LearnedWord>& words() const { return list; }
  // The most used words starting with `prefix` (ASCII letters folded), most
  // used first; returns how many were written.
  size_t suggest(const char* prefix, size_t length, PString* out, size_t max) const;

 private:
  PVector<LearnedWord> list;
};

// Learns from one save of an item (spec: words "new in that version" add 1).
// `before` is the saved version it replaces, or null for a new item. The
// title, body, location and contact text fields count; phone numbers, email
// addresses and postcodes don't. A private item, or a note of highlights from a
// book (source kind Book), teaches nothing. True if the
// list changed.
bool learnFromItem(LearnedWords& words, const Item* before, const Item& after);

// The learned words' store record: settings area 10, tag 1, the save() text.
bool loadLearnedWords(const PimStore& store, LearnedWords& words);
bool saveLearnedWords(PimStore& store, const LearnedWords& words);

// Compares as the word lists are sorted: ASCII letters folded to lower case,
// then the bytes; unsigned. <0, 0 or >0.
int compareWords(const char* a, size_t aLength, const char* b, size_t bLength);
// Whether `word` starts with `prefix`, ASCII letters folded.
bool hasPrefix(const char* word, size_t wordLength, const char* prefix, size_t prefixLength);

// A common-words list file (tools/words/README.md): sorted "word<TAB>frequency"
// lines. Each query binary-searches the file for the prefix and reads only the
// lines that start with it, so nothing is loaded and memory use is flat.
class CommonWords {
 public:
  CommonWords(FileSystem& fs, const char* path);
  bool available();  // the file exists and is not empty
  // The most frequent words starting with `prefix`, most frequent first;
  // returns how many were written. Reads stop after `scanMax` matching lines.
  size_t suggest(const char* prefix, size_t length, PString* out, size_t max, size_t scanMax = 4000);

 private:
  bool lineAt(uint64_t offset, uint64_t& lineStart, PString& word, uint32_t& frequency, uint64_t& next);
  FileSystem& fs;
  PString path;
  uint64_t size = 0;
  bool checked = false;
};

// Up to kSuggestions words: the learned ones first, then the common ones, then
// the dictionary's; each word once, ignoring case; never the typed word itself.
// Each gets the typed capitals (copyCapitals).
size_t mergeSuggestions(const char* typed, size_t typedLength, const PString* learned, size_t learnedCount,
                        const PString* common, size_t commonCount, const PString* dictionary, size_t dictionaryCount,
                        PString* out);

// Typing aids (spec "Auto-capitalise and double-space full stop"). `before` is
// the visible text of the caret's line up to the caret; `firstLine` says
// whether that line is the first of the field.
// True where the next letter starts a field, a line or a sentence: only spaces
// before it on its line, or a sentence end (. ! ?) and then a space.
bool startsSentence(const char* before, size_t length);
// True when a space typed now should become ". ": the text ends with a space
// that follows a letter or digit.
bool wantsFullStop(const char* before, size_t length);

// --- Template definitions ---

template <typename Visit>
void forEachWord(const char* text, const size_t length, Visit&& visit) {
  size_t i = 0;
  while (i < length) {
    const char c = text[i];
    if (c == ']' && i + 1 < length && text[i + 1] == '(') {  // a link's target
      while (i < length && text[i] != ')' && text[i] != '\n') ++i;
      continue;
    }
    const bool underlineTag = (i + 2 < length && text[i + 1] == 'u' && text[i + 2] == '>') ||
                              (i + 3 < length && text[i + 1] == '/' && text[i + 2] == 'u' && text[i + 3] == '>');
    if (c == '<' && i + 1 < length && !underlineTag) {  // an autolink, not <u> or </u>
      size_t j = i + 1;
      while (j < length && text[j] != '>' && text[j] != '\n' && text[j] != ' ') ++j;
      if (j < length && text[j] == '>') {
        i = j + 1;
        continue;
      }
    }
    if (!isWordChar(c)) {
      ++i;
      continue;
    }
    size_t end = i;
    bool letter = false;
    bool digit = false;
    while (end < length) {
      if (text[end] == '\'' && end + 1 < length && isWordChar(text[end + 1])) {
        ++end;  // "don't"
        continue;
      }
      if (!isWordChar(text[end])) break;
      digit = digit || (text[end] >= '0' && text[end] <= '9');
      letter = letter || !(text[end] >= '0' && text[end] <= '9');
      ++end;
    }
    const size_t n = end - i;
    if (letter && !digit && n >= 2 && n <= kWordMax) visit(text + i, n);
    i = end;
  }
}

}  // namespace pim::ui
