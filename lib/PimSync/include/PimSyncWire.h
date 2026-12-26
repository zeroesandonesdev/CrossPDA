#pragma once

// Messages of docs/pim-sync-protocol.md ("Framing", "Common encodings",
// "Messages"): every number little-endian, every message length-prefixed.
#include <cstddef>
#include <cstdint>

#include "PimSync.h"

namespace pim {
namespace sync {

constexpr uint16_t kProtocolVersion = 1;
constexpr uint16_t kFormatVersion = 1;
constexpr uint32_t kMinMessage = 5;
constexpr uint32_t kMaxMessage = 1048587;  // a Batch holding one 1 MiB entry
constexpr size_t kBatchEntries = 32;
constexpr size_t kBatchBytes = 65536;
constexpr size_t kBatchHead = 11;  // length, type, sequence, entry count
constexpr size_t kIdListChunk = 4096;
constexpr size_t kNameMax = 64;

enum class Msg : uint8_t {
  Hello = 0x01,
  Batch = 0x02,
  Ack = 0x03,
  Keepalive = 0x04,
  End = 0x05,
  IdList = 0x06,
  Done = 0x07,
  Abort = 0x08,
  Wait = 0x09,  // device: wait for the hub's Go ("Waiting for the desktop")
  Go = 0x0A,    // hub: start a session now
  PairHello = 0x20,
  PairCommit = 0x21,
  PairKey = 0x22,
  PairReveal = 0x23,
  PairConfirm = 0x24,
  PairCancel = 0x25,
};

enum class AbortCode : uint8_t {
  None = 0,
  Busy = 1,
  ProtocolVersion = 2,
  FormatVersion = 3,
  LooksCopied = 4,
  NotPaired = 5,
  CantStore = 6,
  Cancelled = 7,
  ProtocolError = 8,
  ClockAhead = 9,
};

// Builds one message in PSRAM; finish() writes the length.
class MessageWriter {
 public:
  explicit MessageWriter(Msg type);
  void u8(uint8_t v) { out.push_back(v); }
  void u16(uint16_t v);
  void u32(uint32_t v);
  void u64(uint64_t v);
  void bytes(const uint8_t* data, size_t len) { out.insert(out.end(), data, data + len); }
  void text(const char* data, size_t len);
  void areas(const PVector<uint8_t>& list);
  void vector(const KnowledgeVector& v);
  const PVector<uint8_t>& finish();

 private:
  PVector<uint8_t> out;
};

// Reads a payload; any read past the end clears good().
class Reader {
 public:
  Reader(const uint8_t* data, size_t len) : p(data), n(len) {}
  uint8_t u8();
  uint16_t u16();
  uint32_t u32();
  uint64_t u64();
  bool bytes(uint8_t* dest, size_t len);
  const uint8_t* skip(size_t len);  // null if short
  bool text(PString& out, size_t maxLen);
  bool areas(PVector<uint8_t>& out);
  bool vector(KnowledgeVector& out);
  bool good() const { return ok; }

 private:
  const uint8_t* p;
  size_t n;
  size_t pos = 0;
  bool ok = true;
};

struct Hello {
  uint16_t protocol = kProtocolVersion;
  uint16_t format = kFormatVersion;
  CopyId copy = 0;
  RecordId pairing{};
  int64_t timeMs = 0;
  uint8_t role = 1;  // 1 device, 2 hub
  uint8_t flags = 0;
  PVector<uint8_t> areas;
  KnowledgeVector vector;
};
void writeHello(MessageWriter& w, const Hello& h);
bool readHello(Reader& r, Hello& h);

struct Done {
  KnowledgeVector vector;
  uint8_t flags = 0;
  uint32_t merged = 0;
  uint32_t sent = 0;
  uint32_t conflicts = 0;
  uint32_t restored = 0;
};
void writeDone(MessageWriter& w, const Done& d);
bool readDone(Reader& r, Done& d);

// Discovery over UDP ("Discovery"): no framing.
constexpr uint16_t kDiscoveryPort = 47320;
constexpr uint16_t kSyncPort = 47321;
constexpr uint16_t kPairPort = 47322;
constexpr size_t kDiscoveryRequestSize = 22;
constexpr size_t kDiscoveryReplyMax = 6 + 2 + 1 + 255 * 8;  // a kind 1 reply with 255 tags
enum class Looking : uint8_t { PairedHub = 1, HubToPair = 2 };
void discoveryRequest(Looking kind, const uint8_t nonce[16], uint8_t out[kDiscoveryRequestSize]);
struct DiscoveryReply {
  Looking kind = Looking::PairedHub;
  uint8_t protocol = 0;
  uint16_t port = 0;
  uint8_t tagCount = 0;
  const uint8_t* tags = nullptr;  // tagCount x 8 bytes, inside the parsed datagram
  PString name;                   // kind 2
};
// False for a datagram that isn't a well-formed reply of `kind`.
bool parseDiscoveryReply(const uint8_t* data, size_t len, Looking kind, DiscoveryReply& out);

}  // namespace sync
}  // namespace pim
