// Pairing maths, discovery tags and the device's side of pairing, against
// test/pim_fixtures/sync/pairing.json.
#include <gtest/gtest.h>

#include <deque>

#include "MemoryFileSystem.h"
#include "PimPairing.h"
#include "PimSyncSession.h"
#include "TestUtil.h"

using namespace pim;
using namespace pim::sync;
using fixture::Json;
using sync_test::copyOf;
using sync_test::hex;
using sync_test::unhex;
using sync_test::unhexArray;

namespace {

struct Fixture {
  Json doc = sync_test::loadSyncJson("pairing.json");
  std::string at(const std::string& side, const std::string& key) const { return doc[side][key].text; }
  std::string top(const std::string& key) const { return doc[key].text; }
};

}  // namespace

TEST(Pairing, DerivedValuesMatchTheFixture) {
  Fixture f;
  const std::vector<uint8_t> devPub = unhex(f.at("device", "publicKey"));
  const std::vector<uint8_t> hubPub = unhex(f.at("hub", "publicKey"));
  const std::vector<uint8_t> devNonce = unhex(f.at("device", "nonce"));
  const std::vector<uint8_t> hubNonce = unhex(f.at("hub", "nonce"));
  const std::string devName = f.at("device", "name");
  const std::string hubName = f.at("hub", "name");
  const PairingSide dev{copyOf(f.at("device", "copyId")), devName.data(), devName.size(), devPub.data(),
                        devNonce.data()};
  const PairingSide hub{copyOf(f.at("hub", "copyId")), hubName.data(), hubName.size(), hubPub.data(), hubNonce.data()};
  PairingSecrets s;
  ASSERT_TRUE(derivePairing(unhex(f.top("shared")).data(), dev, hub, s));
  EXPECT_EQ(hex(s.salt, 32), f.top("salt"));
  EXPECT_EQ(hex(s.key, 32), f.top("pairingKey"));
  EXPECT_EQ(hex(s.id, 16), f.top("pairingId"));
  char code[8];
  std::snprintf(code, sizeof(code), "%06u", static_cast<unsigned>(s.code));
  EXPECT_EQ(code, f.top("code"));
  EXPECT_EQ(hex(s.deviceConfirm, 32), f.top("deviceConfirm"));
  EXPECT_EQ(hex(s.hubConfirm, 32), f.top("hubConfirm"));

  uint8_t out[32];
  commitment(hubPub.data(), hubNonce.data(), out);
  EXPECT_EQ(hex(out, 32), f.top("commitment"));
  subKey(s.key, "CrossPDA psk", out);
  EXPECT_EQ(hex(out, 32), f.top("pskKey"));
  subKey(s.key, "CrossPDA discovery key", out);
  EXPECT_EQ(hex(out, 32), f.top("discoveryKey"));
  subKey(s.key, "CrossPDA confirm key", out);
  EXPECT_EQ(hex(out, 32), f.top("confirmKey"));

  const uint8_t zero[32] = {};
  EXPECT_FALSE(derivePairing(zero, dev, hub, s));  // PairCancel 3
}

TEST(Pairing, X25519MatchesTheFixture) {
  Fixture f;
  const std::vector<uint8_t> devPriv = unhex(f.at("device", "privateKey"));
  const std::vector<uint8_t> hubPriv = unhex(f.at("hub", "privateKey"));
  const std::vector<uint8_t> devPub = unhex(f.at("device", "publicKey"));
  const std::vector<uint8_t> hubPub = unhex(f.at("hub", "publicKey"));
  uint8_t base[32] = {9};
  uint8_t out[32];
  ASSERT_TRUE(x25519(devPriv.data(), base, out));
  EXPECT_EQ(hex(out, 32), f.at("device", "publicKey"));
  ASSERT_TRUE(x25519(hubPriv.data(), base, out));
  EXPECT_EQ(hex(out, 32), f.at("hub", "publicKey"));
  ASSERT_TRUE(x25519(devPriv.data(), hubPub.data(), out));
  EXPECT_EQ(hex(out, 32), f.top("shared"));
  ASSERT_TRUE(x25519(hubPriv.data(), devPub.data(), out));
  EXPECT_EQ(hex(out, 32), f.top("shared"));

  // An all-zero public key: no usable secret either way (PairCancel 3).
  const uint8_t zero[32] = {};
  const bool computed = x25519(devPriv.data(), zero, out);
  const PairingSide side{1, "a", 1, zero, zero};
  PairingSecrets s;
  EXPECT_TRUE(!computed || !derivePairing(out, side, side, s));
}

TEST(Pairing, X25519MatchesRfc7748) {
  struct Vector {
    const char* scalar;
    const char* point;
    const char* out;
  };
  // RFC 7748 sections 5.2 and 6.1 (checked with the Python cryptography package).
  const Vector vectors[] = {
      {"a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4",
       "e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c",
       "c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552"},
      {"4b66e9d4d1b4673c5ad22691957d6af5c11b6421e0ea01d42ca4169e7918ba0d",
       "e5210f12786811d3f4b7959d0538ae2c31dbe7106fc03c3efc4cd549c715a493",
       "95cbde9476e8907d7aade45cb4b873f88b595a68799fa152e6f8f7647aac7957"},
      {"77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a",
       "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f",
       "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742"},
  };
  for (const Vector& v : vectors) {
    uint8_t out[32];
    ASSERT_TRUE(x25519(unhex(v.scalar).data(), unhex(v.point).data(), out));
    EXPECT_EQ(hex(out, 32), v.out);
  }
}

TEST(Pairing, DiscoveryRequestTagAndReply) {
  Fixture f;
  const Json& d = f.doc["discovery"];
  const std::vector<uint8_t> nonce = unhex(d["nonce"].text);
  uint8_t request[kDiscoveryRequestSize];
  discoveryRequest(Looking::PairedHub, nonce.data(), request);
  EXPECT_EQ(hex(request, sizeof(request)), d["request"].text);

  uint8_t tag[8];
  discoveryTag(unhex(f.top("pairingKey")).data(), nonce.data(), tag);
  EXPECT_EQ(hex(tag, 8), d["tag"].text);

  const std::vector<uint8_t> reply = unhex(d["reply"].text);
  DiscoveryReply out;
  ASSERT_TRUE(parseDiscoveryReply(reply.data(), reply.size(), Looking::PairedHub, out));
  EXPECT_EQ(out.port, kSyncPort);
  ASSERT_EQ(out.tagCount, 1);
  EXPECT_EQ(hex(out.tags, 8), d["tag"].text);
}

namespace {

class ScriptedRandom final : public RandomSource {
 public:
  std::deque<uint8_t> bytes;
  void fill(uint8_t* buf, size_t len) override {
    for (size_t i = 0; i < len; ++i) {
      buf[i] = bytes.empty() ? 0x5a : bytes.front();
      if (!bytes.empty()) bytes.pop_front();
    }
  }
};

class FixedClock final : public WallClock {
 public:
  int64_t nowMs() override { return 1798113600000; }
};

struct Host final : SyncHost {
  uint32_t now = 0;
  int choice = 1;
  int choiceAfter = 0;  // polls answered 0 first
  uint32_t millis() override { return now += 50; }
  int64_t trustedMs() override { return 1798113600000; }
  void setTrustedMs(int64_t) override {}
  int pairChoice() override { return choiceAfter-- > 0 ? 0 : choice; }
};

struct Display final : PairingDisplay {
  uint32_t code = 0;
  PString name;
  void showCode(uint32_t c, const PString& n) override {
    code = c;
    name = n;
  }
};

// The hub's side of pairing, played from the fixture as each message arrives.
class FakePairHub final : public SyncTransport {
 public:
  explicit FakePairHub(const Fixture& f) : f(f) {}
  enum class Twist { None, BadCommitment, BadConfirm, CancelWhileWaiting, Silent };
  Twist twist = Twist::None;
  std::vector<uint8_t> in;
  std::vector<uint8_t> out;
  size_t readAt = 0;
  bool closed = false;
  std::vector<uint8_t> deviceConfirm;
  uint8_t lastCancel = 0;

  bool write(const uint8_t* data, size_t len) override {
    in.insert(in.end(), data, data + len);
    while (in.size() >= 5) {
      const size_t n = in[0] | in[1] << 8 | in[2] << 16 | in[3] << 24;
      if (in.size() < n) break;
      handle(static_cast<Msg>(in[4]), std::vector<uint8_t>(in.begin() + 5, in.begin() + n));
      in.erase(in.begin(), in.begin() + n);
    }
    return true;
  }
  int read(uint8_t* data, size_t len, uint32_t) override {
    if (readAt == out.size()) return closed ? -1 : 0;
    const size_t n = std::min(len, out.size() - readAt);
    std::memcpy(data, out.data() + readAt, n);
    readAt += n;
    return static_cast<int>(n);
  }

 private:
  void queue(MessageWriter& w) {
    const PVector<uint8_t>& m = w.finish();
    out.insert(out.end(), m.begin(), m.end());
  }
  void handle(Msg type, const std::vector<uint8_t>& payload) {
    if (type == Msg::PairCancel) lastCancel = payload.empty() ? 0 : payload[0];
    if (twist == Twist::Silent) return;
    const std::string hubName = f.at("hub", "name");
    if (type == Msg::PairHello) {
      MessageWriter w(Msg::PairCommit);
      w.u16(1);
      w.u64(copyOf(f.at("hub", "copyId")));
      w.text(hubName.data(), hubName.size());
      std::vector<uint8_t> c = unhex(f.top("commitment"));
      if (twist == Twist::BadCommitment) c[0] ^= 1;
      w.bytes(c.data(), 32);
      queue(w);
    } else if (type == Msg::PairKey) {
      EXPECT_EQ(hex(payload.data(), 32), f.at("device", "publicKey"));
      EXPECT_EQ(hex(payload.data() + 32, 16), f.at("device", "nonce"));
      MessageWriter w(Msg::PairReveal);
      const std::vector<uint8_t> pub = unhex(f.at("hub", "publicKey"));
      const std::vector<uint8_t> nonce = unhex(f.at("hub", "nonce"));
      w.bytes(pub.data(), 32);
      w.bytes(nonce.data(), 16);
      queue(w);
      if (twist == Twist::CancelWhileWaiting) {
        MessageWriter c(Msg::PairCancel);
        c.u8(2);  // the codes didn't match on the desktop
        queue(c);
      }
    } else if (type == Msg::PairConfirm) {
      deviceConfirm = payload;
      MessageWriter w(Msg::PairConfirm);
      std::vector<uint8_t> mac = unhex(f.top("hubConfirm"));
      if (twist == Twist::BadConfirm) mac[5] ^= 1;
      w.bytes(mac.data(), 32);
      queue(w);
    }
  }
  const Fixture& f;
};

struct PairRig {
  Fixture f;
  MemoryFileSystem card;
  FixedClock clock;
  ScriptedRandom random;
  PimStore store{card, clock, random};
  FakePairHub hub{f};
  Host host;
  Display display;
  PString address = "192.168.1.20";

  PairRig() {
    // The store's copy ID is the fixture's: the transcript includes it.
    const std::vector<uint8_t> copy = unhex(f.at("device", "copyId"));
    random.bytes.assign(copy.begin(), copy.end());
    store.open();
  }
  PairResult run(const PString& name = "X4 Pro") {
    const std::vector<uint8_t> priv = unhex(f.at("device", "privateKey"));
    const std::vector<uint8_t> nonce = unhex(f.at("device", "nonce"));
    random.bytes.assign(priv.begin(), priv.end());
    random.bytes.insert(random.bytes.end(), nonce.begin(), nonce.end());
    return runDevicePairing(store, random, name, address, hub, host, display);
  }
};

}  // namespace

TEST(Pairing, DevicePairsWithTheFixtureHub) {
  PairRig rig;
  ASSERT_EQ(rig.store.copyId(), copyOf(rig.f.at("device", "copyId")));
  rig.host.choiceAfter = 3;  // the user takes a moment
  const PairResult r = rig.run();
  ASSERT_EQ(r.outcome, PairResult::Outcome::Paired);
  char code[8];
  std::snprintf(code, sizeof(code), "%06u", static_cast<unsigned>(rig.display.code));
  EXPECT_EQ(code, rig.f.top("code"));
  EXPECT_EQ(rig.display.name, "Desktop");
  EXPECT_EQ(hex(rig.hub.deviceConfirm.data(), rig.hub.deviceConfirm.size()), rig.f.top("deviceConfirm"));
  EXPECT_EQ(hex(r.pairingId.data(), 16), rig.f.top("pairingId"));

  ASSERT_EQ(rig.store.syncPeers().pairings().size(), 1u);
  const Pairing& p = rig.store.syncPeers().pairings()[0];
  EXPECT_EQ(hex(p.key, 32), rig.f.top("pairingKey"));
  EXPECT_EQ(p.peer, copyOf(rig.f.at("hub", "copyId")));
  EXPECT_EQ(p.name, "Desktop");
  EXPECT_EQ(p.address, "192.168.1.20");
  EXPECT_EQ(p.lastSession, 0);

  // Pairing with the same desktop again replaces the first pairing.
  rig.hub.readAt = rig.hub.out.size();
  rig.hub.in.clear();
  Pairing stale = p;
  stale.id[0] ^= 0xff;
  ASSERT_TRUE(rig.store.syncPeers().removePairing(p.id));
  ASSERT_TRUE(rig.store.syncPeers().savePairing(stale));
  ASSERT_EQ(rig.run().outcome, PairResult::Outcome::Paired);
  ASSERT_EQ(rig.store.syncPeers().pairings().size(), 1u);
  EXPECT_EQ(hex(rig.store.syncPeers().pairings()[0].id.data(), 16), rig.f.top("pairingId"));
}

TEST(Pairing, RefusalsAndCancels) {
  struct Case {
    FakePairHub::Twist twist;
    int choice;
    PairResult::Outcome outcome;
    uint8_t reason;
    bool byHub;
  };
  const Case cases[] = {
      {FakePairHub::Twist::BadCommitment, 1, PairResult::Outcome::Cancelled, 3, false},
      {FakePairHub::Twist::BadConfirm, 1, PairResult::Outcome::Cancelled, 4, false},
      {FakePairHub::Twist::CancelWhileWaiting, 0, PairResult::Outcome::Cancelled, 2, true},
      {FakePairHub::Twist::None, -1, PairResult::Outcome::Cancelled, 1, false},
      {FakePairHub::Twist::None, 0, PairResult::Outcome::Cancelled, 5, false},  // nobody confirms in 120 s
      {FakePairHub::Twist::Silent, 1, PairResult::Outcome::Lost, 0, false},
  };
  for (const Case& c : cases) {
    PairRig rig;
    rig.hub.twist = c.twist;
    rig.host.choice = c.choice;
    const PairResult r = rig.run();
    EXPECT_EQ(r.outcome, c.outcome) << static_cast<int>(c.twist) << " " << c.choice;
    EXPECT_EQ(r.reason, c.reason) << static_cast<int>(c.twist) << " " << c.choice;
    EXPECT_EQ(r.byHub, c.byHub);
    EXPECT_TRUE(rig.store.syncPeers().pairings().empty());
    if (!c.byHub && c.outcome == PairResult::Outcome::Cancelled) {
      EXPECT_EQ(rig.hub.lastCancel, c.reason);
    }
  }
}

TEST(Pairing, ABadLocalNameSendsNothing) {
  PairRig rig;
  EXPECT_EQ(rig.run("").outcome, PairResult::Outcome::Cancelled);
  EXPECT_TRUE(rig.hub.in.empty());
  EXPECT_TRUE(rig.hub.out.empty());
}

TEST(Pairing, AnAllZeroKeyIsRefused) {
  PairRig rig;
  // A hub whose revealed key is all zero; its commitment matches it.
  class ZeroHub final : public SyncTransport {
   public:
    std::vector<uint8_t> out;
    size_t at = 0;
    std::vector<uint8_t> in;
    uint8_t lastCancel = 0;
    bool write(const uint8_t* d, size_t n) override {
      const Msg type = static_cast<Msg>(d[4]);
      if (type == Msg::PairHello) {
        MessageWriter w(Msg::PairCommit);
        w.u16(1);
        w.u64(7);
        w.text("Desk", 4);
        const uint8_t zero[48] = {};
        uint8_t c[32];
        commitment(zero, zero + 32, c);
        w.bytes(c, 32);
        put(w);
      } else if (type == Msg::PairKey) {
        MessageWriter w(Msg::PairReveal);
        const uint8_t zero[48] = {};
        w.bytes(zero, 48);
        put(w);
      } else if (type == Msg::PairCancel) {
        lastCancel = d[5];
      }
      (void)n;
      return true;
    }
    int read(uint8_t* d, size_t n, uint32_t) override {
      if (at == out.size()) return -1;
      n = std::min(n, out.size() - at);
      std::memcpy(d, out.data() + at, n);
      at += n;
      return static_cast<int>(n);
    }
    void put(MessageWriter& w) {
      const PVector<uint8_t>& m = w.finish();
      out.insert(out.end(), m.begin(), m.end());
    }
  } hub;
  const std::vector<uint8_t> priv = unhex(rig.f.at("device", "privateKey"));
  rig.random.bytes.assign(priv.begin(), priv.end());
  const PairResult r = runDevicePairing(rig.store, rig.random, "X4 Pro", rig.address, hub, rig.host, rig.display);
  EXPECT_EQ(r.outcome, PairResult::Outcome::Cancelled);
  EXPECT_EQ(r.reason, 3);
  EXPECT_EQ(hub.lastCancel, 3);
  EXPECT_EQ(rig.display.code, 0u);  // no code shown
}
