#pragma once

// Reading feeds (plugins/news/FORMAT.md "Reading a feed"): RSS 2.0, RSS 1.0
// (RDF) and Atom, each field taken as news-core.js parseFeed() takes it.
#include <cstdint>
#include <string_view>

#include "NewsMarkup.h"
#include "NewsText.h"

namespace news {

struct FeedItem {
  Str guid;
  Str link;
  Str title;
  Str author;
  Str date;  // ISO 8601 UTC with milliseconds, or empty
  Str summaryHtml;
  Str contentHtml;
};

enum class FeedType : uint8_t { None, Rss, Rdf, Atom };

struct Feed {
  FeedType type = FeedType::None;
  Str title;
  Str language;
  Vec<FeedItem> items;
};

// Parses `xml` (UTF-8 from decodeBytes(); the fetch caps the raw bytes at
// kFeedCap); links resolve against `baseUrl`, the feed's address. The limits
// of FORMAT.md "Limits" apply as in news-core.js. Invalid when it isn't RSS,
// RDF or Atom; NoMemory when PSRAM runs out (skip the feed this time). Peak
// use is about the source's size plus 2.8 MB of tree and 1.5 MB of items.
Result parseFeed(std::string_view xml, std::string_view baseUrl, Feed& out);

// The index key: the GUID, else the link, else "title:<title>|<date>".
Str itemKey(const FeedItem& item);

// Milliseconds since 1970 for a feed date by the grammar of FORMAT.md
// "Dates" (ISO 8601 and RFC 822 forms; no zone = UTC); false if unreadable.
bool parseDateMs(std::string_view s, int64_t& ms);
// ISO 8601 UTC ("2026-12-24T08:00:00.000Z") from a feed date, as
// news-core.js isoDate(); empty when unreadable.
Str isoDate(std::string_view s);
// The ISO text for `ms`, as JavaScript's Date.prototype.toISOString().
Str isoFromMs(int64_t ms);

// `href` resolved against `base` as the WHATWG URL parser does for http(s)
// (scheme and host lower case, default port dropped, dot segments removed,
// unsafe characters percent-encoded); `href` cleaned and unchanged when it
// can't be resolved. Non-ASCII host names become "xn--" labels (punycode
// after simple lower-casing; no NFC or full UTS 46 mapping).
Str resolveUrl(std::string_view href, std::string_view base);

// The declared charset of a feed or page: the Content-Type header, else the
// XML declaration, else an HTML meta tag (the first 2048 bytes); empty when
// none. Lower case.
Str declaredCharset(std::string_view head, std::string_view contentType);
// Bytes to UTF-8 by their declared charset: windows-1252 for its labels
// (ISO-8859-1 and ASCII included, as browsers do), ISO-8859-15, else UTF-8
// with bad bytes replaced and a leading byte-order mark dropped. Other
// charsets (Shift_JIS, KOI8-R...) are read as UTF-8, as the plugin does.
// False when PSRAM has no room for the text.
bool decodeBytes(std::string_view bytes, std::string_view contentType, Str& out);

}  // namespace news
