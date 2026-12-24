#pragma once

// The lenient XML/HTML parser of plugins/news/news-core.js (parseMarkup),
// ported so the plugin and the built-in app read feeds and pages the same
// way. Nesting deeper than kMaxDepth is flattened into the parent, as in
// news-core.js; every walk here is iterative anyway.
//
// The tree is a compact arena: one string pool for names, text and
// attributes (reserved at the source's size, which bounds it), 28-byte nodes
// with linked children, 16-byte attributes. All three come from
// psramTryAlloc, so a parse that doesn't fit in PSRAM fails instead of
// aborting. The limits of FORMAT.md "Limits" apply, as in news-core.js: past
// kMaxElements nodes or kMaxAttrs attributes the parse is cut (later tags
// skipped, their text kept and joined where it can be; truncated() says so),
// at most kMaxNodes nodes, kMaxElementAttrs attributes per element. Worst
// case: the source's size plus about 1.8 MB of nodes and 1 MB of attributes.
#include <PimMemory.h>

#include <cstdint>
#include <string_view>
#include <vector>

#include "NewsBuffer.h"
#include "NewsText.h"

namespace news {

constexpr size_t kMaxDepth = 256;

template <typename T>
using Vec = std::vector<T, pim::PsramAllocator<T>>;

using NodeId = uint32_t;
constexpr NodeId kNoNode = 0xffffffffu;

class Markup {
 public:
  static constexpr size_t kMaxNodes = 65536;
  static constexpr size_t kMaxElements = kMaxNodes - 4096;
  static constexpr size_t kMaxAttrs = 65536;
  static constexpr size_t kMaxElementAttrs = 64;

  Markup() = default;

  // Parses `src` into a new tree; `html` turns on HTML's void elements,
  // raw-text elements and implied ends. NoMemory (and an empty document)
  // when PSRAM runs out.
  Result parse(std::string_view src, bool html);
  bool truncated() const { return cut; }

  NodeId root() const { return 0; }
  size_t size() const { return nodes.size(); }
  bool isText(NodeId id) const { return nodes[id].text != 0; }
  // An element's lower-case name ("#doc" for the root), or a text's text.
  std::string_view name(NodeId id) const { return view(nodes[id].off, nodes[id].len); }
  std::string_view text(NodeId id) const { return name(id); }
  NodeId firstChild(NodeId id) const { return nodes[id].first; }
  NodeId nextSibling(NodeId id) const { return nodes[id].next; }
  bool isElement(NodeId id, std::string_view n) const { return !isText(id) && name(id) == n; }

  // Attributes in JavaScript property order (integer-like names first).
  size_t attrCount(NodeId id) const { return nodes[id].attrCount; }
  std::string_view attrKey(NodeId id, size_t k) const;
  std::string_view attrValue(NodeId id, size_t k) const;
  // False when the element has no such attribute.
  bool attr(NodeId id, std::string_view key, std::string_view& value) const;
  // The attribute's value, or "" when absent (JavaScript's `attrs.x || ''`).
  std::string_view attrOr(NodeId id, std::string_view key) const;

  // Keeps only the children for which keep(child) is true.
  template <typename Keep>
  void filterChildren(NodeId id, Keep keep) {
    NodeId prev = kNoNode;
    NodeId c = nodes[id].first;
    nodes[id].first = kNoNode;
    nodes[id].last = kNoNode;
    while (c != kNoNode) {
      const NodeId next = nodes[c].next;
      nodes[c].next = kNoNode;
      if (keep(c)) {
        if (prev == kNoNode) {
          nodes[id].first = c;
        } else {
          nodes[prev].next = c;
        }
        prev = c;
        nodes[id].last = c;
      }
      c = next;
    }
  }

  // news-core.js textOf(): text below `id`, skipping script and style. At
  // most the source's size; NoMemory when PSRAM has no room for it.
  Result textOf(NodeId id, Str& out) const;
  // Its length in bytes, without building it.
  size_t textLength(NodeId id) const;
  // utf8Cut(clean(textOf(id)), maxBytes), reading only as much as it needs.
  Str cleanTextOf(NodeId id, size_t maxBytes) const;
  // news-core.js serializeChildren(): the markup of each child of `id`
  // through a CappedWriter.
  void serializeChildren(NodeId id, CappedWriter& w) const;
  // The same into a new string; NoMemory when PSRAM has no room for it.
  Result serializeChildren(NodeId id, size_t cap, Str& out) const;
  // The first element below `id` in document order named `name`.
  NodeId findFirst(NodeId id, std::string_view name) const;

 private:
  struct Node {
    uint32_t off = 0;  // name or text in the pool
    uint32_t len = 0;
    uint32_t first = kNoNode;
    uint32_t last = kNoNode;
    uint32_t next = kNoNode;
    uint32_t attrStart = 0;
    uint16_t attrCount = 0;
    uint8_t text = 0;
  };
  struct Attr {
    uint32_t keyOff, keyLen, valOff, valLen;
  };

  std::string_view view(uint32_t off, uint32_t len) const { return std::string_view(pool.data() + off, len); }
  bool addNode(uint32_t off, uint32_t len, bool text, NodeId& id);
  // Calls fn(text) for each text below `id` in order, skipping script and
  // style, until fn returns false.
  template <typename Fn>
  void forEachText(NodeId id, Fn fn) const;
  void appendChild(NodeId parent, NodeId child);
  void reset();

  TryBuf<char> pool;
  TryBuf<Node> nodes;
  TryBuf<Attr> attrs;
  bool cut = false;
};

// The part of a name after its namespace prefix.
std::string_view localName(std::string_view name);
// news-core.js child(): the first element child named `name` with or
// without a prefix, preferring the unprefixed one; kNoNode when none.
NodeId childNamed(const Markup& m, NodeId id, std::string_view name);

}  // namespace news
