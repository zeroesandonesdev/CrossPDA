#if !defined(ARDUINO) || CROSSPDA_NEWS

#include "NewsMarkup.h"

#include <utility>

#include "NewsInternal.h"

namespace news {

namespace {

constexpr const char* kVoid[] = {"area",  "base", "br",   "col",   "embed",  "hr",    "img",
                                 "input", "link", "meta", "param", "source", "track", "wbr"};
constexpr const char* kRaw[] = {"script", "style", "textarea", "title"};
constexpr const char* kAutoCloseP[] = {"p",  "div",    "h1",         "h2",     "h3",    "h4",      "h5",      "h6",
                                       "ul", "ol",     "blockquote", "pre",    "table", "section", "article", "hr",
                                       "dl", "figure", "header",     "footer", "nav",   "aside",   "main",    "form"};

char lower(char c);

// The entry of `set` that `raw` equals under ASCII case folding, or null.
template <size_t N>
const char* foldedIn(const char* const (&set)[N], std::string_view raw) {
  for (const char* s : set) {
    const std::string_view entry(s);
    if (entry.size() != raw.size()) continue;
    bool same = true;
    for (size_t k = 0; k < raw.size() && same; k++) same = lower(raw[k]) == entry[k];
    if (same) return s;
  }
  return nullptr;
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
bool isAsciiAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// JavaScript white space at `i`; `len` gets the character's length.
bool spaceAt(std::string_view s, size_t i, size_t& len) {
  size_t next = i;
  const uint32_t cp = nextCodePoint(s, next);
  len = next - i;
  return isJsSpace(cp);
}

// `stored` (lower case) equals `raw` under ASCII case folding.
bool equalsFolded(std::string_view stored, std::string_view raw) {
  if (stored.size() != raw.size()) return false;
  for (size_t k = 0; k < raw.size(); k++) {
    if (stored[k] != lower(raw[k])) return false;
  }
  return true;
}

// FNV-1a of a name, ASCII case folded.
uint32_t nameHash(std::string_view name) {
  uint32_t h = 2166136261u;
  for (const char c : name) h = (h ^ static_cast<uint8_t>(lower(c))) * 16777619u;
  return h;
}

// A canonical array index ("0", "17", not "017"), which JavaScript lists
// before other property names.
bool integerKey(std::string_view k, uint64_t& value) {
  if (k.empty() || k.size() > 10) return false;
  if (k.size() > 1 && k[0] == '0') return false;
  value = 0;
  for (const char c : k) {
    if (c < '0' || c > '9') return false;
    value = value * 10 + static_cast<uint64_t>(c - '0');
  }
  return value < 4294967295ULL;
}

// One attribute as written: views into the source, decoded when stored.
struct RawAttr {
  const char* key;
  uint32_t keyLen;
  const char* value;
  uint32_t valueLen;
  std::string_view keyView() const { return std::string_view(key, keyLen); }
};

bool sameKey(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t k = 0; k < a.size(); k++) {
    if (lower(a[k]) != lower(b[k])) return false;
  }
  return true;
}

// attrs[key] = value with JavaScript's property order and at most
// kMaxElementAttrs keys.
bool setAttr(TryBuf<RawAttr>& list, std::string_view key, std::string_view value) {
  for (size_t k = 0; k < list.size(); k++) {
    if (sameKey(list[k].keyView(), key)) {
      list[k].value = value.data();
      list[k].valueLen = static_cast<uint32_t>(value.size());
      return true;
    }
  }
  if (list.size() >= Markup::kMaxElementAttrs) return true;
  const RawAttr a{key.data(), static_cast<uint32_t>(key.size()), value.data(), static_cast<uint32_t>(value.size())};
  if (!list.push(a)) return false;
  uint64_t index = 0;
  if (!integerKey(key, index)) return true;
  // An integer-like key moves before the non-integer ones and larger ones.
  size_t pos = 0;
  uint64_t other = 0;
  while (pos + 1 < list.size() && integerKey(list[pos].keyView(), other) && other < index) pos++;
  for (size_t k = list.size() - 1; k > pos; k--) list[k] = list[k - 1];
  list[pos] = a;
  return true;
}

// news-core.js parseAttrs(): the pattern
// ([^\s=/]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))? applied repeatedly.
bool parseAttrs(std::string_view s, TryBuf<RawAttr>& list) {
  list.clear();
  const size_t n = s.size();
  size_t i = 0;
  size_t len = 0;
  while (i < n) {
    if (spaceAt(s, i, len)) {
      i += len;
      continue;
    }
    if (s[i] == '=' || s[i] == '/') {
      i++;
      continue;
    }
    const size_t keyStart = i;
    while (i < n && s[i] != '=' && s[i] != '/' && !spaceAt(s, i, len)) i += len;
    const std::string_view key = s.substr(keyStart, i - keyStart);
    std::string_view value;
    size_t j = i;
    while (j < n && spaceAt(s, j, len)) j += len;
    if (j < n && s[j] == '=') {
      j++;
      while (j < n && spaceAt(s, j, len)) j += len;
      if (j < n) {
        const char q = s[j];
        const size_t close = (q == '"' || q == '\'') ? s.find(q, j + 1) : std::string_view::npos;
        if (close != std::string_view::npos) {
          value = s.substr(j + 1, close - j - 1);
          i = close + 1;
        } else if (q != '>') {
          size_t k = j;
          while (k < n && s[k] != '>' && !spaceAt(s, k, len)) k += len;
          value = s.substr(j, k - j);
          i = k;
        }
      }
    }
    if (!setAttr(list, key, value)) return false;
  }
  return true;
}

// Case-insensitive search for "</name" from `from`.
size_t findClose(std::string_view src, std::string_view name, size_t from) {
  const size_t n = src.size();
  for (size_t p = src.find('<', from); p != std::string_view::npos; p = src.find('<', p + 1)) {
    if (p + 2 + name.size() > n) return std::string_view::npos;
    if (src[p + 1] == '/' && equalsFolded(name, src.substr(p + 2, name.size()))) return p;
  }
  return std::string_view::npos;
}

}  // namespace

void Markup::reset() {
  pool.clear();
  nodes.clear();
  attrs.clear();
  cut = false;
}

bool Markup::addNode(uint32_t off, uint32_t len, bool text, NodeId& id) {
  Node node;
  node.off = off;
  node.len = len;
  node.text = text ? 1 : 0;
  node.attrStart = static_cast<uint32_t>(attrs.size());
  if (!nodes.push(node)) return false;
  id = static_cast<NodeId>(nodes.size() - 1);
  return true;
}

void Markup::appendChild(NodeId parent, NodeId child) {
  Node& p = nodes[parent];
  if (p.last == kNoNode) {
    p.first = child;
  } else {
    nodes[p.last].next = child;
  }
  p.last = child;
}

std::string_view Markup::attrKey(NodeId id, size_t k) const {
  const Attr& a = attrs[nodes[id].attrStart + k];
  return view(a.keyOff, a.keyLen);
}

std::string_view Markup::attrValue(NodeId id, size_t k) const {
  const Attr& a = attrs[nodes[id].attrStart + k];
  return view(a.valOff, a.valLen);
}

bool Markup::attr(NodeId id, std::string_view key, std::string_view& value) const {
  for (size_t k = 0; k < nodes[id].attrCount; k++) {
    if (attrKey(id, k) == key) {
      value = attrValue(id, k);
      return true;
    }
  }
  return false;
}

std::string_view Markup::attrOr(NodeId id, std::string_view key) const {
  std::string_view v;
  return attr(id, key, v) ? v : std::string_view();
}

Result Markup::parse(std::string_view src, bool html) {
  reset();
  // Open elements, with each name's hash and a count of open names per hash
  // bucket, so a close tag that matches nothing is usually rejected at once
  // and otherwise costs one integer compare per open element.
  TryBuf<NodeId> stack;
  TryBuf<uint32_t> hashes;
  TryBuf<uint16_t> buckets;
  TryBuf<RawAttr> scratch;
  bool ok = true;
  // Names, text and attributes never take more bytes than the source.
  NodeId docId = 0;
  ok = pool.reserve(src.size() + 8) && stack.reserve(kMaxDepth + 2) && hashes.reserve(kMaxDepth + 2) &&
       buckets.reserve(256) && scratch.reserve(kMaxElementAttrs) && pool.append("#doc", 4) &&
       addNode(0, 4, false, docId) && stack.push(docId) && hashes.push(0);
  for (size_t k = 0; ok && k < 256; k++) buckets.push(0);
  auto popTo = [&](size_t k) {
    for (size_t j = k; j < stack.size(); j++) buckets[hashes[j] & 255]--;
    stack.shrink(k);
    hashes.shrink(k);
  };
  PoolSink sink{pool};
  // Adds the text written to the pool since `off` under the current element.
  // Past the cut, it joins the text before it where it can.
  auto finishText = [&](size_t off) {
    const size_t len = pool.size() - off;
    if (len == 0) return;
    const NodeId top = stack.back();
    const NodeId last = nodes[top].last;
    if (cut && last != kNoNode && nodes[last].text && nodes[last].off + nodes[last].len == off) {
      nodes[last].len += static_cast<uint32_t>(len);
      return;
    }
    if (nodes.size() >= kMaxNodes) {
      cut = true;
      pool.shrink(off);
      return;
    }
    NodeId id = 0;
    if (!addNode(static_cast<uint32_t>(off), static_cast<uint32_t>(len), true, id)) {
      ok = false;
      return;
    }
    appendChild(top, id);
  };
  auto addDecoded = [&](std::string_view t) {
    const size_t off = pool.size();
    decodeEntitiesTo(sink, t);
    finishText(off);
  };
  auto addRawText = [&](std::string_view t) {
    const size_t off = pool.size();
    sink.append(t.data(), t.size());
    finishText(off);
  };
  const size_t n = src.size();
  size_t i = 0;
  size_t len = 0;
  while (ok && sink.ok && i < n) {
    const size_t lt = src.find('<', i);
    if (lt == std::string_view::npos) {
      addDecoded(src.substr(i));
      break;
    }
    if (lt > i) addDecoded(src.substr(i, lt - i));
    const std::string_view rest = src.substr(lt);
    const char next = lt + 1 < n ? src[lt + 1] : '\0';
    if (rest.substr(0, 4) == "<!--") {
      const size_t end = src.find("-->", lt + 4);
      i = end == std::string_view::npos ? n : end + 3;
    } else if (rest.substr(0, 9) == "<![CDATA[") {
      const size_t end = src.find("]]>", lt + 9);
      addRawText(src.substr(lt + 9, (end == std::string_view::npos ? n : end) - (lt + 9)));
      i = end == std::string_view::npos ? n : end + 3;
    } else if (next == '!' || next == '?') {
      const size_t end = src.find('>', lt);
      i = end == std::string_view::npos ? n : end + 1;
    } else if (next == '/') {
      const size_t end = src.find('>', lt);
      const size_t stop = end == std::string_view::npos ? n : end;
      const std::string_view closeName = jsTrim(src.substr(lt + 2, stop - (lt + 2)));
      i = end == std::string_view::npos ? n : end + 1;
      // The stack is at most kMaxDepth + 1 deep, so this scan is bounded.
      const uint32_t h = nameHash(closeName);
      if (buckets[h & 255] != 0) {
        for (size_t k = stack.size() - 1; k > 0; k--) {
          if (hashes[k] == h && equalsFolded(name(stack[k]), closeName)) {
            popTo(k);
            break;
          }
        }
      }
    } else if (isAsciiAlpha(next)) {
      // The tag's end, skipping quoted attribute values.
      size_t j = lt + 1;
      char quote = 0;
      while (j < n) {
        const char c = src[j];
        if (quote) {
          if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
          quote = c;
        } else if (c == '>') {
          break;
        }
        j++;
      }
      const std::string_view body = src.substr(lt + 1, j - (lt + 1));
      i = j + 1;
      size_t nameLen = 0;
      while (nameLen < body.size() && body[nameLen] != '/' && body[nameLen] != '>' && !spaceAt(body, nameLen, len)) {
        nameLen += len;
      }
      const bool selfClose = !body.empty() && body.back() == '/';
      const std::string_view rawTag = body.substr(0, nameLen);
      const char* rawName = html && !selfClose ? foldedIn(kRaw, rawTag) : nullptr;
      const bool isVoid = html && foldedIn(kVoid, rawTag) != nullptr;
      // The name, lower-cased, at the pool's end.
      const size_t nameOff = pool.size();
      for (size_t k = 0; k < nameLen; k++) sink.push_back(lower(body[k]));
      NodeId el = kNoNode;
      if (!cut && nodes.size() < kMaxElements) {
        const size_t attrEnd = selfClose ? body.size() - 1 : body.size();
        if (!parseAttrs(attrEnd > nameLen ? body.substr(nameLen, attrEnd - nameLen) : std::string_view(), scratch) ||
            !addNode(static_cast<uint32_t>(nameOff), static_cast<uint32_t>(nameLen), false, el)) {
          ok = false;
          break;
        }
        const size_t room = kMaxAttrs - attrs.size();
        for (size_t k = 0; k < scratch.size(); k++) {
          if (k >= room) {
            cut = true;
            break;
          }
          Attr a{};
          a.keyOff = static_cast<uint32_t>(pool.size());
          for (const char c : scratch[k].keyView()) sink.push_back(lower(c));
          a.keyLen = static_cast<uint32_t>(pool.size() - a.keyOff);
          a.valOff = static_cast<uint32_t>(pool.size());
          decodeEntitiesTo(sink, std::string_view(scratch[k].value, scratch[k].valueLen));
          a.valLen = static_cast<uint32_t>(pool.size() - a.valOff);
          if (!attrs.push(a)) {
            ok = false;
            break;
          }
          nodes[el].attrCount++;
        }
        // HTML's implied ends: a block closes an open <p>, an <li> the last <li>.
        if (html && foldedIn(kAutoCloseP, rawTag) && name(stack.back()) == "p") popTo(stack.size() - 1);
        if (html && sameKey(rawTag, "li") && name(stack.back()) == "li") popTo(stack.size() - 1);
        appendChild(stack.back(), el);
      } else {
        pool.shrink(nameOff);  // the tag is skipped, its text kept
        cut = true;
      }
      if (selfClose || isVoid) continue;
      if (rawName) {
        // Searched from here only: linear over the input.
        const size_t close = findClose(src, rawName, i);
        const size_t stop = close == std::string_view::npos ? n : close;
        if (i < stop && el != kNoNode) {
          if (nodes.size() < kMaxNodes) {
            const size_t off = pool.size();
            const std::string_view content = src.substr(i, stop - i);
            if (std::string_view(rawName) == "title" || std::string_view(rawName) == "textarea") {
              decodeEntitiesTo(sink, content);
            } else {
              sink.append(content.data(), content.size());
            }
            NodeId t = 0;
            if (!addNode(static_cast<uint32_t>(off), static_cast<uint32_t>(pool.size() - off), true, t)) {
              ok = false;
              break;
            }
            appendChild(el, t);
          } else {
            cut = true;
          }
        }
        const size_t gt = close == std::string_view::npos ? std::string_view::npos : src.find('>', close);
        i = gt == std::string_view::npos ? n : gt + 1;
        continue;
      }
      if (el != kNoNode && stack.size() <= kMaxDepth) {
        const uint32_t h = nameHash(name(el));
        stack.push(el);
        hashes.push(h);
        buckets[h & 255]++;
      }
    } else {
      addRawText("<");
      i = lt + 1;
    }
  }
  if (!ok || !sink.ok) {
    reset();
    pool.release();
    nodes.release();
    attrs.release();
    return Result::NoMemory;
  }
  return Result::Ok;
}

template <typename Fn>
void Markup::forEachText(NodeId id, Fn fn) const {
  if (id == kNoNode) return;
  if (isText(id)) {
    fn(text(id));
    return;
  }
  if (name(id) == "script" || name(id) == "style") return;
  Vec<NodeId> resume;  // the next sibling at each open level
  NodeId c = firstChild(id);
  while (true) {
    if (c == kNoNode) {
      if (resume.empty()) break;
      c = resume.back();
      resume.pop_back();
      continue;
    }
    if (isText(c)) {
      if (!fn(text(c))) return;
      c = nextSibling(c);
    } else if (name(c) == "script" || name(c) == "style") {
      c = nextSibling(c);
    } else {
      resume.push_back(nextSibling(c));
      c = firstChild(c);
    }
  }
}

size_t Markup::textLength(NodeId id) const {
  size_t n = 0;
  forEachText(id, [&](std::string_view t) {
    n += t.size();
    return true;
  });
  return n;
}

Result Markup::textOf(NodeId id, Str& out) const {
  out.clear();
  if (!tryReserve(out, textLength(id))) return Result::NoMemory;
  forEachText(id, [&](std::string_view t) {
    out.append(t.data(), t.size());
    return true;
  });
  return Result::Ok;
}

Str Markup::cleanTextOf(NodeId id, size_t maxBytes) const {
  // clean() as it goes; past maxBytes plus one character the cut is known.
  Str out;
  bool pending = false;
  forEachText(id, [&](std::string_view t) {
    for (const char c : t) {
      if (c == '\t' || c == '\n' || c == '\f' || c == '\r' || c == ' ') {
        pending = !out.empty();
        continue;
      }
      if (pending) out.push_back(' ');
      pending = false;
      out.push_back(c);
    }
    return out.size() <= maxBytes + 4;
  });
  return out.size() > maxBytes ? utf8Cut(out, maxBytes) : out;
}

void Markup::serializeChildren(NodeId id, CappedWriter& w) const {
  Vec<NodeId> open;
  NodeId c = firstChild(id);
  // Stops at the first thing that doesn't fit, closing what is open.
  while (true) {
    if (c == kNoNode || w.full()) {
      if (open.empty()) break;
      const NodeId e = open.back();
      open.pop_back();
      w.out.append("</");
      w.out.append(name(e));
      w.out.push_back('>');
      c = w.full() ? kNoNode : nextSibling(e);
      continue;
    }
    if (isText(c)) {
      w.text(text(c));
      c = nextSibling(c);
      continue;
    }
    size_t openBytes = name(c).size() + 2;
    for (size_t k = 0; k < attrCount(c); k++) openBytes += attrKey(c, k).size() + 4 + escapedLength(attrValue(c, k));
    if (!w.open(openBytes, name(c).size() + 3)) continue;
    w.out.push_back('<');
    w.out.append(name(c));
    for (size_t k = 0; k < attrCount(c); k++) {
      w.out.push_back(' ');
      w.out.append(attrKey(c, k));
      w.out.append("=\"");
      appendEscapedXml(w.out, attrValue(c, k));
      w.out.push_back('"');
    }
    w.out.push_back('>');
    open.push_back(c);
    c = firstChild(c);
  }
}

Result Markup::serializeChildren(NodeId id, size_t cap, Str& out) const {
  out.clear();
  const size_t estimate = 8 * pool.size() + 64;
  if (!tryReserve(out, estimate < cap ? estimate : cap)) return Result::NoMemory;
  CappedWriter w(out, cap);
  serializeChildren(id, w);
  return Result::Ok;
}

NodeId Markup::findFirst(NodeId id, std::string_view wanted) const {
  Vec<NodeId> resume;
  NodeId c = firstChild(id);
  while (true) {
    if (c == kNoNode) {
      if (resume.empty()) return kNoNode;
      c = resume.back();
      resume.pop_back();
      continue;
    }
    if (isText(c)) {
      c = nextSibling(c);
      continue;
    }
    if (name(c) == wanted) return c;
    resume.push_back(nextSibling(c));
    c = firstChild(c);
  }
}

std::string_view localName(std::string_view name) {
  const size_t k = name.find(':');
  return k == std::string_view::npos ? name : name.substr(k + 1);
}

NodeId childNamed(const Markup& m, NodeId id, std::string_view wanted) {
  if (id == kNoNode) return kNoNode;
  NodeId firstAny = kNoNode;
  for (NodeId c = m.firstChild(id); c != kNoNode; c = m.nextSibling(c)) {
    if (m.isText(c)) continue;
    const std::string_view n = m.name(c);
    if (n == wanted) return c;
    if (firstAny == kNoNode && localName(n) == wanted) firstAny = c;
  }
  return firstAny;
}

}  // namespace news

#endif
