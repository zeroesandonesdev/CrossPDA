#include "PimEntry.h"

namespace pim {

namespace {

// Half-byte table for the IEEE CRC32 (reflected 0xEDB88320): 64 bytes of flash
// instead of 1 KB, at two lookups per byte.
constexpr uint32_t kCrcNibble[16] = {0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4,
                                     0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
                                     0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};

void putU16(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(static_cast<uint8_t>(v));
  out.push_back(static_cast<uint8_t>(v >> 8));
}

void putU32(std::vector<uint8_t>& out, uint32_t v) {
  for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

uint16_t getU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

uint32_t getU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

}  // namespace

uint64_t getLe64(const uint8_t* p) {
  return static_cast<uint64_t>(getU32(p)) | (static_cast<uint64_t>(getU32(p + 4)) << 32);
}

void putLe64(std::vector<uint8_t>& out, uint64_t v) {
  for (int i = 0; i < 8; ++i) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

void peekHeader(const uint8_t* data, EntryHeader& out) {
  out.size = getU32(data + 2);
  out.type = data[6];
  out.flags = data[7];
  for (size_t i = 0; i < out.id.size(); ++i) out.id[i] = data[8 + i];
  out.origin = getLe64(data + 24);
  out.version = getLe64(data + 32);
}

uint32_t crc32(const uint8_t* data, size_t len, uint32_t crc) {
  crc = ~crc;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    crc = (crc >> 4) ^ kCrcNibble[crc & 0x0F];
    crc = (crc >> 4) ^ kCrcNibble[crc & 0x0F];
  }
  return ~crc;
}

bool encodeEntry(const Entry& entry, std::vector<uint8_t>& out) {
  uint64_t size = kEntryMinSize;
  for (const Field& f : entry.fields) size += kFieldHeaderSize + f.value.size();
  if (size > kEntryMaxSize) return false;

  const size_t start = out.size();
  out.reserve(start + static_cast<size_t>(size));
  out.push_back(kEntryMagic0);
  out.push_back(kEntryMagic1);
  putU32(out, static_cast<uint32_t>(size));
  out.push_back(entry.type);
  out.push_back(entry.flags);
  out.insert(out.end(), entry.id.begin(), entry.id.end());
  putLe64(out, entry.origin);
  putLe64(out, entry.version);
  for (const Field& f : entry.fields) {
    putU16(out, f.tag);
    putU32(out, static_cast<uint32_t>(f.value.size()));
    out.insert(out.end(), f.value.begin(), f.value.end());
  }
  putU32(out, crc32(out.data() + start, out.size() - start));
  return true;
}

DecodeResult checkEntry(const uint8_t* data, size_t len, EntryHeader& out) {
  if (len < 6) {
    const bool magicPrefix = (len < 1 || data[0] == kEntryMagic0) && (len < 2 || data[1] == kEntryMagic1);
    return magicPrefix ? DecodeResult::Truncated : DecodeResult::BadMagic;
  }
  if (data[0] != kEntryMagic0 || data[1] != kEntryMagic1) return DecodeResult::BadMagic;
  const uint32_t size = getU32(data + 2);
  if (size < kEntryMinSize || size > kEntryMaxSize) return DecodeResult::BadLength;
  if (len < size) return DecodeResult::Truncated;
  if (crc32(data, size - 4) != getU32(data + size - 4)) return DecodeResult::BadCrc;

  for (uint32_t pos = kEntryHeaderSize, end = size - 4; pos != end;) {
    if (end - pos < kFieldHeaderSize) return DecodeResult::BadFields;
    const uint32_t valueLen = getU32(data + pos + 2);
    if (valueLen > end - pos - kFieldHeaderSize) return DecodeResult::BadFields;
    pos += kFieldHeaderSize + valueLen;
  }

  peekHeader(data, out);
  return DecodeResult::Ok;
}

bool FieldReader::next(FieldRef& out) {
  if (pos >= end) return false;
  out.tag = getU16(entry + pos);
  out.length = getU32(entry + pos + 2);
  out.offset = pos + kFieldHeaderSize;
  pos = out.offset + out.length;
  return true;
}

DecodeResult decodeEntry(const uint8_t* data, size_t len, Entry& out) {
  EntryHeader header;
  const DecodeResult result = checkEntry(data, len, header);
  if (result != DecodeResult::Ok) return result;

  out.type = header.type;
  out.flags = header.flags;
  out.id = header.id;
  out.origin = header.origin;
  out.version = header.version;
  out.fields.clear();
  FieldReader reader(data, header.size);
  FieldRef ref;
  while (reader.next(ref)) {
    Field f;
    f.tag = ref.tag;
    f.value.assign(data + ref.offset, data + ref.offset + ref.length);
    out.fields.push_back(std::move(f));
  }
  return DecodeResult::Ok;
}

}  // namespace pim
