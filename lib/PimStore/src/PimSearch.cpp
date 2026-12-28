// Text search and the time index (spec pim-store, tasks 7.1-7.2).
#include <algorithm>

#include "PimStore.h"

namespace pim {

namespace {

char foldAscii(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// True if `word` (already folded) appears in `text`, ignoring ASCII case.
bool containsWord(const char* text, size_t len, const PString& word) {
  if (word.size() > len) return false;
  for (size_t i = 0; i + word.size() <= len; ++i) {
    size_t k = 0;
    while (k < word.size() && foldAscii(text[i + k]) == word[k]) ++k;
    if (k == word.size()) return true;
  }
  return false;
}

PVector<PString> splitWords(const PString& query) {
  PVector<PString> words;
  size_t i = 0;
  while (i < query.size()) {
    while (i < query.size() && isSpace(query[i])) ++i;
    size_t j = i;
    while (j < query.size() && !isSpace(query[j])) ++j;
    if (j > i) {
      PString word(query.data() + i, j - i);
      for (char& c : word) c = foldAscii(c);
      words.push_back(std::move(word));
    }
    i = j;
  }
  return words;
}

}  // namespace

PVector<PimStore::SearchHit> PimStore::search(const PString& query) {
  PVector<SearchHit> hits;
  const PVector<PString> words = splitWords(query);
  if (words.empty()) return hits;

  // Decide from titles first, then read the bodies of the rest, so no card
  // read happens inside the walk over the item map.
  struct Candidate {
    RecordId id;
    int64_t changed;
    bool titleMatch;
  };
  auto matchesAll = [&](const ItemSummary& s, const PString& body) {
    for (const PString& w : words) {
      if (!containsWord(s.title.data(), s.title.size(), w) && !containsWord(body.data(), body.size(), w)) return false;
    }
    return true;
  };
  const PString noBody;
  PVector<Candidate> found;
  PVector<Candidate> onCard;
  found.reserve(64);
  forEachItem([&](const ItemSummary& s) {
    if (s.has(kRoleFile)) return;  // shown only in its note (pim-projects D7)
    if (matchesAll(s, noBody)) {
      found.push_back(Candidate{s.id, s.changed, true});
      return;
    }
    if (s.bodyLength == 0) return;
    auto cached = bodies.find(s.id);  // searched in place, not copied
    if (cached != bodies.end()) {
      if (matchesAll(s, cached->second)) found.push_back(Candidate{s.id, s.changed, false});
    } else {
      onCard.push_back(Candidate{s.id, s.changed, false});
    }
  });
  PString body;
  for (const Candidate& c : onCard) {
    if (getBody(c.id, body) && matchesAll(*summary(c.id), body)) found.push_back(c);
  }
  std::sort(found.begin(), found.end(), [](const Candidate& a, const Candidate& b) {
    if (a.titleMatch != b.titleMatch) return a.titleMatch;
    return a.changed != b.changed ? a.changed > b.changed : a.id < b.id;
  });
  for (const Candidate& c : found) hits.push_back(SearchHit{c.id, c.titleMatch});
  return hits;
}

// --- Time index ---

void PimStore::indexTimes(const ItemSummary& s) {
  const std::pair<int64_t, uint8_t> entries[3] = {
      {s.created, kCreatedTime}, {s.changed, kChangedTime}, {s.completedAt, kCompletedTime}};
  for (const auto& [time, kind] : entries) {
    if (time == 0) continue;
    auto at =
        std::upper_bound(times.begin(), times.end(), time, [](int64_t t, const TimeEntry& e) { return t < e.time; });
    times.insert(at, TimeEntry{time, &s, kind});
  }
}

void PimStore::unindexTimes(const ItemSummary& s) {
  const int64_t entries[3] = {s.created, s.changed, s.completedAt};
  for (int64_t time : entries) {
    if (time == 0) continue;
    auto first =
        std::lower_bound(times.begin(), times.end(), time, [](const TimeEntry& e, int64_t t) { return e.time < t; });
    for (auto it = first; it != times.end() && it->time == time; ++it) {
      if (it->item == &s) {
        times.erase(it);
        break;
      }
    }
  }
}

void PimStore::rebuildTimeIndex() {
  times.clear();
  size_t count = 0;
  for (const auto& entry : items) {
    const ItemSummary& s = entry.second;
    count += (s.created != 0) + (s.changed != 0) + (s.completedAt != 0);
  }
  times.reserve(count + count / 8);  // room for some saves before it grows
  for (const auto& entry : items) {
    const ItemSummary& s = entry.second;
    if (s.created != 0) times.push_back(TimeEntry{s.created, &s, kCreatedTime});
    if (s.changed != 0) times.push_back(TimeEntry{s.changed, &s, kChangedTime});
    if (s.completedAt != 0) times.push_back(TimeEntry{s.completedAt, &s, kCompletedTime});
  }
  std::sort(times.begin(), times.end(), [](const TimeEntry& a, const TimeEntry& b) { return a.time < b.time; });
}

PVector<PimStore::TimedItem> PimStore::itemsByTime(uint8_t kinds, int64_t from, int64_t to, bool newestFirst,
                                                   size_t* visited) const {
  PVector<TimedItem> out;
  size_t seen = 0;
  auto first =
      std::lower_bound(times.begin(), times.end(), from, [](const TimeEntry& e, int64_t t) { return e.time < t; });
  for (auto it = first; it != times.end() && it->time <= to; ++it) {
    ++seen;
    if ((it->kind & kinds) == 0 || !listed(*it->item)) continue;
    out.push_back(TimedItem{it->item->id, it->time, it->kind});
  }
  if (visited != nullptr) *visited = seen;
  // One entry per item, keeping its latest matching time.
  std::sort(out.begin(), out.end(), [](const TimedItem& a, const TimedItem& b) {
    return a.item != b.item ? a.item < b.item : a.time > b.time;
  });
  out.erase(
      std::unique(out.begin(), out.end(), [](const TimedItem& a, const TimedItem& b) { return a.item == b.item; }),
      out.end());
  std::sort(out.begin(), out.end(), [newestFirst](const TimedItem& a, const TimedItem& b) {
    if (a.time != b.time) return newestFirst ? a.time > b.time : a.time < b.time;
    return a.item < b.item;
  });
  return out;
}

}  // namespace pim
