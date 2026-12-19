#include "PimBooks.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace pim::ui {

namespace {

char fold(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// Whether `word` (length `length`) is in `text`, ASCII letters folded.
bool contains(const char* text, const char* word, const size_t length) {
  if (length == 0) return true;
  for (const char* start = text; *start != '\0'; ++start) {
    size_t i = 0;
    while (i < length && start[i] != '\0' && fold(start[i]) == fold(word[i])) ++i;
    if (i == length) return true;
  }
  return false;
}

}  // namespace

LibraryOrder libraryOrder(const LibraryView view, const bool searching) {
  if (searching) return LibraryOrder::Title;
  switch (view) {
    case LibraryView::Recent:
      return LibraryOrder::Recent;
    case LibraryView::Author:
      return LibraryOrder::Author;
    default:
      return LibraryOrder::Title;
  }
}

PVector<LibraryRow> recentLibraryRows(const uint16_t* openedAsc, const size_t openedCount, const uint16_t total,
                                      const bool others) {
  PVector<LibraryRow> rows;
  rows.reserve(openedCount + (others ? total : 0));
  for (size_t i = 0; i < openedCount; ++i) {
    LibraryRow row;
    row.value = static_cast<uint16_t>(i);
    row.opened = true;
    if (openedAsc[i] < total) row.indexRow = static_cast<uint16_t>(total - 1 - openedAsc[i]);
    rows.push_back(row);
  }
  if (!others) return rows;
  for (uint16_t row = 0; row < total; ++row) {
    const auto asc = static_cast<uint16_t>(total - 1 - row);
    const bool shown = std::find(openedAsc, openedAsc + openedCount, asc) != openedAsc + openedCount;
    if (shown) continue;
    LibraryRow next;
    next.value = row;
    rows.push_back(next);
  }
  return rows;
}

PVector<LibraryRow> sortedLibraryRows(const uint16_t total) {
  PVector<LibraryRow> rows(total);
  for (uint16_t i = 0; i < total; ++i) rows[i].value = i;
  return rows;
}

bool inReadFolder(const char* path) {
  constexpr char kFolder[] = "/read/";
  constexpr size_t kLength = sizeof(kFolder) - 1;
  if (path == nullptr || std::strlen(path) <= kLength) return false;
  for (size_t i = 0; i < kLength; ++i) {
    if (fold(path[i]) != kFolder[i]) return false;
  }
  return true;
}

bool libraryMatches(const char* title, const char* author, const char* query) {
  if (query == nullptr) return true;
  const char* word = query;
  while (*word != '\0') {
    while (*word == ' ') ++word;
    size_t length = 0;
    while (word[length] != '\0' && word[length] != ' ') ++length;
    if (length > 0 && !contains(title != nullptr ? title : "", word, length) &&
        !contains(author != nullptr ? author : "", word, length)) {
      return false;
    }
    word += length;
  }
  return true;
}

PVector<uint16_t> booksNewestFirst(const PVector<BookmarkBook>& books) {
  PVector<uint16_t> order;
  order.reserve(books.size());
  for (size_t i = 0; i < books.size(); ++i) {
    if (books[i].count > 0) order.push_back(static_cast<uint16_t>(i));
  }
  std::sort(order.begin(), order.end(), [&books](const uint16_t a, const uint16_t b) {
    const BookmarkBook& left = books[a];
    const BookmarkBook& right = books[b];
    if ((left.newest > 0) != (right.newest > 0)) return left.newest > 0;
    if (left.newest != right.newest) return left.newest > right.newest;
    if (left.title != right.title) return left.title < right.title;
    return a < b;
  });
  return order;
}

PVector<BookmarkRow> bookmarkRows(const PVector<BookmarkBook>& books) {
  PVector<BookmarkRow> rows;
  for (const uint16_t book : booksNewestFirst(books)) {
    BookmarkRow heading;
    heading.book = book;
    heading.heading = true;
    rows.push_back(heading);
    for (uint16_t mark = 0; mark < books[book].count; ++mark) {
      BookmarkRow row;
      row.book = book;
      row.mark = mark;
      rows.push_back(row);
    }
  }
  return rows;
}

void bookmarkPlace(const uint16_t chapterPage, const uint16_t chapterPages, const float percentage,
                   const char* pageFormat, char* out, const size_t size) {
  if (size == 0) return;
  if (chapterPages > 0 && chapterPage < chapterPages) {
    snprintf(out, size, pageFormat, static_cast<unsigned>(chapterPage + 1));
    return;
  }
  const float clamped = std::clamp(percentage, 0.0f, 1.0f);
  snprintf(out, size, "%d%%", static_cast<int>(clamped * 100.0f + 0.5f));
}

bool highlightStoreKey(const char* name, uint64_t& key) {
  static constexpr char kPrefix[] = "epub_";
  static constexpr char kSuffix[] = ".bin";
  if (name == nullptr || strncmp(name, kPrefix, sizeof(kPrefix) - 1) != 0) return false;
  const char* digit = name + sizeof(kPrefix) - 1;
  uint64_t value = 0;
  const char* at = digit;
  for (; *at >= '0' && *at <= '9'; ++at) {
    const auto d = static_cast<uint64_t>(*at - '0');
    if (value > (UINT64_MAX - d) / 10) return false;
    value = value * 10 + d;
  }
  if (at == digit || strcmp(at, kSuffix) != 0) return false;
  key = value;
  return true;
}

namespace {
constexpr uint8_t kHighlightRefMark = 0xB3;
}  // namespace

RecordId highlightRef(const uint64_t key, const uint16_t index, const uint32_t textOffset) {
  RecordId ref{};
  for (int i = 0; i < 8; ++i) ref[i] = static_cast<uint8_t>(key >> (8 * i));
  ref[8] = static_cast<uint8_t>(index);
  ref[9] = static_cast<uint8_t>(index >> 8);
  for (int i = 0; i < 4; ++i) ref[10 + i] = static_cast<uint8_t>(textOffset >> (8 * i));
  ref[15] = kHighlightRefMark;
  return ref;
}

bool readHighlightRef(const RecordId& ref, uint64_t& key, uint16_t& index, uint32_t& textOffset) {
  if (ref[14] != 0 || ref[15] != kHighlightRefMark) return false;
  key = 0;
  for (int i = 7; i >= 0; --i) key = key << 8 | ref[i];
  index = static_cast<uint16_t>(ref[8] | ref[9] << 8);
  textOffset = 0;
  for (int i = 3; i >= 0; --i) textOffset = textOffset << 8 | ref[10 + i];
  return true;
}

PVector<uint16_t> highlightOrder(const PVector<HighlightPlace>& places) {
  PVector<uint16_t> order;
  order.reserve(places.size());
  for (size_t i = 0; i < places.size() && i <= UINT16_MAX; ++i) order.push_back(static_cast<uint16_t>(i));
  std::stable_sort(order.begin(), order.end(), [&places](const uint16_t a, const uint16_t b) {
    const HighlightPlace& left = places[a];
    const HighlightPlace& right = places[b];
    if (left.spine != right.spine) return left.spine < right.spine;
    if (left.offset != UINT32_MAX && right.offset != UINT32_MAX) return left.offset < right.offset;
    return left.page < right.page;
  });
  return order;
}

bool numberedFileName(const char* entry, const unsigned n, char* out, const size_t size) {
  const char* dot = strrchr(entry, '.');
  if (dot == entry) dot = nullptr;
  const int stem = static_cast<int>(dot ? dot - entry : strlen(entry));
  const int written = snprintf(out, size, "%.*s (%u)%s", stem, entry, n, dot ? dot : "");
  return written > 0 && static_cast<size_t>(written) < size;
}

CoverGrid coverGrid(const int16_t width, const int16_t height) {
  CoverGrid grid;
  grid.columns = static_cast<uint8_t>(std::max(1, std::min(8, width / kCoverCellMinWidth)));
  grid.rows = static_cast<uint8_t>(std::max(1, std::min(8, height / kCoverCellMinHeight)));
  // Pages need room for Earlier, a book and "N more" (pim::ui::agendaPart).
  if (grid.columns * grid.rows < kMinCoverCells) grid.columns = static_cast<uint8_t>(kMinCoverCells / grid.rows);
  return grid;
}

}  // namespace pim::ui
