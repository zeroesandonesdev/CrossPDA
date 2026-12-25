#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace pim {

using RecordId = std::array<uint8_t, 16>;
using CopyId = uint64_t;

constexpr uint8_t kEntryMagic0 = 0xD7;
constexpr uint8_t kEntryMagic1 = 0x3A;
constexpr size_t kEntryHeaderSize = 40;
constexpr size_t kEntryMinSize = kEntryHeaderSize + 4;
constexpr uint32_t kEntryMaxSize = 1024u * 1024;
constexpr size_t kFieldHeaderSize = 6;
constexpr uint8_t kFlagDeleted = 0x01;

enum class DecodeResult : uint8_t {
  Ok,
  BadMagic,
  BadLength,  // length field outside kEntryMinSize..kEntryMaxSize
  Truncated,  // the bytes end before the entry does
  BadCrc,
  BadFields,  // CRC matched but the fields don't fill the entry exactly
};

// Fixed part of an entry (docs/pim-record-format.md, "Entry layout").
struct EntryHeader {
  uint32_t size = 0;  // whole entry, magic to CRC
  uint8_t type = 0;
  uint8_t flags = 0;
  RecordId id{};
  CopyId origin = 0;
  uint64_t version = 0;
};

// Where one field's value sits, counted from the start of its entry.
struct FieldRef {
  uint16_t tag = 0;
  uint32_t offset = 0;
  uint32_t length = 0;
};

// Checks the entry at the start of `data` (`len` may extend past it) without
// copying or allocating. Fewer bytes than a header, if they could be the start
// of an entry, give Truncated.
DecodeResult checkEntry(const uint8_t* data, size_t len, EntryHeader& out);

// Walks the fields of an entry that checkEntry accepted.
class FieldReader {
 public:
  FieldReader(const uint8_t* entry, uint32_t size) : entry(entry), pos(kEntryHeaderSize), end(size - 4) {}
  bool next(FieldRef& out);

 private:
  const uint8_t* entry;
  uint32_t pos;
  uint32_t end;
};

// An entry with its own copy of every field, in file order, for editing one
// record; fields this version doesn't know are written back unchanged. Don't
// keep many of these: each field is a separate allocation.
struct Field {
  uint16_t tag = 0;
  std::vector<uint8_t> value;
};

struct Entry {
  uint8_t type = 0;
  uint8_t flags = 0;
  RecordId id{};
  CopyId origin = 0;
  uint64_t version = 0;
  std::vector<Field> fields;
};

// Little-endian u64, as every value in the format is stored.
uint64_t getLe64(const uint8_t* p);
void putLe64(std::vector<uint8_t>& out, uint64_t v);
// The fixed part of an entry already checked by checkEntry, without
// checking it again.
void peekHeader(const uint8_t* data, EntryHeader& out);

// IEEE CRC32. Pass a previous result as `crc` to continue over more data.
uint32_t crc32(const uint8_t* data, size_t len, uint32_t crc = 0);

// Appends the encoded entry to `out`. False if it would exceed kEntryMaxSize.
bool encodeEntry(const Entry& entry, std::vector<uint8_t>& out);

// checkEntry, then copies the entry into `out`; `out` is unchanged on failure.
DecodeResult decodeEntry(const uint8_t* data, size_t len, Entry& out);

}  // namespace pim
