#include "PimSyncWire.h"

#include <cstring>

namespace pim {
namespace sync {

MessageWriter::MessageWriter(Msg type) {
  out.resize(5);
  out[4] = static_cast<uint8_t>(type);
}

void MessageWriter::u16(uint16_t v) {
  out.push_back(static_cast<uint8_t>(v));
  out.push_back(static_cast<uint8_t>(v >> 8));
}

void MessageWriter::u32(uint32_t v) {
  u16(static_cast<uint16_t>(v));
  u16(static_cast<uint16_t>(v >> 16));
}

void MessageWriter::u64(uint64_t v) {
  u32(static_cast<uint32_t>(v));
  u32(static_cast<uint32_t>(v >> 32));
}

void MessageWriter::text(const char* data, size_t len) {
  u16(static_cast<uint16_t>(len));
  bytes(reinterpret_cast<const uint8_t*>(data), len);
}

void MessageWriter::areas(const PVector<uint8_t>& list) {
  u8(static_cast<uint8_t>(list.size()));
  bytes(list.data(), list.size());
}

void MessageWriter::vector(const KnowledgeVector& v) {
  u16(static_cast<uint16_t>(v.size()));
  for (const VectorEntry& e : v) {
    u64(e.copy);
    u64(e.version);
  }
}

const PVector<uint8_t>& MessageWriter::finish() {
  const uint32_t len = static_cast<uint32_t>(out.size());
  for (int i = 0; i < 4; ++i) out[i] = static_cast<uint8_t>(len >> (8 * i));
  return out;
}

const uint8_t* Reader::skip(size_t len) {
  if (!ok || len > n - pos) {
    ok = false;
    return nullptr;
  }
  const uint8_t* at = p + pos;
  pos += len;
  return at;
}

uint8_t Reader::u8() {
  const uint8_t* at = skip(1);
  return at == nullptr ? 0 : at[0];
}

uint16_t Reader::u16() {
  const uint8_t* at = skip(2);
  return at == nullptr ? 0 : static_cast<uint16_t>(at[0] | at[1] << 8);
}

uint32_t Reader::u32() {
  const uint32_t lo = u16();
  return lo | static_cast<uint32_t>(u16()) << 16;
}

uint64_t Reader::u64() {
  const uint64_t lo = u32();
  return lo | static_cast<uint64_t>(u32()) << 32;
}

bool Reader::bytes(uint8_t* dest, size_t len) {
  const uint8_t* at = skip(len);
  if (at != nullptr) std::memcpy(dest, at, len);
  return at != nullptr;
}

bool Reader::text(PString& out, size_t maxLen) {
  const uint16_t len = u16();
  const uint8_t* at = skip(len);
  if (at == nullptr || len > maxLen) return ok = false;
  out.assign(reinterpret_cast<const char*>(at), len);
  return true;
}

bool Reader::areas(PVector<uint8_t>& out) {
  const uint8_t count = u8();
  const uint8_t* at = skip(count);
  if (at == nullptr) return false;
  out.assign(at, at + count);
  for (size_t i = 1; i < out.size(); ++i) {
    if (out[i] <= out[i - 1]) return ok = false;  // ascending
  }
  return true;
}

bool Reader::vector(KnowledgeVector& out) {
  if (!ok || n - pos < 2) return ok = false;
  const size_t count = p[pos] | p[pos + 1] << 8;
  const size_t len = 2 + count * 16;
  const uint8_t* at = skip(len);
  return at != nullptr && (decodeVector(at, len, out) || (ok = false));
}

void writeHello(MessageWriter& w, const Hello& h) {
  w.u16(h.protocol);
  w.u16(h.format);
  w.u64(h.copy);
  w.bytes(h.pairing.data(), h.pairing.size());
  w.u64(static_cast<uint64_t>(h.timeMs));
  w.u8(h.role);
  w.u8(h.flags);
  w.areas(h.areas);
  w.vector(h.vector);
}

bool readHello(Reader& r, Hello& h) {
  h.protocol = r.u16();
  h.format = r.u16();
  if (!r.good() || h.protocol != kProtocolVersion) return r.good();  // the caller refuses the version
  h.copy = r.u64();
  r.bytes(h.pairing.data(), h.pairing.size());
  h.timeMs = static_cast<int64_t>(r.u64());
  h.role = r.u8();
  h.flags = r.u8();
  return r.areas(h.areas) && r.vector(h.vector);
}

void writeDone(MessageWriter& w, const Done& d) {
  w.vector(d.vector);
  w.u8(d.flags);
  w.u32(d.merged);
  w.u32(d.sent);
  w.u32(d.conflicts);
  w.u32(d.restored);
}

bool readDone(Reader& r, Done& d) {
  if (!r.vector(d.vector)) return false;
  d.flags = r.u8();
  d.merged = r.u32();
  d.sent = r.u32();
  d.conflicts = r.u32();
  d.restored = r.u32();
  return r.good();
}

namespace {
const uint8_t kMagic[4] = {'C', 'P', 'D', 'S'};
}

void discoveryRequest(Looking kind, const uint8_t nonce[16], uint8_t out[kDiscoveryRequestSize]) {
  std::memcpy(out, kMagic, 4);
  out[4] = static_cast<uint8_t>(kind);
  out[5] = static_cast<uint8_t>(kProtocolVersion);
  std::memcpy(out + 6, nonce, 16);
}

bool parseDiscoveryReply(const uint8_t* data, size_t len, Looking kind, DiscoveryReply& out) {
  if (len < 6 || std::memcmp(data, kMagic, 4) != 0 || data[4] != static_cast<uint8_t>(kind)) return false;
  out.kind = kind;
  out.protocol = data[5];
  if (out.protocol != kProtocolVersion) return true;  // shown as "needs updating"; nothing else is read
  Reader r(data + 6, len - 6);
  out.port = r.u16();
  const uint8_t count = r.u8();
  const uint8_t* at = r.skip(kind == Looking::PairedHub ? count * 8u : count);
  if (at == nullptr) return false;
  if (kind == Looking::PairedHub) {
    out.tagCount = count;
    out.tags = at;
  } else {
    if (count == 0 || count > kNameMax) return false;
    out.name.assign(reinterpret_cast<const char*>(at), count);
  }
  return true;
}

}  // namespace sync
}  // namespace pim
