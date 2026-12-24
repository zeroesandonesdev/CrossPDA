#pragma once

// What the News app shows and changes (openspec news-reader D4): the
// articles on the card from each feed's index, unread counts, and the read,
// kept and delete marks. The files are the plugin's (plugins/news/FORMAT.md
// "Index"); nothing here touches the network.
#include <cstdint>
#include <string_view>

#include "NewsStore.h"

namespace news {

// An article on the card: an index entry with a file.
struct ArticleRow {
  Str key;           // the index key
  Str title;         // empty: untitled
  Str date;          // ISO 8601 UTC, or empty
  Str file;          // the EPUB's name in the feed's folder
  uint8_t feed = 0;  // the feed's place in feeds.json
  bool read = false;
  bool kept = false;
};

// Appends the articles of `index` (entries with a file) as feed `feed`'s.
// A row is a few short strings in PSRAM: titles are at most 64 bytes.
void collectArticles(const FeedIndex& index, uint8_t feed, Vec<ArticleRow>& out);
// Newest first, equal dates by key, as keeping orders them.
void sortArticles(Vec<ArticleRow>& rows);
// Articles on the card not yet read.
uint32_t unreadCount(const FeedIndex& index);

// Marks an article read or unread, kept or not; false (and no change) when
// `key` is no article on the card. Check FeedIndex::overflowed() before saving.
bool setRead(FeedIndex& index, std::string_view key, bool read);
bool setKept(FeedIndex& index, std::string_view key, bool kept);
// Deleting: the entry becomes a removed one (no file, not kept), so the
// article isn't fetched again; `file` gets the name to delete, or stays
// empty when the name isn't a plain article name. False when `key` is no
// article on the card.
bool removeArticle(FeedIndex& index, std::string_view key, Str& file);

// "/News/<folder>".
Str feedDir(std::string_view folder);
// "<dir>/<file>".
Str articlePath(const Str& dir, std::string_view file);
// Removing a feed with its articles: deletes the folder's article files and
// index (with a left .part), then the folder if nothing else is in it. False
// when a file could not be deleted.
bool removeFeedFiles(Fs& fs, const Str& dir);

}  // namespace news
