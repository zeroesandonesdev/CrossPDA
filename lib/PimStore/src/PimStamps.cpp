// Field stamps and knowledge vectors (hub-sync design D3, D5).
#include <algorithm>

#include "PimSync.h"

namespace pim {

namespace {

void putU16(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(static_cast<uint8_t>(v));
  out.push_back(static_cast<uint8_t>(v >> 8));
}

// The values of `tag` in `next` and in the checked entry `stored` match, in order.
bool sameField(const Entry& next, const uint8_t* stored, uint32_t storedSize, uint16_t tag) {
  FieldReader reader(stored, storedSize);
  FieldRef ref;
  size_t k = 0;
  auto skip = [&]() {
    while (k < next.fields.size() && next.fields[k].tag != tag) ++k;
  };
  while (reader.next(ref)) {
    if (ref.tag != tag) continue;
    skip();
    if (k == next.fields.size()) return false;
    const std::vector<uint8_t>& value = next.fields[k++].value;
    if (value.size() != ref.length || !std::equal(value.begin(), value.end(), stored + ref.offset)) return false;
  }
  skip();
  return k == next.fields.size();
}

}  // namespace

uint64_t Stamps::of(uint16_t tag) const {
  for (const FieldStamp& f : fields) {
    if (f.tag == tag) return f.version;
  }
  return base;
}

bool readStamps(const uint8_t* entry, const EntryHeader& header, Stamps& out) {
  out.base = header.version;
  out.fields.clear();
  out.body = BodyStamp{header.version, header.origin, 0, 0};
  FieldReader reader(entry, header.size);
  FieldRef ref;
  bool found = false;
  while (!found && reader.next(ref)) found = ref.tag == kStampsTag;
  if (!found || ref.length < 16) return false;
  const uint8_t* p = entry + ref.offset;
  const uint8_t* end = p + ref.length;
  if (getLe64(p) != header.version) return false;  // written back by older firmware: stale
  Stamps s;
  s.base = getLe64(p + 8);
  s.body = BodyStamp{s.base, header.origin, 0, 0};
  int last = -1;
  for (p += 16; p < end;) {
    if (end - p < 10) return false;
    const uint16_t tag = static_cast<uint16_t>(p[0] | p[1] << 8);
    if (tag <= last) return false;
    last = tag;
    if (tag == kBodyTag && header.type == kTypeItem) {
      if (end - p < 34) return false;
      s.body = BodyStamp{getLe64(p + 2), getLe64(p + 10), getLe64(p + 18), getLe64(p + 26)};
      p += 34;
    } else {
      s.fields.push_back({tag, getLe64(p + 2)});
      p += 10;
    }
  }
  out = std::move(s);
  return true;
}

void writeStamps(Entry& next, const Stamps& stamps) {
  auto& fields = next.fields;
  fields.erase(std::remove_if(fields.begin(), fields.end(), [](const Field& f) { return f.tag == kStampsTag; }),
               fields.end());
  Field f;
  f.tag = kStampsTag;
  putLe64(f.value, next.version);
  putLe64(f.value, stamps.base);
  const BodyStamp& b = stamps.body;
  // The body entry is left out only while its implied values are right.
  bool bodyDone = next.type != kTypeItem ||
                  (b.version == stamps.base && b.origin == next.origin && b.basedVersion == 0 && b.basedOrigin == 0);
  auto putBody = [&]() {
    putU16(f.value, kBodyTag);
    putLe64(f.value, b.version);
    putLe64(f.value, b.origin);
    putLe64(f.value, b.basedVersion);
    putLe64(f.value, b.basedOrigin);
    bodyDone = true;
  };
  for (const Stamps::FieldStamp& s : stamps.fields) {
    if (!bodyDone && s.tag > kBodyTag) putBody();
    putU16(f.value, s.tag);
    putLe64(f.value, s.version);
  }
  if (!bodyDone) putBody();
  auto at = std::find_if(fields.begin(), fields.end(), [](const Field& g) { return g.tag > kStampsTag; });
  fields.insert(at, std::move(f));
}

void stampEntry(Entry& next, const uint8_t* stored, const EntryHeader* storedHeader) {
  Stamps out;
  out.base = next.version;
  out.body = BodyStamp{next.version, next.origin, 0, 0};
  if (stored == nullptr) {
    writeStamps(next, out);
    return;
  }
  Stamps old;
  readStamps(stored, *storedHeader, old);
  out.base = old.base;
  const bool item = next.type == kTypeItem;
  PVector<uint16_t> tags;
  for (const Field& f : next.fields) tags.push_back(f.tag);
  FieldReader reader(stored, storedHeader->size);
  FieldRef ref;
  while (reader.next(ref)) tags.push_back(ref.tag);
  for (const Stamps::FieldStamp& f : old.fields) tags.push_back(f.tag);
  std::sort(tags.begin(), tags.end());
  tags.erase(std::unique(tags.begin(), tags.end()), tags.end());
  for (uint16_t tag : tags) {
    // A retired item tag gets no stamp: it goes, and its removal isn't sent (pim-projects D18).
    if (tag == kStampsTag || (item && (tag == kBodyTag || retiredItemTag(tag)))) continue;
    const uint64_t stamp = sameField(next, stored, storedHeader->size, tag) ? old.of(tag) : next.version;
    if (stamp != out.base) out.fields.push_back({tag, stamp});
  }
  out.body = old.body;
  if (item && !sameField(next, stored, storedHeader->size, kBodyTag)) {
    // Consecutive edits on one copy keep the based-on of the first.
    out.body = old.body.origin == next.origin
                   ? BodyStamp{next.version, next.origin, old.body.basedVersion, old.body.basedOrigin}
                   : BodyStamp{next.version, next.origin, old.body.version, old.body.origin};
  }
  writeStamps(next, out);
}

uint64_t vectorGet(const KnowledgeVector& vector, CopyId copy) {
  for (const VectorEntry& e : vector) {
    if (e.copy == copy) return e.version;
  }
  return 0;
}

void vectorRaise(KnowledgeVector& vector, CopyId copy, uint64_t version) {
  auto at = vector.begin();
  while (at != vector.end() && originAbove(copy, at->copy)) ++at;
  if (at != vector.end() && at->copy == copy) {
    at->version = std::max(at->version, version);
  } else {
    vector.insert(at, VectorEntry{copy, version});
  }
}

void encodeVector(const KnowledgeVector& vector, std::vector<uint8_t>& out) {
  putU16(out, static_cast<uint16_t>(vector.size()));
  for (const VectorEntry& e : vector) {
    putLe64(out, e.copy);
    putLe64(out, e.version);
  }
}

bool decodeVector(const uint8_t* data, size_t len, KnowledgeVector& out) {
  if (len < 2) return false;
  const size_t n = data[0] | data[1] << 8;
  if (n > 256 || len != 2 + n * 16) return false;
  KnowledgeVector v;
  for (size_t i = 0; i < n; ++i) {
    const CopyId copy = getLe64(data + 2 + i * 16);
    if (!v.empty() && !originAbove(copy, v.back().copy)) return false;
    v.push_back({copy, getLe64(data + 10 + i * 16)});
  }
  out = std::move(v);
  return true;
}

}  // namespace pim
