// Framing and encodings (docs/pim-sync-protocol.md "Framing", "Common
// encodings", "Worked example").
#include <gtest/gtest.h>

#include "PimSyncSession.h"
#include "PimSyncWire.h"
#include "TestUtil.h"

using namespace pim;
using namespace pim::sync;
using sync_test::copyOf;
using sync_test::hex;

TEST(SyncWire, HelloMatchesTheWorkedExample) {
  Hello h;
  h.copy = copyOf("1122334455667788");
  for (int i = 0; i < 16; ++i) h.pairing[i] = static_cast<uint8_t>(0xa0 + i);
  h.areas = {1, 13};
  h.vector.push_back({h.copy, 0x01A2A7EC22000002ull});
  MessageWriter w(Msg::Hello);
  writeHello(w, h);
  const PVector<uint8_t>& m = w.finish();
  EXPECT_EQ(hex(m.data(), m.size()),
            "4000000001010001001122334455667788a0a1a2a3a4a5a6a7a8a9aaabacadaeaf00000000000000000100"
            "02010d0100112233445566778802000022eca7a201");

  Hello back;
  Reader r(m.data() + 5, m.size() - 5);
  ASSERT_TRUE(readHello(r, back));
  EXPECT_EQ(back.copy, h.copy);
  EXPECT_EQ(back.pairing, h.pairing);
  EXPECT_EQ(back.areas, h.areas);
  ASSERT_EQ(back.vector.size(), 1u);
  EXPECT_EQ(back.vector[0].version, 0x01A2A7EC22000002ull);
}

TEST(SyncWire, AckMatchesTheWorkedExample) {
  MessageWriter w(Msg::Ack);
  w.u32(1);
  const PVector<uint8_t>& m = w.finish();
  EXPECT_EQ(hex(m.data(), m.size()), "090000000301000000");
}

TEST(SyncWire, ReaderRefusesShortAndMalformedFields) {
  const uint8_t shortText[] = {5, 0, 'a', 'b'};
  Reader a(shortText, sizeof(shortText));
  PString s;
  EXPECT_FALSE(a.text(s, 64));
  EXPECT_FALSE(a.good());

  const uint8_t descending[] = {2, 13, 1};
  Reader b(descending, sizeof(descending));
  PVector<uint8_t> areas;
  EXPECT_FALSE(b.areas(areas));

  const uint8_t longName[] = {3, 0, 'a', 'b', 'c'};
  Reader c(longName, sizeof(longName));
  EXPECT_FALSE(c.text(s, 2));

  // A vector whose copy IDs are not ascending as bytes.
  MessageWriter w(Msg::End);
  KnowledgeVector v;
  v.push_back({copyOf("2200000000000000"), 1});
  v.push_back({copyOf("1100000000000000"), 1});
  w.vector(v);
  const PVector<uint8_t>& m = w.finish();
  Reader d(m.data() + 5, m.size() - 5);
  KnowledgeVector back;
  EXPECT_FALSE(d.vector(back));
}

TEST(SyncWire, HelloOfAnotherVersionStopsAtTheVersion) {
  MessageWriter w(Msg::Hello);
  w.u16(2);
  w.u16(1);  // nothing else: a later version may lay the rest out differently
  const PVector<uint8_t>& m = w.finish();
  Reader r(m.data() + 5, m.size() - 5);
  Hello h;
  EXPECT_TRUE(readHello(r, h));
  EXPECT_EQ(h.protocol, 2);
}

TEST(SyncWire, DiscoveryRepliesOfBothKinds) {
  const uint8_t reply2[] = {'C', 'P', 'D', 'S', 2, 1, 0xda, 0xb8, 7, 'D', 'e', 's', 'k', 't', 'o', 'p'};
  DiscoveryReply out;
  ASSERT_TRUE(parseDiscoveryReply(reply2, sizeof(reply2), Looking::HubToPair, out));
  EXPECT_EQ(out.port, kPairPort);
  EXPECT_EQ(out.name, "Desktop");
  EXPECT_FALSE(parseDiscoveryReply(reply2, sizeof(reply2), Looking::PairedHub, out));      // other kind
  EXPECT_FALSE(parseDiscoveryReply(reply2, sizeof(reply2) - 1, Looking::HubToPair, out));  // short name

  const uint8_t newer[] = {'C', 'P', 'D', 'S', 1, 2};
  ASSERT_TRUE(parseDiscoveryReply(newer, sizeof(newer), Looking::PairedHub, out));
  EXPECT_EQ(out.protocol, 2);  // shown as "needs updating"
}

TEST(SyncWire, AFiveByteFrameNeedsNoEmptyRead) {
  // A Keepalive as the last bytes the peer sent: whole without another read.
  struct Pipe final : SyncTransport {
    std::vector<uint8_t> bytes{5, 0, 0, 0, 4};
    size_t at = 0;
    bool write(const uint8_t*, size_t) override { return true; }
    int read(uint8_t* d, size_t n, uint32_t) override {
      EXPECT_GT(n, 0u);
      if (at == bytes.size()) return -1;
      n = std::min(n, bytes.size() - at);
      std::memcpy(d, bytes.data() + at, n);
      at += n;
      return static_cast<int>(n);
    }
  } pipe;
  FrameReader r;
  FrameReader::Got g = FrameReader::Got::Waiting;
  for (int i = 0; i < 4 && g == FrameReader::Got::Waiting; ++i) g = r.poll(pipe, 0);
  ASSERT_EQ(g, FrameReader::Got::Message);
  EXPECT_EQ(r.type(), Msg::Keepalive);
  EXPECT_EQ(r.payloadSize(), 0u);

  // A frame longer than the reader allows is refused before any allocation.
  Pipe big;
  big.bytes = {1, 2, 0, 0, 0x22};  // 513 bytes
  FrameReader small;
  small.maxSize = 512;
  EXPECT_EQ(small.poll(big, 0), FrameReader::Got::Bad);
}

// test/pim_fixtures/sync/frames.json, shared with the hub's FramesTest.
TEST(SyncWire, WaitingFramesMatchTheSharedFixtures) {
  struct Pipe final : SyncTransport {
    std::vector<uint8_t> bytes;
    size_t at = 0;
    bool write(const uint8_t*, size_t) override { return true; }
    int read(uint8_t* d, size_t n, uint32_t) override {
      if (at == bytes.size()) return -1;
      n = std::min(n, bytes.size() - at);
      std::memcpy(d, bytes.data() + at, n);
      at += n;
      return static_cast<int>(n);
    }
  };
  const fixture::Json doc = sync_test::loadSyncJson("frames.json");
  ASSERT_GE(doc["frames"].items.size(), 5u);
  for (const fixture::Json& f : doc["frames"].items) {
    SCOPED_TRACE(f["name"].text);
    const Msg type = static_cast<Msg>(f["type"].number);
    Pipe pipe;
    pipe.bytes = sync_test::unhex(f["hex"].text);
    FrameReader r;
    FrameReader::Got g = FrameReader::Got::Waiting;
    for (int i = 0; i < 8 && g == FrameReader::Got::Waiting; ++i) g = r.poll(pipe, 0);
    ASSERT_EQ(g, FrameReader::Got::Message);
    EXPECT_EQ(r.type(), type);
    if (f.has("abort")) {
      Reader p(r.payload(), r.payloadSize());
      EXPECT_EQ(p.u8(), f["abort"].number);
      PString reason;
      ASSERT_TRUE(p.text(reason, 255));
      EXPECT_EQ(std::string(reason.c_str()), f["reason"].text);
    }
    if (f["encodes"].kind == fixture::Json::Kind::Bool && f["encodes"].boolean) {
      MessageWriter w(type);
      if (f.has("abort")) {
        w.u8(static_cast<uint8_t>(f["abort"].number));
        w.text(f["reason"].text.data(), f["reason"].text.size());
      }
      const PVector<uint8_t>& m = w.finish();
      EXPECT_EQ(hex(m.data(), m.size()), f["hex"].text);
    }
  }
}
