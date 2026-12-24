#if !defined(ARDUINO) || CROSSPDA_NEWS

#include "NewsArticle.h"

#include <algorithm>

#include "NewsInternal.h"
#include "NewsMarkup.h"

namespace news {

namespace {

constexpr const char* kDrop[] = {"script", "style",    "nav",     "aside",  "form",   "iframe", "noscript",
                                 "svg",    "img",      "picture", "video",  "audio",  "button", "input",
                                 "select", "textarea", "header",  "footer", "figure", "canvas", "object",
                                 "embed",  "template", "head",    "title",  "meta",   "link"};
constexpr const char* kKeep[] = {"p",     "br", "h1",         "h2",  "h3",         "h4", "h5", "h6",     "ul",
                                 "ol",    "li", "blockquote", "pre", "code",       "em", "i",  "strong", "b",
                                 "a",     "hr", "sub",        "sup", "dl",         "dt", "dd", "table",  "thead",
                                 "tbody", "tr", "td",         "th",  "figcaption", "u",  "s",  "small"};
constexpr const char* kBlock[] = {"p",  "h1",         "h2",  "h3", "h4", "h5",    "h6",        "ul",
                                  "ol", "blockquote", "pre", "hr", "dl", "table", "figcaption"};
// Words in class or id that mark page furniture rather than the article.
constexpr const char* kJunkWords[] = {"comment", "share",      "social",  "related", "promo", "advert",
                                      "cookie",  "newsletter", "sidebar", "footer",  "menu"};

template <size_t N>
bool inSet(const char* const (&set)[N], std::string_view name) {
  for (const char* s : set) {
    if (name == s) return true;
  }
  return false;
}

char lower(char c) { return asciiLower(c); }

bool isAsciiSpace(char c) { return c == '\t' || c == '\n' || c == '\f' || c == '\r' || c == ' '; }

bool hasNonSpace(std::string_view s) {
  for (const char c : s) {
    if (!isAsciiSpace(c)) return true;
  }
  return false;
}

// The token `t` is a junk word, optionally with a plural "s" (ASCII case
// folded, as the /i pattern in news-core.js does).
bool junkToken(std::string_view t) {
  for (const char* w : kJunkWords) {
    const std::string_view word(w);
    if (t.size() != word.size() && t.size() != word.size() + 1) continue;
    bool same = true;
    for (size_t k = 0; k < word.size() && same; k++) same = lower(t[k]) == word[k];
    if (same && (t.size() == word.size() || lower(t.back()) == 's')) return true;
  }
  return false;
}

// /(^|[\s_-])(comment|...|menu)s?([\s_-]|$)/i on class + " " + id: some
// token between separators is a junk word.
bool junkClass(const Markup& m, NodeId el) {
  const std::string_view parts[2] = {m.attrOr(el, "class"), m.attrOr(el, "id")};
  for (const std::string_view s : parts) {
    size_t i = 0;
    size_t start = 0;
    while (i <= s.size()) {
      size_t len = 1;
      bool sep = i == s.size();
      if (!sep) {
        if (s[i] == '_' || s[i] == '-') {
          sep = true;
        } else {
          size_t next = i;
          sep = isJsSpace(nextCodePoint(s, next));
          len = next - i;
        }
      }
      if (sep) {
        if (i > start && junkToken(s.substr(start, i - start))) return true;
        start = i + len;
      }
      i += len;
    }
  }
  return false;
}

bool isBreak(std::string_view name) { return name == "br" || name == "hr"; }

// The UTF-16 length of clean(s), without building it.
size_t cleanUtf16Length(std::string_view s) {
  size_t units = 0;
  bool pendingSpace = false;
  bool any = false;
  size_t i = 0;
  while (i < s.size()) {
    if (isAsciiSpace(s[i])) {
      pendingSpace = any;
      i++;
      continue;
    }
    if (pendingSpace) units++;
    pendingSpace = false;
    any = true;
    units += nextCodePoint(s, i) >= 0x10000 ? 2 : 1;
  }
  return units;
}

// Writes the opening tag of kept element `el` after `prefix` if it and its
// closing tag fit. Only a link's http(s) href is kept.
bool openKept(const Markup& in, NodeId el, CappedWriter& w, std::string_view prefix) {
  const std::string_view name = in.name(el);
  std::string_view href;
  if (name == "a") {
    href = jsTrim(in.attrOr(el, "href"));
    if (!isHttpUrl(href)) href = std::string_view();
  }
  const bool hasHref = !href.empty();
  const size_t openBytes = prefix.size() + name.size() + 2 + (hasHref ? 8 + escapedLength(href) : 0);
  if (!w.open(openBytes, name.size() + 3)) return false;
  w.out.append(prefix.data(), prefix.size());
  w.out.push_back('<');
  w.out.append(name.data(), name.size());
  if (hasHref) {
    w.out.append(" href=\"");
    appendEscapedXml(w.out, href);
    w.out.push_back('"');
  }
  w.out.push_back('>');
  return true;
}

void closeKept(const Markup& in, NodeId el, CappedWriter& w) {
  w.out.append("</");
  w.out.append(in.name(el));
  w.out.push_back('>');
}

// A br or hr, self-closed, after `prefix`.
void writeBreak(const Markup& in, NodeId el, CappedWriter& w, std::string_view prefix) {
  const std::string_view name = in.name(el);
  if (!w.open(prefix.size() + name.size() + 3, 0)) return;
  w.out.append(prefix.data(), prefix.size());
  w.out.push_back('<');
  w.out.append(name.data(), name.size());
  w.out.append("/>");
}

// news-core.js sanitizeNode() and writeXhtml() in one pass: the sanitised
// children of `parent`, written straight from the parsed tree (dropped
// elements skipped, unkept ones unwrapped).
void writeChildren(const Markup& in, NodeId parent, CappedWriter& w) {
  struct Frame {
    NodeId next;
    NodeId kept;  // the element to close afterwards, or kNoNode if unwrapped
  };
  Vec<Frame> stack;
  stack.push_back({in.firstChild(parent), kNoNode});
  while (!stack.empty()) {
    Frame& f = stack.back();
    if (f.next == kNoNode || w.full()) {
      const NodeId kept = f.kept;
      stack.pop_back();
      if (kept != kNoNode) closeKept(in, kept, w);
      continue;
    }
    const NodeId c = f.next;
    f.next = in.nextSibling(c);
    if (in.isText(c)) {
      w.text(in.text(c));
      continue;
    }
    const std::string_view name = in.name(c);
    if (inSet(kDrop, name)) continue;
    if (!inSet(kKeep, name)) {
      stack.push_back({in.firstChild(c), kNoNode});
    } else if (isBreak(name)) {
      writeBreak(in, c, w, "");
    } else if (openKept(in, c, w, "")) {
      stack.push_back({in.firstChild(c), c});
    }
  }
}

// One kept element (or text) inside a paragraph run.
void writeRunItem(const Markup& in, NodeId n, CappedWriter& w) {
  if (in.isText(n)) {
    w.text(in.text(n));
  } else if (isBreak(in.name(n))) {
    writeBreak(in, n, w, "");
  } else if (openKept(in, n, w, "")) {
    writeChildren(in, n, w);
    closeKept(in, n, w);
  }
}

// The top level of sanitizeNode() over the children of `from`: texts and
// kept elements in order, unkept containers unwrapped.
bool collectTop(const Markup& in, NodeId from, TryBuf<NodeId>& top) {
  Vec<NodeId> resume;
  NodeId c = in.firstChild(from);
  while (true) {
    if (c == kNoNode) {
      if (resume.empty()) return true;
      c = resume.back();
      resume.pop_back();
      continue;
    }
    const NodeId next = in.nextSibling(c);
    if (in.isText(c) || inSet(kKeep, in.name(c))) {
      if (!top.push(c)) return false;
    } else if (!inSet(kDrop, in.name(c))) {
      resume.push_back(next);
      c = in.firstChild(c);
      continue;
    }
    c = next;
  }
}

// True when the sanitised form of `n` has text other than whitespace.
bool hasSanitizedText(const Markup& in, NodeId n) {
  if (in.isText(n)) return hasNonSpace(in.text(n));
  Vec<NodeId> resume;
  NodeId c = in.firstChild(n);
  while (true) {
    if (c == kNoNode) {
      if (resume.empty()) return false;
      c = resume.back();
      resume.pop_back();
      continue;
    }
    if (in.isText(c)) {
      if (hasNonSpace(in.text(c))) return true;
      c = in.nextSibling(c);
    } else if (inSet(kDrop, in.name(c))) {
      c = in.nextSibling(c);
    } else {
      resume.push_back(in.nextSibling(c));
      c = in.firstChild(c);
    }
  }
}

// A pre-order search for the first element matching `pred`.
template <typename Pred>
NodeId findIf(const Markup& m, Pred pred) {
  Vec<NodeId> resume;
  NodeId c = m.firstChild(m.root());
  while (true) {
    if (c == kNoNode) {
      if (resume.empty()) return kNoNode;
      c = resume.back();
      resume.pop_back();
      continue;
    }
    if (m.isText(c)) {
      c = m.nextSibling(c);
      continue;
    }
    if (pred(c)) return c;
    resume.push_back(m.nextSibling(c));
    c = m.firstChild(c);
  }
}

// TryBuf filled with `n` zeros.
template <typename T>
bool zeroed(TryBuf<T>& buf, size_t n) {
  if (!buf.reserve(n)) return false;
  for (size_t k = 0; k < n; k++) buf.push(T());
  return true;
}

}  // namespace

bool sanitizeHtml(std::string_view html, Str& out) {
  out.clear();
  Markup doc;
  if (doc.parse(html, true) != Result::Ok || !headroom()) return false;
  NodeId body = doc.findFirst(doc.root(), "body");
  if (body == kNoNode) body = doc.root();
  TryBuf<NodeId> top;
  const size_t estimate = 8 * html.size() + 64;
  if (!collectTop(doc, body, top) || !tryReserve(out, estimate < kOutputCap ? estimate : kOutputCap) || !headroom()) {
    return false;
  }
  // blockify(): loose inline runs become <p>, a top-level <li> a <p>; one
  // block per line.
  CappedWriter w(out, kOutputCap);
  bool first = true;
  auto prefix = [&]() -> std::string_view {
    const bool wasFirst = first;
    first = false;
    return wasFirst ? std::string_view() : std::string_view("\n");
  };
  auto flushRun = [&](size_t from, size_t to) {
    bool text = false;
    for (size_t k = from; k < to && !text; k++) text = hasSanitizedText(doc, top[k]);
    if (!text) return;
    const std::string_view pre = prefix();
    if (!w.open(pre.size() + 3, 4)) return;
    w.out.append(pre.data(), pre.size());
    w.out.append("<p>");
    for (size_t k = from; k < to && !w.full(); k++) writeRunItem(doc, top[k], w);
    w.out.append("</p>");
  };
  size_t run = 0;
  for (size_t k = 0; k < top.size(); k++) {
    const NodeId n = top[k];
    if (doc.isText(n)) continue;
    const std::string_view name = doc.name(n);
    const bool li = name == "li";
    if (!li && !inSet(kBlock, name)) continue;
    flushRun(run, k);
    run = k + 1;
    const std::string_view pre = prefix();
    if (li) {
      if (w.open(pre.size() + 3, 4)) {
        w.out.append(pre.data(), pre.size());
        w.out.append("<p>");
        writeChildren(doc, n, w);
        w.out.append("</p>");
      }
    } else if (isBreak(name)) {
      writeBreak(doc, n, w, pre);
    } else if (openKept(doc, n, w, pre)) {
      writeChildren(doc, n, w);
      closeKept(doc, n, w);
    }
  }
  flushRun(run, top.size());
  return true;
}

bool hasText(std::string_view html) {
  // /<[^<>]*>/g removed, then any non-space left. Linear: a '<' that isn't
  // closed before the next '<' stays as text.
  size_t i = 0;
  while (i < html.size()) {
    const char c = html[i];
    if (c == '<') {
      const size_t j = html.find_first_of("<>", i + 1);
      if (j != std::string_view::npos && html[j] == '>') {
        i = j + 1;
        continue;
      }
      return true;
    }
    if (!isAsciiSpace(c)) return true;
    i++;
  }
  return false;
}

Result extractArticle(std::string_view pageHtml, ExtractedArticle& out) {
  out = ExtractedArticle();
  Str inner;
  {
    // The page's tree and scores are freed before the result is sanitised.
    Markup doc;
    if (doc.parse(pageHtml, true) != Result::Ok || !headroom()) return Result::NoMemory;
    const NodeId og = findIf(doc, [&](NodeId e) {
      return doc.name(e) == "meta" &&
             (doc.attrOr(e, "property") == "og:title" || doc.attrOr(e, "name") == "twitter:title");
    });
    if (og != kNoNode) {
      out.title = cleanCut(doc.attrOr(og, "content"), kFieldMaxBytes);
    } else {
      out.title = doc.cleanTextOf(doc.findFirst(doc.root(), "title"), kFieldMaxBytes);
    }

    // prune(): drop page furniture everywhere. The work list can hold every
    // element, so it comes from psramTryAlloc too.
    {
      TryBuf<NodeId> todo;
      if (!todo.push(doc.root())) return Result::NoMemory;
      while (!todo.empty()) {
        const NodeId el = todo.back();
        todo.shrink(todo.size() - 1);
        doc.filterChildren(
            el, [&](NodeId c) { return doc.isText(c) || (!inSet(kDrop, doc.name(c)) && !junkClass(doc, c)); });
        for (NodeId c = doc.firstChild(el); c != kNoNode; c = doc.nextSibling(c)) {
          if (!doc.isText(c) && !todo.push(c)) return Result::NoMemory;
        }
      }
    }

    // measure(): text and link-text length below each element, post-order.
    // Lengths are UTF-16 units of the cleaned text, as JavaScript counts.
    TryBuf<uint32_t> textLen;
    TryBuf<uint32_t> linkLen;
    TryBuf<double> score;
    TryBuf<uint8_t> scored;
    TryBuf<NodeId> order;
    if (!zeroed(textLen, doc.size()) || !zeroed(linkLen, doc.size()) || !zeroed(score, doc.size()) ||
        !zeroed(scored, doc.size()) || !headroom()) {
      return Result::NoMemory;
    }
    {
      struct Frame {
        NodeId el;
        NodeId next;
        bool inLink;
      };
      Vec<Frame> stack;
      stack.push_back({doc.root(), doc.firstChild(doc.root()), false});
      while (!stack.empty()) {
        Frame& f = stack.back();
        if (f.next == kNoNode) {
          const NodeId done = f.el;
          stack.pop_back();
          if (!stack.empty()) {
            textLen[stack.back().el] += textLen[done];
            linkLen[stack.back().el] += linkLen[done];
          }
          continue;
        }
        const NodeId c = f.next;
        f.next = doc.nextSibling(c);
        if (doc.isText(c)) {
          const std::string_view parent = doc.name(f.el);
          if (parent == "script" || parent == "style") continue;
          const auto n = static_cast<uint32_t>(cleanUtf16Length(doc.text(c)));
          textLen[f.el] += n;
          if (f.inLink) linkLen[f.el] += n;
        } else {
          const bool inLink = f.inLink || doc.name(c) == "a";
          stack.push_back({c, doc.firstChild(c), inLink});
        }
      }
    }

    // scoreBlocks(): each paragraph credits its parent fully and its
    // grandparent by half. Scores are kept in first-credit order, since the
    // first of equal scores wins.
    bool ok = true;
    auto credit = [&](NodeId el, double v) {
      if (!scored[el]) {
        scored[el] = 1;
        ok = order.push(el) && ok;
      }
      score[el] += v;
    };
    {
      struct Frame {
        NodeId el;
        NodeId parent;
        NodeId next;
      };
      Vec<Frame> stack;
      stack.push_back({doc.root(), kNoNode, doc.firstChild(doc.root())});
      while (!stack.empty()) {
        Frame& f = stack.back();
        if (f.next == kNoNode) {
          stack.pop_back();
          continue;
        }
        const NodeId c = f.next;
        f.next = doc.nextSibling(c);
        if (doc.isText(c)) continue;
        const NodeId el = f.el;
        const NodeId parent = f.parent;
        const std::string_view name = doc.name(c);
        if ((name == "p" || name == "pre" || name == "blockquote") && textLen[c] >= 25) {
          const double text = textLen[c];
          const double value = text * (1 - std::min(0.9, linkLen[c] / text));
          if (el != doc.root()) credit(el, value);
          if (parent != kNoNode && parent != doc.root()) credit(parent, value / 2);
        }
        stack.push_back({c, el, doc.firstChild(c)});
      }
    }
    if (!ok) return Result::NoMemory;
    NodeId best = kNoNode;
    double bestScore = 0;
    for (size_t k = 0; k < order.size(); k++) {
      const NodeId el = order[k];
      const std::string_view name = doc.name(el);
      const double bonus = name == "article" || name == "main" || doc.attrOr(el, "role") == "main" ? 1.25 : 1;
      const double s = score[el] * bonus;
      if (best == kNoNode || s > bestScore) {
        best = el;
        bestScore = s;
      }
    }
    if (best == kNoNode || bestScore < 200) return Result::Invalid;
    if (doc.serializeChildren(best, kOutputCap, inner) != Result::Ok) return Result::NoMemory;
  }
  return sanitizeHtml(std::string_view(inner.data(), inner.size()), out.html) ? Result::Ok : Result::NoMemory;
}

bool itemBody(const FeedItem& item, Str& out) {
  const Str& html = item.contentHtml.empty() ? item.summaryHtml : item.contentHtml;
  return sanitizeHtml(std::string_view(html.data(), html.size()), out);
}

bool summaryOnly(const FeedItem& item) {
  return !hasText(std::string_view(item.contentHtml.data(), item.contentHtml.size()));
}

}  // namespace news

#endif
