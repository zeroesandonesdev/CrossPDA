#pragma once

// Article EPUBs and their file names (plugins/news/FORMAT.md "Article
// EPUBs", "Names"): the same files as news-core.js buildEpubFiles(), written
// by a small zip writer that stores every entry uncompressed.
#include <cstdint>
#include <string_view>

#include "NewsMarkup.h"
#include "NewsText.h"

namespace news {

// Where zip bytes go (a file on the SD card, or memory in tests).
// For group 2 (the device writer): write() returning true is not enough.
// After writeEpub() the caller must also check the file's close/flush
// result, and on any failure (write, finish, close) delete the partial file,
// so a cut EPUB never stays in the Library.
class ZipSink {
 public:
  virtual ~ZipSink() = default;
  virtual bool write(const uint8_t* data, size_t size) = 0;
};

uint32_t crc32(std::string_view data, uint32_t crc = 0);

// A zip of stored (uncompressed) entries, streamed to `sink`: each add()
// writes its local header and data at once; finish() writes the central
// directory. Entry times are 1980-01-01 00:00, so output depends only on
// the entries. No Zip64: add() and finish() fail (and the writer stays
// failed) past 65,535 entries or a 4 GB offset, headers included.
class ZipWriter {
 public:
  explicit ZipWriter(ZipSink& sink) : sink(sink) {}
  bool add(std::string_view path, std::string_view data);
  bool finish();

 private:
  struct Entry {
    Str path;
    uint32_t crc;
    uint32_t size;
    uint32_t offset;
  };
  bool put(const uint8_t* data, size_t size);
  bool put16(uint16_t v);
  bool put32(uint32_t v);

  ZipSink& sink;
  Vec<Entry> entries;
  uint64_t offset = 0;
  bool failed = false;
};

struct Article {
  Str key;  // itemKey()
  Str title;
  Str feedName;
  Str author;
  Str date;  // ISO 8601 or empty
  Str link;
  Str language;
  Str bodyXhtml;  // sanitised; fallbackText is used when it has no text
  Str fallbackText;
};

struct EpubFile {
  const char* path;
  Str data;
};
constexpr size_t kEpubFileCount = 6;

// The article's files in zip order, mimetype first. `nowMs` (milliseconds
// since 1970) stands in for a missing or unreadable date. Fields are cut as
// news-core.js cuts them; false when PSRAM has no room for the files.
bool buildEpubFiles(const Article& article, int64_t nowMs, EpubFile (&files)[kEpubFileCount]);
// buildEpubFiles() zipped into `sink`.
bool writeEpub(const Article& article, int64_t nowMs, ZipSink& sink);

// "yyyy-mm-dd" (UTC) of a feed date, or of `nowMs` when it can't be read.
Str dateDay(std::string_view iso, int64_t nowMs);
// "<yyyy-mm-dd> <title>.epub", with " (2)" and on while the name, ASCII
// case folded, is one of `taken`.
Str articleFileName(std::string_view title, std::string_view date, const Vec<Str>& taken, int64_t nowMs);

}  // namespace news
