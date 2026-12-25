// The sync job's guards, discovery matching and address parsing (hub-sync
// task 7.1, docs/pim-sync-protocol.md "Discovery").
#include <gtest/gtest.h>

#include <cstring>

#include "PimSyncJobLogic.h"
#include "TestUtil.h"

using namespace pim;
using namespace pim::sync;
using fixture::Json;
using sync_test::unhex;

namespace {

GuardInputs ready() {
  GuardInputs in;
  in.storeWritable = true;
  in.pairings = 1;
  in.battery = 80;
  in.savedNetworks = 1;
  in.freeHeap = 100000;
  in.largestBlock = 50000;
  return in;
}

}  // namespace

TEST(SyncJobLogic, GuardsPassWhenReady) {
  EXPECT_EQ(checkGuards(ready()), Refusal::None);
  GuardInputs joined = ready();
  joined.wifiJoined = true;
  joined.radio = RadioMode::Station;
  joined.savedNetworks = 0;  // joined already: no saved network needed
  EXPECT_EQ(checkGuards(joined), Refusal::None);
}

TEST(SyncJobLogic, GuardsRefuseInOrder) {
  GuardInputs in = ready();
  in.storeWritable = false;
  in.battery = 5;
  EXPECT_EQ(checkGuards(in), Refusal::NotOpen);

  in = ready();
  in.pairings = 0;
  EXPECT_EQ(checkGuards(in), Refusal::NotPaired);
  in.pairing = true;  // pairing needs none
  EXPECT_EQ(checkGuards(in), Refusal::None);

  for (int which = 0; which < 3; ++which) {
    in = ready();
    (which == 0 ? in.jobRunning : which == 1 ? in.weatherBusy : in.newsBusy) = true;
    EXPECT_EQ(checkGuards(in), Refusal::Busy) << which;
  }

  in = ready();
  in.radio = RadioMode::Station;  // on but not joined: a Wi-Fi screen has it
  EXPECT_EQ(checkGuards(in), Refusal::RadioInUse);
  in.wifiJoined = true;
  in.radio = RadioMode::Both;  // the web server's hotspot, even when joined
  EXPECT_EQ(checkGuards(in), Refusal::RadioInUse);
  in.radio = RadioMode::AccessPoint;
  EXPECT_EQ(checkGuards(in), Refusal::RadioInUse);

  in = ready();
  in.battery = 19;
  EXPECT_EQ(checkGuards(in), Refusal::LowBattery);
  in.battery = 20;
  EXPECT_EQ(checkGuards(in), Refusal::None);
  in.battery = -1;  // unknown: allowed
  EXPECT_EQ(checkGuards(in), Refusal::None);

  in = ready();
  in.savedNetworks = 0;
  EXPECT_EQ(checkGuards(in), Refusal::NoWifi);

  in = ready();
  in.freeHeap = kMinStartFreeHeap - 1;
  EXPECT_EQ(checkGuards(in), Refusal::NoMemory);
  in = ready();
  in.largestBlock = kWorkerStack + kTaskOverhead - 1;  // the stack must fit in one block
  EXPECT_EQ(checkGuards(in), Refusal::NoMemory);
  in.largestBlock = kMinStartBlock;
  EXPECT_EQ(checkGuards(in), Refusal::None);
}

TEST(SyncJobLogic, MatchReplyFindsTheTaggedPairing) {
  const Json doc = sync_test::loadSyncJson("pairing.json");
  const Json& d = doc["discovery"];
  const std::vector<uint8_t> nonce = unhex(d["nonce"].text);
  const std::vector<uint8_t> key = unhex(doc["pairingKey"].text);
  const std::vector<uint8_t> reply = unhex(d["reply"].text);
  DiscoveryReply parsed;
  ASSERT_TRUE(parseDiscoveryReply(reply.data(), reply.size(), Looking::PairedHub, parsed));

  PVector<Pairing> pairings(2);
  std::memset(pairings[0].key, 0x11, 32);  // another hub's pairing
  std::memcpy(pairings[1].key, key.data(), 32);
  EXPECT_EQ(matchReply(parsed, pairings, nonce.data()), 1);

  pairings.pop_back();
  EXPECT_EQ(matchReply(parsed, pairings, nonce.data()), -1);

  std::vector<uint8_t> otherNonce = nonce;
  otherNonce[0] ^= 1;
  pairings.resize(2);
  std::memcpy(pairings[1].key, key.data(), 32);
  EXPECT_EQ(matchReply(parsed, pairings, otherNonce.data()), -1);

  DiscoveryReply newer = parsed;
  newer.protocol = kProtocolVersion + 1;
  EXPECT_EQ(matchReply(newer, pairings, nonce.data()), -1);
}

TEST(SyncJobLogic, SplitAddress) {
  char host[16];
  uint16_t port = 0;
  ASSERT_TRUE(splitAddress("192.168.1.20", host, sizeof(host), port, kSyncPort));
  EXPECT_STREQ(host, "192.168.1.20");
  EXPECT_EQ(port, kSyncPort);
  ASSERT_TRUE(splitAddress(" 10.0.0.2:5000 ", host, sizeof(host), port, kSyncPort));
  EXPECT_STREQ(host, "10.0.0.2");
  EXPECT_EQ(port, 5000);
  ASSERT_TRUE(splitAddress("255.0.0.1:65535", host, sizeof(host), port, kPairPort));
  EXPECT_EQ(port, 65535);

  EXPECT_FALSE(splitAddress("", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress(":47321", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("1.2.3.4:", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("1.2.3.4:0", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("1.2.3.4:65536", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("1.2.3.4:12a", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("my hub", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("a-very-long-host-name", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("hub.local:5000", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("1.2.3", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("1.2.3.256", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("1..3.4", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress("1.2.3.4.", host, sizeof(host), port, kSyncPort));
  EXPECT_FALSE(splitAddress(nullptr, host, sizeof(host), port, kSyncPort));
}
