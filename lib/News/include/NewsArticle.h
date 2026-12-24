#pragma once

// HTML to safe XHTML and the readable article of a page
// (plugins/news/FORMAT.md "Article text"; news-core.js sanitizeHtml(),
// extractArticle()). Text only: images, scripts, forms and styles go;
// links keep http(s) targets only.
#include <string_view>

#include "NewsFeed.h"
#include "NewsText.h"

namespace news {

// Block-level XHTML (one block per line, at most kOutputCap bytes) from
// untrusted HTML into `out`; false when PSRAM runs out.
bool sanitizeHtml(std::string_view html, Str& out);
// True when `html` has text outside its tags.
bool hasText(std::string_view html);

struct ExtractedArticle {
  Str title;  // og:title, twitter:title or <title>; may be empty
  Str html;   // sanitised XHTML of the densest text block
};
// The readable part of a page (UTF-8, the fetch caps it at kPageCap):
// Invalid when no block holds enough text (the item's feed text is used
// instead), NoMemory when PSRAM runs out (skip the page). Peak use is about
// the page's size plus 3.5 MB for a hostile 1 MB page; the tree is freed
// before the result is sanitised.
Result extractArticle(std::string_view pageHtml, ExtractedArticle& out);

// An item's body: its full content, else its summary, sanitised; false when
// PSRAM runs out.
bool itemBody(const FeedItem& item, Str& out);
// True when the item has only a summary (no full content).
bool summaryOnly(const FeedItem& item);

}  // namespace news
