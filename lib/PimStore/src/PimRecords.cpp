#include "PimRecords.h"

#include <algorithm>

namespace pim {

namespace {

void addField(Entry& out, uint16_t tag, const uint8_t* data, size_t len) {
  Field f;
  f.tag = tag;
  f.value.assign(data, data + len);
  out.fields.push_back(std::move(f));
}

void addText(Entry& out, uint16_t tag, const PString& s) {
  if (!s.empty()) addField(out, tag, reinterpret_cast<const uint8_t*>(s.data()), s.size());
}

void addUint(Entry& out, uint16_t tag, uint64_t v, int width) {
  uint8_t buf[8];
  for (int i = 0; i < width; ++i) buf[i] = static_cast<uint8_t>(v >> (8 * i));
  addField(out, tag, buf, static_cast<size_t>(width));
}

void addId(Entry& out, uint16_t tag, const RecordId& id) {
  if (!isZeroId(id)) addField(out, tag, id.data(), id.size());
}

// Unknown fields go back in, then every field is put in tag order.
bool finish(Entry& out, const PVector<RawField>& unknown) {
  for (const RawField& f : unknown) addField(out, f.tag, f.value.data(), f.value.size());
  std::stable_sort(out.fields.begin(), out.fields.end(), [](const Field& a, const Field& b) { return a.tag < b.tag; });
  uint64_t size = kEntryMinSize;
  for (const Field& f : out.fields) size += kFieldHeaderSize + f.value.size();
  return size <= kEntryMaxSize;
}

void start(Entry& out, uint8_t type, const RecordId& id) {
  out.type = type;
  out.flags = 0;
  out.id = id;
  out.fields.clear();
}

uint64_t readUint(const uint8_t* p, uint32_t width) {
  uint64_t v = 0;
  for (uint32_t i = 0; i < width; ++i) v |= static_cast<uint64_t>(p[i]) << (8 * i);
  return v;
}

// Walks the fields of a checked entry; `known` returns false for a tag it
// doesn't handle, which is then kept as unknown.
template <typename Known>
uint32_t readFields(const uint8_t* entry, const EntryHeader& header, PVector<RawField>& unknown, Known known) {
  uint32_t wrongSize = 0;
  FieldReader reader(entry, header.size);
  FieldRef ref;
  while (reader.next(ref)) {
    const uint8_t* v = entry + ref.offset;
    bool sizeOk = true;
    if (!known(ref.tag, v, ref.length, sizeOk)) {
      RawField raw;
      raw.tag = ref.tag;
      raw.value.assign(v, v + ref.length);
      unknown.push_back(std::move(raw));
    } else if (!sizeOk) {
      ++wrongSize;
    }
  }
  return wrongSize;
}

bool readId(const uint8_t* v, uint32_t len, RecordId& out) {
  if (len != out.size()) return false;
  std::copy(v, v + len, out.begin());
  return true;
}

}  // namespace

bool isZeroId(const RecordId& id) {
  return std::all_of(id.begin(), id.end(), [](uint8_t b) { return b == 0; });
}

bool sameNameIgnoringCase(const PString& a, const PString& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    char x = a[i], y = b[i];
    if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
    if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
    if (x != y) return false;
  }
  return true;
}

bool encodeNotebook(const Notebook& notebook, Entry& out) {
  start(out, kTypeNotebook, notebook.id);
  addText(out, 1, notebook.name);
  addId(out, 2, notebook.parent);
  addUint(out, 3, static_cast<uint64_t>(notebook.position), 8);
  return finish(out, notebook.unknown);
}

bool encodeTag(const Tag& tag, Entry& out) {
  start(out, kTypeTag, tag.id);
  addText(out, 1, tag.name);
  return finish(out, tag.unknown);
}

bool encodeLink(const Link& link, Entry& out) {
  start(out, kTypeLink, link.id);
  addId(out, 1, link.from);
  addId(out, 2, link.to);
  addUint(out, 3, link.type, 1);
  if (link.position != 0) addUint(out, 4, static_cast<uint64_t>(link.position), 8);
  if (link.originalDate != 0) addUint(out, 5, link.originalDate, 4);
  return finish(out, link.unknown);
}

uint32_t decodeNotebook(const uint8_t* entry, const EntryHeader& header, Notebook& out) {
  out = Notebook{};
  out.id = header.id;
  return readFields(entry, header, out.unknown, [&](uint16_t tag, const uint8_t* v, uint32_t len, bool& ok) {
    switch (tag) {
      case 1:
        out.name.assign(reinterpret_cast<const char*>(v), len);
        return true;
      case 2:
        ok = readId(v, len, out.parent);
        return true;
      case 3:
        ok = len == 8;
        if (ok) out.position = static_cast<int64_t>(readUint(v, 8));
        return true;
      default:
        return false;
    }
  });
}

uint32_t decodeTag(const uint8_t* entry, const EntryHeader& header, Tag& out) {
  out = Tag{};
  out.id = header.id;
  return readFields(entry, header, out.unknown, [&](uint16_t tag, const uint8_t* v, uint32_t len, bool&) {
    if (tag != 1) return false;
    out.name.assign(reinterpret_cast<const char*>(v), len);
    return true;
  });
}

uint32_t decodeLink(const uint8_t* entry, const EntryHeader& header, Link& out) {
  out = Link{};
  out.id = header.id;
  return readFields(entry, header, out.unknown, [&](uint16_t tag, const uint8_t* v, uint32_t len, bool& ok) {
    switch (tag) {
      case 1:
        ok = readId(v, len, out.from);
        return true;
      case 2:
        ok = readId(v, len, out.to);
        return true;
      case 3:
        ok = len == 1;
        if (ok) out.type = v[0];
        return true;
      case 4:
        ok = len == 8;
        if (ok) out.position = static_cast<int64_t>(readUint(v, 8));
        return true;
      case 5:
        ok = len == 4;
        if (ok) out.originalDate = static_cast<uint32_t>(readUint(v, 4));
        return true;
      default:
        return false;
    }
  });
}

}  // namespace pim
