#if !defined(ARDUINO) || CROSSPDA_NEWS

#include "NewsFeed.h"

#include "NewsInternal.h"

namespace news {

namespace {

char lower(char c) { return asciiLower(c); }

// A feed date: no valid date is longer than 64 bytes.
Str dateOf(const Markup& m, NodeId first, NodeId second) {
  const NodeId el = m.textLength(first) > 0 ? first : second;
  return isoDate(m.cleanTextOf(el, 100));
}

// news-core.js link(): clean, over kFieldMaxBytes counts as missing, else
// resolved and cut.
Str linkOf(std::string_view href, std::string_view baseUrl) {
  const Str h = cleanCut(href, kFieldMaxBytes + 1);
  if (h.empty() || h.size() > kFieldMaxBytes) return Str();
  return utf8Cut(resolveUrl(std::string_view(h.data(), h.size()), baseUrl), kFieldMaxBytes);
}

bool foldedPrefix(std::string_view s, std::string_view prefix) {
  if (s.size() < prefix.size()) return false;
  for (size_t k = 0; k < prefix.size(); k++) {
    if (lower(s[k]) != prefix[k]) return false;
  }
  return true;
}

// Atom's html(): xhtml content serialised, html content as text, anything
// else (text, the default) escaped so markup in it is shown, not used.
Result atomHtml(const Markup& m, NodeId el, Str& out) {
  out.clear();
  if (el == kNoNode) return Result::Ok;
  std::string_view type;
  const bool hasType = m.attr(el, "type", type);
  if (hasType && type == "xhtml") return m.serializeChildren(el, kOutputCap, out);
  if (hasType && (type == "html" || foldedPrefix(type, "text/html"))) return m.textOf(el, out);
  Str text;
  if (m.textOf(el, text) != Result::Ok) return Result::NoMemory;
  const size_t n = escapedLength(std::string_view(text.data(), text.size()));
  if (!tryReserve(out, n < kOutputCap ? n : kOutputCap)) return Result::NoMemory;
  CappedWriter w(out, kOutputCap);
  w.text(std::string_view(text.data(), text.size()));
  return Result::Ok;
}

bool isNamed(const Markup& m, NodeId e, std::string_view n) {
  return !m.isText(e) && (localName(m.name(e)) == n || m.name(e) == n);
}

Result atomItem(const Markup& m, NodeId e, std::string_view baseUrl, FeedItem& item) {
  // The first link with no rel (or an empty one) or rel="alternate", else the first.
  NodeId alt = kNoNode;
  NodeId firstLink = kNoNode;
  for (NodeId l = m.firstChild(e); l != kNoNode; l = m.nextSibling(l)) {
    if (!isNamed(m, l, "link")) continue;
    if (firstLink == kNoNode) firstLink = l;
    const std::string_view rel = m.attrOr(l, "rel");
    if (rel.empty() || rel == "alternate") {
      alt = l;
      break;
    }
  }
  if (alt == kNoNode) alt = firstLink;
  item.guid = m.cleanTextOf(childNamed(m, e, "id"), kFieldMaxBytes);
  if (alt != kNoNode) item.link = linkOf(m.attrOr(alt, "href"), baseUrl);
  const NodeId titleEl = childNamed(m, e, "title");
  std::string_view titleType;
  if (titleEl != kNoNode && m.attr(titleEl, "type", titleType) && titleType == "html") {
    Str raw;
    Markup inner;
    if (m.textOf(titleEl, raw) != Result::Ok ||
        inner.parse(std::string_view(raw.data(), raw.size()), true) != Result::Ok) {
      return Result::NoMemory;
    }
    item.title = inner.cleanTextOf(inner.root(), kFieldMaxBytes);
  } else {
    item.title = m.cleanTextOf(titleEl, kFieldMaxBytes);
  }
  const NodeId author = childNamed(m, e, "author");
  if (author != kNoNode) item.author = m.cleanTextOf(childNamed(m, author, "name"), kFieldMaxBytes);
  item.date = dateOf(m, childNamed(m, e, "published"), childNamed(m, e, "updated"));
  if (atomHtml(m, childNamed(m, e, "summary"), item.summaryHtml) != Result::Ok ||
      atomHtml(m, childNamed(m, e, "content"), item.contentHtml) != Result::Ok) {
    return Result::NoMemory;
  }
  return Result::Ok;
}

NodeId encodedOf(const Markup& m, NodeId e) {
  for (NodeId c = m.firstChild(e); c != kNoNode; c = m.nextSibling(c)) {
    if (m.isElement(c, "content:encoded")) return c;
  }
  return kNoNode;
}

Result rssItem(const Markup& m, NodeId e, std::string_view baseUrl, FeedItem& item) {
  const NodeId guidEl = childNamed(m, e, "guid");
  const Str guidText = m.cleanTextOf(guidEl, kFieldMaxBytes);
  const Str linkText = m.cleanTextOf(childNamed(m, e, "link"), kFieldMaxBytes + 1);
  if (!linkText.empty()) {
    item.link = linkOf(std::string_view(linkText.data(), linkText.size()), baseUrl);
  } else if (guidEl != kNoNode && fold(m.attrOr(guidEl, "ispermalink")) != "false" &&
             isHttpUrl(std::string_view(guidText.data(), guidText.size()))) {
    item.link = guidText;  // an absent isPermaLink counts as true
  }
  item.guid = guidText.empty() ? cleanCut(m.attrOr(e, "rdf:about"), kFieldMaxBytes) : guidText;
  item.title = m.cleanTextOf(childNamed(m, e, "title"), kFieldMaxBytes);
  const NodeId creator = childNamed(m, e, "creator");
  item.author = m.cleanTextOf(m.textLength(creator) > 0 ? creator : childNamed(m, e, "author"), kFieldMaxBytes);
  item.date = dateOf(m, childNamed(m, e, "pubdate"), childNamed(m, e, "date"));
  if (m.textOf(childNamed(m, e, "description"), item.summaryHtml) != Result::Ok ||
      m.textOf(encodedOf(m, e), item.contentHtml) != Result::Ok) {
    return Result::NoMemory;
  }
  return Result::Ok;
}

// The item elements of `parent` named `n`.
bool collectItems(const Markup& m, NodeId parent, std::string_view n, TryBuf<NodeId>& out) {
  for (NodeId e = m.firstChild(parent); e != kNoNode; e = m.nextSibling(e)) {
    if (isNamed(m, e, n) && !out.push(e)) return false;
  }
  return true;
}

bool asciiSpace(uint8_t b) { return b == 0x09 || b == 0x0a || b == 0x0b || b == 0x0c || b == 0x0d || b == 0x20; }
bool labelChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
         c == ':' || c == '-';
}

// Matches \s at s[i] for the text being searched: `latin1` text is the
// first bytes of a document read as windows-1252, where 0xA0 is a space;
// otherwise s is UTF-8.
size_t spaceLen(std::string_view s, size_t i, bool latin1) {
  if (i >= s.size()) return 0;
  const auto b = static_cast<uint8_t>(s[i]);
  if (latin1) return asciiSpace(b) || b == 0xa0 ? 1 : 0;
  size_t next = i;
  return isJsSpace(nextCodePoint(s, next)) ? next - i : 0;
}

size_t skipSpaces(std::string_view s, size_t i, bool latin1) {
  for (size_t len = spaceLen(s, i, latin1); len; len = spaceLen(s, i, latin1)) i += len;
  return i;
}

bool foldedAt(std::string_view s, size_t i, std::string_view word) {
  if (i + word.size() > s.size()) return false;
  for (size_t k = 0; k < word.size(); k++) {
    if (lower(s[i + k]) != word[k]) return false;
  }
  return true;
}

// The tail `\s*=\s*` + quote + `([\w.:-]+)` after a keyword at `i`; the
// quote is optional unless `quoteRequired`. Empty when it doesn't match.
Str labelAfter(std::string_view s, size_t i, bool latin1, bool quoteRequired) {
  i = skipSpaces(s, i, latin1);
  if (i >= s.size() || s[i] != '=') return Str();
  i = skipSpaces(s, i + 1, latin1);
  if (i < s.size() && (s[i] == '"' || s[i] == '\'')) {
    i++;
  } else if (quoteRequired) {
    return Str();
  }
  const size_t start = i;
  while (i < s.size() && labelChar(s[i])) i++;
  return fold(s.substr(start, i - start));
}

// /charset\s*=\s*["']?([\w.:-]+)/i, the first match.
Str charsetParam(std::string_view s, bool latin1, size_t from, size_t to) {
  for (size_t p = from; p + 7 <= to; p++) {
    if (!foldedAt(s, p, "charset")) continue;
    Str label = labelAfter(s, p + 7, latin1, false);
    if (!label.empty()) return label;
  }
  return Str();
}

// The last match of `word` + labelAfter() starting in [from, to).
Str lastLabel(std::string_view s, std::string_view word, size_t from, size_t to, bool quoteRequired) {
  for (size_t p = to; p-- > from;) {
    if (!foldedAt(s, p, word)) continue;
    Str label = labelAfter(s, p + word.size(), true, quoteRequired);
    if (!label.empty()) return label;
  }
  return Str();
}

constexpr uint16_t kCp1252High[32] = {0x20ac, 0x0081, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
                                      0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008d, 0x017d, 0x008f,
                                      0x0090, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
                                      0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x009d, 0x017e, 0x0178};

// The WHATWG labels of windows-1252 (ISO-8859-1 and ASCII included).
bool cp1252Label(std::string_view label) {
  constexpr const char* kLabels[] = {"ansi_x3.4-1968", "ascii",           "cp1252",     "cp819",     "csisolatin1",
                                     "ibm819",         "iso-8859-1",      "iso-ir-100", "iso8859-1", "iso88591",
                                     "iso_8859-1",     "iso_8859-1:1987", "l1",         "latin1",    "us-ascii",
                                     "windows-1252",   "x-cp1252"};
  for (const char* l : kLabels) {
    if (label == l) return true;
  }
  return false;
}

// ISO-8859-15 (Latin-9): Latin-1 with the euro and seven other letters.
bool latin9Label(std::string_view label) {
  constexpr const char* kLabels[] = {"csisolatin9", "iso-8859-15", "iso8859-15", "iso885915", "iso_8859-15", "l9"};
  for (const char* l : kLabels) {
    if (label == l) return true;
  }
  return false;
}

template <typename Out>
void decodeLatin9(Out& out, std::string_view bytes) {
  for (const char c : bytes) {
    const auto b = static_cast<uint8_t>(c);
    uint32_t cp = b;
    switch (b) {
      case 0xa4:
        cp = 0x20ac;
        break;
      case 0xa6:
        cp = 0x0160;
        break;
      case 0xa8:
        cp = 0x0161;
        break;
      case 0xb4:
        cp = 0x017d;
        break;
      case 0xb8:
        cp = 0x017e;
        break;
      case 0xbc:
        cp = 0x0152;
        break;
      case 0xbd:
        cp = 0x0153;
        break;
      case 0xbe:
        cp = 0x0178;
        break;
      default:
        break;
    }
    putUtf8(out, cp);
  }
}

template <typename Out>
void decodeCp1252(Out& out, std::string_view bytes) {
  for (const char c : bytes) {
    const auto b = static_cast<uint8_t>(c);
    putUtf8(out, b >= 0x80 && b < 0xa0 ? kCp1252High[b - 0x80] : b);
  }
}

// The WHATWG UTF-8 decoder: a leading byte-order mark dropped, each bad
// sequence replaced by one U+FFFD.
template <typename Out>
void decodeUtf8(Out& out, std::string_view bytes) {
  size_t i = 0;
  if (bytes.size() >= 3 && static_cast<uint8_t>(bytes[0]) == 0xef && static_cast<uint8_t>(bytes[1]) == 0xbb &&
      static_cast<uint8_t>(bytes[2]) == 0xbf) {
    i = 3;
  }
  uint32_t cp = 0;
  int needed = 0;
  int seen = 0;
  uint8_t lowerBound = 0x80;
  uint8_t upperBound = 0xbf;
  while (i < bytes.size()) {
    const auto b = static_cast<uint8_t>(bytes[i]);
    if (needed == 0) {
      i++;
      if (b < 0x80) {
        out.push_back(static_cast<char>(b));
      } else if (b >= 0xc2 && b <= 0xdf) {
        needed = 1;
        cp = b & 0x1f;
      } else if (b >= 0xe0 && b <= 0xef) {
        if (b == 0xe0) lowerBound = 0xa0;
        if (b == 0xed) upperBound = 0x9f;
        needed = 2;
        cp = b & 0x0f;
      } else if (b >= 0xf0 && b <= 0xf4) {
        if (b == 0xf0) lowerBound = 0x90;
        if (b == 0xf4) upperBound = 0x8f;
        needed = 3;
        cp = b & 0x07;
      } else {
        putUtf8(out, 0xfffd);
      }
      continue;
    }
    if (b < lowerBound || b > upperBound) {
      // The byte starts afresh; only the broken sequence becomes U+FFFD.
      cp = 0;
      needed = 0;
      seen = 0;
      lowerBound = 0x80;
      upperBound = 0xbf;
      putUtf8(out, 0xfffd);
      continue;
    }
    i++;
    lowerBound = 0x80;
    upperBound = 0xbf;
    cp = (cp << 6) | (b & 0x3f);
    if (++seen == needed) {
      putUtf8(out, cp);
      cp = 0;
      needed = 0;
      seen = 0;
    }
  }
  if (needed != 0) putUtf8(out, 0xfffd);
}

}  // namespace

Result parseFeed(std::string_view xml, std::string_view baseUrl, Feed& out) {
  out = Feed();
  if (xml.size() >= 3 && xml.substr(0, 3) == "\xef\xbb\xbf") xml.remove_prefix(3);
  Markup m;
  if (m.parse(xml, false) != Result::Ok || !headroom()) return Result::NoMemory;
  NodeId root = kNoNode;
  for (NodeId c = m.firstChild(m.root()); c != kNoNode; c = m.nextSibling(c)) {
    if (!m.isText(c)) {
      root = c;
      break;
    }
  }
  if (root == kNoNode) return Result::Invalid;
  const std::string_view rootName = localName(m.name(root));
  const bool atom = rootName == "feed";
  if (!atom && rootName != "rss" && rootName != "rdf") return Result::Invalid;
  NodeId channel = root;
  TryBuf<NodeId> els;
  if (atom) {
    if (!collectItems(m, root, "entry", els)) return Result::NoMemory;
  } else {
    channel = childNamed(m, root, "channel");
    if (channel == kNoNode) channel = root;
    // RSS 1.0 puts items beside the channel. As in news-core.js, a feed with
    // no channel lists them twice; the index then keeps one per key.
    if (!collectItems(m, channel, "item", els) || (rootName == "rdf" && !collectItems(m, root, "item", els))) {
      return Result::NoMemory;
    }
  }
  // The limits of FORMAT.md: a cut parse may have cut its last item.
  if (m.truncated() && !els.empty()) els.shrink(els.size() - 1);
  const size_t count = els.size() < kMaxItems ? els.size() : kMaxItems;
  {
    // Item slots are taken up front; growth would abort when PSRAM is short.
    void* probe = pim::psramTryAlloc(count * sizeof(FeedItem) + 1);
    if (probe == nullptr) return Result::NoMemory;
    pim::psramFree(probe);
    out.items.reserve(count);
  }
  size_t html = 0;
  for (size_t k = 0; k < count; k++) {
    // Each item's small strings (fields, URL work) use the aborting allocator.
    if (!headroom()) return Result::NoMemory;
    FeedItem item;
    if ((atom ? atomItem(m, els[k], baseUrl, item) : rssItem(m, els[k], baseUrl, item)) != Result::Ok) {
      return Result::NoMemory;
    }
    html += item.summaryHtml.size() + item.contentHtml.size();
    if (html > kItemsHtmlCap) break;
    out.items.push_back(std::move(item));
  }
  if (atom) {
    out.type = FeedType::Atom;
    out.title = m.cleanTextOf(childNamed(m, root, "title"), kFieldMaxBytes);
    out.language = cleanCut(m.attrOr(root, "xml:lang"), kFieldMaxBytes);
  } else {
    out.type = rootName == "rss" ? FeedType::Rss : FeedType::Rdf;
    out.title = m.cleanTextOf(childNamed(m, channel, "title"), kFieldMaxBytes);
    out.language = m.cleanTextOf(childNamed(m, channel, "language"), kFieldMaxBytes);
  }
  return Result::Ok;
}

Str itemKey(const FeedItem& item) {
  if (!item.guid.empty()) return item.guid;
  if (!item.link.empty()) return item.link;
  Str key("title:");
  key.append(item.title);
  key.push_back('|');
  key.append(item.date);
  return key;
}

Str declaredCharset(std::string_view head, std::string_view contentType) {
  Str label = charsetParam(contentType, false, 0, contentType.size());
  if (!label.empty()) return label;
  const std::string_view s = head.substr(0, 2048);
  // /^\s*<\?xml[^>]*encoding\s*=\s*["']([\w.:-]+)/i: the last match before
  // the declaration's first '>'.
  const size_t lead = skipSpaces(s, 0, true);
  if (foldedAt(s, lead, "<?xml")) {
    const size_t from = lead + 5;
    const size_t gt = s.find('>', from);
    label = lastLabel(s, "encoding", from, gt == std::string_view::npos ? s.size() : gt, true);
    if (!label.empty()) return label;
  }
  // /<meta[^>]+charset\s*=\s*["']?([\w.:-]+)/i: the first <meta that has
  // one, and in it the last before its '>'.
  for (size_t p = 0; p + 5 <= s.size(); p++) {
    if (!foldedAt(s, p, "<meta")) continue;
    const size_t gt = s.find('>', p + 5);
    label = lastLabel(s, "charset", p + 6, gt == std::string_view::npos ? s.size() : gt, false);
    if (!label.empty()) return label;
  }
  return Str();
}

bool decodeBytes(std::string_view bytes, std::string_view contentType, Str& out) {
  out.clear();
  const Str label = declaredCharset(bytes.substr(0, 2048), contentType);
  const std::string_view l(label.data(), label.size());
  // Sized exactly first: a single-byte charset can triple in UTF-8.
  auto decode = [&](auto& sink) {
    if (cp1252Label(l)) {
      decodeCp1252(sink, bytes);
    } else if (latin9Label(l)) {
      decodeLatin9(sink, bytes);
    } else {
      decodeUtf8(sink, bytes);
    }
  };
  CountSink count;
  decode(count);
  if (!tryReserve(out, count.n)) return false;
  decode(out);
  return true;
}

}  // namespace news

#endif
