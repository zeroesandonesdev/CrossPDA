// The device's sync session (tasks 6.1, 6.3) against a fake hub played inside
// the transport. The fake hub writes what it receives with the device's rule
// (newest wins, no merging), which equals the real hub's merge whenever the
// two copies didn't change the same record; these scenarios never do. Some
// scenarios are kept as transcripts in test/pim_fixtures/sync/transcripts/
// (PIM_SYNC_WRITE_TRANSCRIPTS=1 rewrites them).
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <thread>

#include "MemoryFileSystem.h"
#include "PimStoreGate.h"
#include "PimSyncJobLogic.h"
#include "PimSyncSession.h"
#include "TestUtil.h"

using namespace pim;
using namespace pim::sync;
using sync_test::hex;

namespace pim {
extern bool hostFailNextTryAlloc;  // test/pim_store/HostMemory.cpp
}

namespace {

constexpr int64_t kNow = 1798113600000;  // 2026-12-24T12:00:00Z
constexpr int64_t kDay = 86400000;

class Seeded final : public RandomSource {
 public:
  explicit Seeded(uint64_t seed) : engine(seed) {}
  void fill(uint8_t* buf, size_t len) override {
    for (size_t i = 0; i < len; ++i) buf[i] = static_cast<uint8_t>(engine());
  }

 private:
  std::mt19937_64 engine;
};

class Clock final : public WallClock {
 public:
  int64_t nowMs() override { return now; }
  int64_t now = kNow;
};

// One copy: its card and its store as after a restart.
struct Copy {
  MemoryFileSystem card;
  Clock clock;
  Seeded random;
  std::unique_ptr<PimStore> store;
  explicit Copy(uint64_t seed) : random(seed) { reopen(); }
  void reopen() {
    store.reset();
    store.reset(new PimStore(card, clock, random));
    store->open();
    store->ensureDefaultNotebook("Inbox");
  }
  RecordId add(const char* title, uint8_t roles = kRoleNote, size_t bodyBytes = 0) {
    Item item;
    item.title = title;
    item.roles = roles;
    item.body.assign(bodyBytes, 'x');
    if ((roles & kRoleTask) != 0) {
      addInNotebook(item);
    } else {
      EXPECT_TRUE(store->createItem(item));
    }
    clock.now += 1000;
    return item.id;
  }
  // A task as firmware before tasks-without-notebooks wrote it, with the
  // default notebook in tag 6, so the shared transcripts stay as they were:
  // the same ID, version and stamps createItem gave, written as received.
  void addInNotebook(Item& item) {
    item.id = newRecordId(random);
    item.created = item.changed = clock.now;
    item.notebook = store->defaultNotebook();
    Entry entry;
    ASSERT_TRUE(encodeItem(item, entry));
    const uint64_t now = static_cast<uint64_t>(clock.now) << 16;
    entry.origin = store->copyId();
    entry.version = std::max(now, store->ownVersion() + 1);
    stampEntry(entry, nullptr, nullptr);
    std::vector<uint8_t> bytes;
    ASSERT_TRUE(encodeEntry(entry, bytes));
    KnowledgeVector vector;
    ASSERT_EQ(store->applyBatch(bytes.data(), bytes.size(), clock.now, PVector<uint8_t>{1, 13}, vector),
              PimStore::ApplyStatus::Ok);
  }
};

const PVector<uint8_t> kAreas = {1, 13};

// Every synced record's winning entry, by ID.
std::map<RecordId, std::vector<uint8_t>> syncedRecords(PimStore& store) {
  std::map<RecordId, std::vector<uint8_t>> out;
  for (const RecordId& id : store.idsToSend(KnowledgeVector(), kAreas, kAreas)) {
    std::vector<uint8_t> bytes(store.recordSize(id));
    EXPECT_TRUE(store.readRecord(id, bytes.data()));
    out[id] = bytes;
  }
  return out;
}

// What the hub keeps between sessions.
struct HubKeep {
  KnowledgeVector known;
  CopyId device = 0;
  uint64_t fromDevice = 0;
  PVector<uint8_t> deviceAreas;
  bool firstDone = false;
};

uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }

class FakeHub final : public SyncTransport {
 public:
  FakeHub(PimStore& store, HubKeep& keep, const RecordId& pairing, int64_t timeMs)
      : store(store), keep(keep), pairing(pairing), timeMs(timeMs) {}

  // Scenario switches.
  AbortCode refuseWith = AbortCode::None;  // instead of the Hello
  uint16_t helloProtocol = kProtocolVersion;
  bool wrongPairing = false;
  bool idList = false;
  size_t extraListed = 0;      // IDs listed that the device never held (removed markers)
  bool failListAlloc = false;  // the device's first ID-list allocation fails
  size_t idChunk = 2;
  size_t batchEntries = kBatchEntries;
  int cutAfter = -1;  // messages delivered (both ways) before the connection drops
  bool keepalives = false;
  bool wrongAck = false;
  bool silent = false;
  bool goOnWait = false;        // Wait for computer: Go at once
  bool goCrossesHello = false;  // a Go just before the hub's Hello, as if it crossed the device's

  // What happened.
  struct Line {
    bool fromDevice;
    std::vector<uint8_t> bytes;
  };
  std::vector<Line> lines;
  bool deviceDone = false;
  int deviceAbort = -1;
  uint32_t merged = 0;
  uint32_t sent = 0;
  uint32_t deviceBatches = 0;
  int waits = 0;

  bool write(const uint8_t* data, size_t len) override {
    if (closed) return false;
    in.insert(in.end(), data, data + len);
    while (in.size() >= 4 && in.size() >= le32(in.data())) {
      const size_t n = le32(in.data());
      std::vector<uint8_t> m(in.begin(), in.begin() + n);
      in.erase(in.begin(), in.begin() + n);
      if (!deliver(true, m)) return true;  // the bytes left; nobody got them
      handle(m);
    }
    return true;
  }

  int read(uint8_t* data, size_t len, uint32_t) override {
    if (readAt == out.size()) return closed ? -1 : 0;
    const size_t n = std::min(len, out.size() - readAt);
    // The whole first IdList is in: the device's next PSRAM request (for the list) fails.
    if (failListAlloc && listEnd != 0 && readAt < listEnd && readAt + n >= listEnd) pim::hostFailNextTryAlloc = true;
    std::memcpy(data, out.data() + readAt, n);
    readAt += n;
    return static_cast<int>(n);
  }

 private:
  bool deliver(bool fromDevice, const std::vector<uint8_t>& m) {
    if (closed) return false;
    if (cutAfter >= 0 && static_cast<int>(lines.size()) >= cutAfter) {
      closed = true;
      return false;
    }
    lines.push_back({fromDevice, m});
    return true;
  }

  void queue(MessageWriter& w) {
    const PVector<uint8_t>& p = w.finish();
    std::vector<uint8_t> m(p.begin(), p.end());
    if (deliver(false, m)) out.insert(out.end(), m.begin(), m.end());
  }

  void abort(AbortCode code) {
    MessageWriter w(Msg::Abort);
    w.u8(static_cast<uint8_t>(code));
    w.text("", 0);
    queue(w);
    closed = true;
  }

  KnowledgeVector ownVector() const {
    KnowledgeVector v = keep.known;
    vectorRaise(v, store.copyId(), store.ownVersion());
    return v;
  }

  void handle(const std::vector<uint8_t>& m) {
    if (silent) return;
    const Msg type = static_cast<Msg>(m[4]);
    Reader r(m.data() + 5, m.size() - 5);
    if (type == Msg::Wait) {
      ++waits;
      if (goOnWait) {
        MessageWriter go(Msg::Go);
        queue(go);
      }
    } else if (type == Msg::Hello) {
      if (goCrossesHello) {
        MessageWriter go(Msg::Go);
        queue(go);
      }
      if (refuseWith != AbortCode::None) return abort(refuseWith);
      ASSERT_TRUE(readHello(r, device));
      if (device.pairing != pairing) return abort(AbortCode::NotPaired);
      if (device.copy != keep.device) {
        keep.device = device.copy;
        keep.fromDevice = 0;
      } else if (vectorGet(device.vector, device.copy) < keep.fromDevice) {
        return abort(AbortCode::LooksCopied);
      }
      for (uint8_t a : device.areas) {
        if (a == 1 || a == 13) shared.push_back(a);
      }
      Hello mine;
      mine.protocol = helloProtocol;
      mine.copy = store.copyId();
      mine.pairing = pairing;
      if (wrongPairing) mine.pairing[0] ^= 1;
      mine.timeMs = timeMs;
      mine.role = 2;
      mine.areas = kAreas;
      mine.vector = ownVector();
      MessageWriter w(Msg::Hello);
      writeHello(w, mine);
      queue(w);
    } else if (type == Msg::Batch) {
      const uint32_t sequence = r.u32();
      const uint16_t count = r.u16();
      EXPECT_EQ(sequence, ++deviceBatches);
      const uint8_t* entries = m.data() + 11;
      const size_t len = m.size() - 11;
      for (size_t pos = 0; pos < len; pos += le32(entries + pos + 2)) {
        if (getLe64(entries + pos + 24) == keep.device)
          keep.fromDevice = std::max(keep.fromDevice, getLe64(entries + pos + 32));
      }
      ASSERT_EQ(store.applyBatch(entries, len, timeMs, shared, keep.known), PimStore::ApplyStatus::Ok);
      merged += count;
      if (keepalives) {
        MessageWriter k(Msg::Keepalive);
        queue(k);
      }
      MessageWriter w(Msg::Ack);
      w.u32(wrongAck ? sequence + 1 : sequence);
      queue(w);
    } else if (type == Msg::End) {
      KnowledgeVector theirs;
      ASSERT_TRUE(r.vector(theirs));
      for (const VectorEntry& e : theirs) {
        if (e.copy != store.copyId()) vectorRaise(keep.known, e.copy, e.version);
      }
      PVector<uint8_t> previous;
      for (uint8_t a : keep.deviceAreas) {
        if (a == 1 || a == 13) previous.push_back(a);
      }
      toSend = store.idsToSend(device.vector, shared, previous);
      sendNext();
    } else if (type == Msg::Ack) {
      EXPECT_EQ(r.u32(), hubBatches);
      sent += lastCount;
      sendNext();
    } else if (type == Msg::Done) {
      deviceDone = true;
      keep.deviceAreas = device.areas;
      keep.firstDone = true;
    } else if (type == Msg::Abort) {
      deviceAbort = r.u8();
      closed = true;
    }
  }

  void sendNext() {
    if (next < toSend.size()) {
      std::vector<uint8_t> entries;
      lastCount = 0;
      while (next < toSend.size() && lastCount < batchEntries) {
        std::vector<uint8_t> e(store.recordSize(toSend[next]));
        EXPECT_TRUE(store.readRecord(toSend[next], e.data()));
        entries.insert(entries.end(), e.begin(), e.end());
        ++next;
        ++lastCount;
      }
      MessageWriter w(Msg::Batch);
      w.u32(++hubBatches);
      w.u16(static_cast<uint16_t>(lastCount));
      w.bytes(entries.data(), entries.size());
      queue(w);
      return;
    }
    MessageWriter end(Msg::End);
    end.vector(ownVector());
    queue(end);
    if (idList && !keep.firstDone) {
      PVector<RecordId> all = store.idsToSend(KnowledgeVector(), shared, shared);
      for (size_t k = 0; k < extraListed; ++k) {
        RecordId id{};
        id[0] = 0xee;
        id[14] = static_cast<uint8_t>(k >> 8);
        id[15] = static_cast<uint8_t>(k);
        all.push_back(id);
      }
      std::sort(all.begin(), all.end());
      uint32_t chunk = 0;
      for (size_t i = 0; i < all.size() || i == 0; i += idChunk, ++chunk) {
        const size_t n = std::min(idChunk, all.size() - i);
        MessageWriter w(Msg::IdList);
        w.u32(chunk);
        w.u8(i + n >= all.size() ? 1 : 0);
        w.u32(static_cast<uint32_t>(n));
        for (size_t k = 0; k < n; ++k) w.bytes(all[i + k].data(), 16);
        queue(w);
        if (listEnd == 0) listEnd = out.size();
        if (all.empty()) break;
      }
    }
    Done done;
    done.vector = ownVector();
    done.merged = merged;
    done.sent = sent;
    MessageWriter w(Msg::Done);
    writeDone(w, done);
    queue(w);
  }

  PimStore& store;
  HubKeep& keep;
  RecordId pairing;
  int64_t timeMs;
  Hello device;
  PVector<uint8_t> shared;
  PVector<RecordId> toSend;
  size_t next = 0;
  size_t lastCount = 0;
  uint32_t hubBatches = 0;
  std::vector<uint8_t> in;
  std::vector<uint8_t> out;
  size_t readAt = 0;
  size_t listEnd = 0;  // where the first IdList ends in `out`
  bool closed = false;
};

struct DevHost final : SyncHost {
  Clock& clock;
  explicit DevHost(Clock& c) : clock(c) {}
  uint32_t now = 0;
  int cancelAfter = -1;  // progress calls before Cancel is chosen
  int progressCalls = 0;
  uint32_t millis() override { return now += 10; }
  int64_t trustedMs() override { return clock.now; }
  void setTrustedMs(int64_t ms) override { clock.now = ms; }
  bool cancelRequested() override { return cancelAfter >= 0 && progressCalls >= cancelAfter; }
  void progress(uint32_t, uint32_t) override { ++progressCalls; }
  void bigStep(bool on) override {
    if (on) ++bigSteps;
    bigNow = on;
  }
  int bigSteps = 0;
  bool bigNow = false;
};

// A device and a hub, paired.
struct Rig {
  Copy device{11};
  Copy hub{22};
  HubKeep keep;
  RecordId pairingId{};
  PString address = "192.168.1.20";

  Rig() {
    for (int i = 0; i < 16; ++i) pairingId[i] = static_cast<uint8_t>(0xa0 + i);
    Pairing p;
    p.id = pairingId;
    p.peer = hub.store->copyId();
    p.name = "Desktop";
    EXPECT_TRUE(device.store->syncPeers().savePairing(p));
    keep.device = device.store->copyId();
  }

  Pairing pairing() { return device.store->syncPeers().pairings().at(0); }

  // One session; `setup` changes the fake hub's switches.
  template <typename F>
  SyncResult sync(F setup, std::vector<FakeHub::Line>* lines = nullptr, DevHost* hostOut = nullptr) {
    FakeHub fake(*hub.store, keep, pairingId, hub.clock.now);
    setup(fake);
    DevHost host(device.clock);
    if (hostOut != nullptr) host.cancelAfter = hostOut->cancelAfter;
    const SyncResult r = runDeviceSession(*device.store, pairing(), address, fake, host);
    if (hostOut != nullptr) {
      hostOut->bigSteps = host.bigSteps;
      hostOut->bigNow = host.bigNow;
    }
    if (lines != nullptr) *lines = fake.lines;
    last = fake.deviceDone;
    lastAbort = fake.deviceAbort;
    return r;
  }
  SyncResult sync() {
    return sync([](FakeHub&) {});
  }
  // Wait for computer: one connection that waits, gets Go and runs the session.
  template <typename F>
  SyncResult waitThenSync(F setup, WaitResult* waited = nullptr, int* waits = nullptr) {
    FakeHub fake(*hub.store, keep, pairingId, hub.clock.now);
    fake.goOnWait = true;
    setup(fake);
    DevHost host(device.clock);
    const WaitResult w = runDeviceWait(fake, host);
    if (waited != nullptr) *waited = w;
    SyncResult r;
    if (w.outcome == WaitResult::Outcome::Go) r = runDeviceSession(*device.store, pairing(), address, fake, host, true);
    if (waits != nullptr) *waits = fake.waits;
    last = fake.deviceDone;
    lastAbort = fake.deviceAbort;
    return r;
  }
  bool last = false;
  int lastAbort = -1;
};

std::string fileName(const std::string& name) {
  return std::string(PIM_FIXTURES_DIR) + "/sync/transcripts/" + name + ".json";
}

// Writes or checks a transcript: both cards before the session, then every
// message in order.
std::string transcriptJson(const std::string& about, const std::map<std::string, std::vector<uint8_t>>& deviceCard,
                           const std::map<std::string, std::vector<uint8_t>>& hubCard, const HubKeep& keep,
                           int64_t deviceTime, int64_t hubTime, const std::vector<FakeHub::Line>& lines) {
  std::string j = "{\n  \"about\": \"" + about + "\",\n";
  j += "  \"deviceTimeMs\": " + std::to_string(deviceTime) + ",\n";
  j += "  \"hubTimeMs\": " + std::to_string(hubTime) + ",\n";
  auto card = [&](const char* name, const std::map<std::string, std::vector<uint8_t>>& files) {
    j += std::string("  \"") + name + "\": {";
    bool first = true;
    for (const auto& f : files) {
      j += std::string(first ? "\n" : ",\n") + "    \"" + f.first + "\": \"" + hex(f.second.data(), f.second.size()) +
           "\"";
      first = false;
    }
    j += "\n  },\n";
  };
  card("deviceCard", deviceCard);
  card("hubCard", hubCard);
  std::vector<uint8_t> known;
  {
    MessageWriter w(Msg::End);
    w.vector(keep.known);
    const PVector<uint8_t>& m = w.finish();
    known.assign(m.begin() + 5, m.end());
  }
  j += "  \"hubKeep\": {\"knownVector\": \"" + hex(known.data(), known.size()) + "\", \"deviceCopyId\": \"";
  uint8_t copy[8];
  for (int i = 0; i < 8; ++i) copy[i] = static_cast<uint8_t>(keep.device >> (8 * i));
  j += hex(copy, 8) + "\", \"fromDevice\": " + std::to_string(keep.fromDevice) +
       ", \"firstSessionDone\": " + (keep.firstDone ? "true" : "false") + "},\n";
  j += "  \"messages\": [";
  for (size_t i = 0; i < lines.size(); ++i) {
    j += std::string(i == 0 ? "\n" : ",\n") + "    {\"from\": \"" + (lines[i].fromDevice ? "device" : "hub") +
         "\", \"hex\": \"" + hex(lines[i].bytes.data(), lines[i].bytes.size()) + "\"}";
  }
  j += "\n  ]\n}\n";
  return j;
}

std::map<std::string, std::vector<uint8_t>> snapshot(MemoryFileSystem& card) {
  std::map<std::string, std::vector<uint8_t>> files;
  for (const std::string& name : card.fileNames()) files[name] = card.contents(name);
  return files;
}

void keepTranscript(const std::string& name, const std::string& json) {
  const std::string path = fileName(name);
  if (std::getenv("PIM_SYNC_WRITE_TRANSCRIPTS") != nullptr) {
    std::ofstream(path, std::ios::binary) << json;
    return;
  }
  EXPECT_EQ(sync_test::readFile(path), json) << path << " is out of date: rerun with PIM_SYNC_WRITE_TRANSCRIPTS=1";
}

// Runs one recorded session from the rig's current state.
template <typename F>
SyncResult recorded(Rig& rig, const std::string& name, const std::string& about, F setup) {
  const auto deviceCard = snapshot(rig.device.card);
  const auto hubCard = snapshot(rig.hub.card);
  const HubKeep before = rig.keep;
  const int64_t deviceTime = rig.device.clock.now;
  const int64_t hubTime = rig.hub.clock.now;
  std::vector<FakeHub::Line> lines;
  const SyncResult r = rig.sync(setup, &lines);
  keepTranscript(name, transcriptJson(about, deviceCard, hubCard, before, deviceTime, hubTime, lines));
  return r;
}

}  // namespace

TEST(SyncSession, FirstSessionBothWays) {
  Rig rig;
  rig.device.add("Fence");
  rig.device.add("Gate");
  rig.hub.add("Paint", kRoleTask);
  const int64_t syncedAt = rig.device.clock.now;
  const SyncResult r =
      recorded(rig, "first-session", "Device and hub each hold new records; nothing conflicts.", [](FakeHub&) {});
  ASSERT_EQ(r.outcome, SyncResult::Outcome::Done);
  EXPECT_TRUE(rig.last);
  EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store));
  EXPECT_GT(r.sent, 0u);
  EXPECT_GT(r.received, 0u);
  EXPECT_FALSE(r.clockSet);

  const Pairing p = rig.pairing();
  EXPECT_EQ(p.lastSession, syncedAt);
  EXPECT_EQ(p.address, "192.168.1.20");
  EXPECT_EQ(p.areas, kAreas);
  EXPECT_EQ(vectorGet(p.peerVector, rig.hub.store->copyId()), rig.hub.store->ownVersion());
  // The device's stored vector knows the hub's records; its own entry is left out.
  EXPECT_EQ(vectorGet(rig.device.store->syncPeers().vector(), rig.hub.store->copyId()), rig.hub.store->ownVersion());
  EXPECT_EQ(vectorGet(rig.device.store->syncPeers().vector(), rig.device.store->copyId()), 0u);

  // The next session has nothing to send either way.
  const SyncResult again = rig.sync();
  ASSERT_EQ(again.outcome, SyncResult::Outcome::Done);
  EXPECT_EQ(again.sent, 0u);
  EXPECT_EQ(again.received, 0u);

  // The state survives a restart.
  rig.device.reopen();
  EXPECT_EQ(rig.pairing().lastSession, syncedAt);
  EXPECT_EQ(rig.sync().sent, 0u);
}

TEST(SyncSession, BatchesSplitByCountAndSizeAndABigEntryGoesAlone) {
  Rig rig;
  for (int i = 0; i < 40; ++i) rig.device.add("Note");
  rig.device.add("Big", kRoleNote, 70000);
  std::vector<FakeHub::Line> lines;
  const SyncResult r = rig.sync([](FakeHub&) {}, &lines);
  ASSERT_EQ(r.outcome, SyncResult::Outcome::Done);
  size_t batches = 0;
  for (const FakeHub::Line& l : lines) {
    if (!l.fromDevice || l.bytes[4] != static_cast<uint8_t>(Msg::Batch)) continue;
    ++batches;
    const uint16_t count = l.bytes[9] | l.bytes[10] << 8;
    EXPECT_LE(count, kBatchEntries);
    if (l.bytes.size() > kBatchHead + kBatchBytes) {
      EXPECT_EQ(count, 1);
    }
  }
  EXPECT_GE(batches, 3u);  // 40+ small records and one alone
  EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store));
}

TEST(SyncSession, AStepOnALargeEntryShowsTheNoteBothWays) {
  Rig rig;
  rig.device.add("Small", kRoleNote, 70000);  // sent alone, but under kBigStepBytes
  DevHost small(rig.device.clock);
  ASSERT_EQ(rig.sync([](FakeHub&) {}, nullptr, &small).outcome, SyncResult::Outcome::Done);
  EXPECT_EQ(small.bigSteps, 0);

  rig.device.add("Sent", kRoleNote, kBigStepBytes + 10);
  rig.hub.add("Received", kRoleNote, kBigStepBytes + 10);
  DevHost both(rig.device.clock);
  ASSERT_EQ(rig.sync([](FakeHub&) {}, nullptr, &both).outcome, SyncResult::Outcome::Done);
  EXPECT_EQ(both.bigSteps, 2);  // reading the one to send, applying the received one
  EXPECT_FALSE(both.bigNow);    // off again after each step
}

TEST(SyncSession, IdListDropsWhatTheHubRemoved) {
  Rig rig;
  const RecordId gone = rig.device.add("Removed on the desktop long ago");
  const RecordId kept = rig.device.add("Still there");
  rig.hub.add("Paint", kRoleTask);
  // The hub once held both device records and has removed `gone` and its
  // marker; its vector still covers the device's versions.
  {
    FakeHub fake(*rig.hub.store, rig.keep, rig.pairingId, rig.hub.clock.now);
    (void)fake;
  }
  std::vector<uint8_t> e(rig.device.store->recordSize(kept));
  ASSERT_TRUE(rig.device.store->readRecord(kept, e.data()));
  KnowledgeVector ignored;
  ASSERT_EQ(rig.hub.store->applyBatch(e.data(), e.size(), kNow, kAreas, ignored), PimStore::ApplyStatus::Ok);
  vectorRaise(rig.keep.known, rig.device.store->copyId(), rig.device.store->ownVersion());
  rig.keep.fromDevice = rig.device.store->ownVersion();
  const RecordId later = rig.device.add("Written after");  // above the hub's vector: kept and sent

  const SyncResult r = recorded(
      rig, "id-list", "First session after the hub removed a deletion marker: it sends its ID list.", [](FakeHub& h) {
        h.idList = true;
        h.idChunk = 2;
      });
  ASSERT_EQ(r.outcome, SyncResult::Outcome::Done);
  Item out;
  EXPECT_FALSE(rig.device.store->getItem(gone, out));
  EXPECT_TRUE(rig.device.store->getItem(kept, out));
  EXPECT_TRUE(rig.device.store->getItem(later, out));
  EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store));
  // Dropped without a deletion marker.
  EXPECT_EQ(rig.device.store->recordSize(gone), 0u);
}

TEST(SyncSession, IdListLongerThanTheStoreAndAFailedAllocation) {
  // The hub lists IDs this device never held (markers the device removed):
  // more IDs than the device has records.
  {
    Rig rig;
    const RecordId kept = rig.device.add("Kept");
    const size_t before = syncedRecords(*rig.device.store).size();
    const SyncResult r = rig.sync([](FakeHub& h) {
      h.idList = true;
      h.idChunk = 700;
      h.extraListed = 2000;
    });
    ASSERT_EQ(r.outcome, SyncResult::Outcome::Done);
    Item out;
    EXPECT_TRUE(rig.device.store->getItem(kept, out));
    EXPECT_GE(syncedRecords(*rig.device.store).size(), before);
  }
  // PSRAM can't hold the list: Abort 6, nothing deleted, the first session
  // isn't done, and the next sync repeats the list.
  {
    Rig rig;
    rig.device.add("Kept");
    const auto before = syncedRecords(*rig.device.store);
    const SyncResult r = rig.sync([](FakeHub& h) {
      h.idList = true;
      h.failListAlloc = true;
    });
    pim::hostFailNextTryAlloc = false;
    EXPECT_EQ(r.outcome, SyncResult::Outcome::DeviceRefused);
    EXPECT_EQ(r.code, AbortCode::CantStore);
    EXPECT_FALSE(rig.keep.firstDone);
    const SyncResult again = rig.sync([](FakeHub& h) { h.idList = true; });
    EXPECT_EQ(again.outcome, SyncResult::Outcome::Done);
    EXPECT_TRUE(rig.keep.firstDone);
  }
}

TEST(SyncSession, GoStartsTheSessionAndTheNextConnectionWaitsAgain) {
  Rig rig;
  rig.device.add("from the device");
  WaitResult w;
  int waits = 0;
  SyncResult r = rig.waitThenSync([](FakeHub&) {}, &w, &waits);
  EXPECT_EQ(w.outcome, WaitResult::Outcome::Go);
  EXPECT_EQ(waits, 1);
  EXPECT_EQ(r.outcome, SyncResult::Outcome::Done);
  EXPECT_GE(r.sent, 1u);
  EXPECT_TRUE(rig.last);
  EXPECT_EQ(afterWaitSession(r), AfterWait::WaitAgain);
  rig.hub.add("from the desktop");  // a desktop edit, then Sync now again
  r = rig.waitThenSync([](FakeHub&) {}, &w, &waits);
  EXPECT_EQ(w.outcome, WaitResult::Outcome::Go);
  EXPECT_EQ(r.outcome, SyncResult::Outcome::Done);
  EXPECT_EQ(r.sent, 0u);
  EXPECT_EQ(r.received, 1u);
}

TEST(SyncSession, AGoCrossingTheHelloIsSkippedOnlyAfterWaiting) {
  Rig rig;
  rig.device.add("one");
  const SyncResult waited = rig.waitThenSync([](FakeHub& f) { f.goCrossesHello = true; });
  EXPECT_EQ(waited.outcome, SyncResult::Outcome::Done);
  // A session that didn't wait stays strict.
  const SyncResult plain = rig.sync([](FakeHub& f) { f.goCrossesHello = true; });
  EXPECT_EQ(plain.outcome, SyncResult::Outcome::DeviceRefused);
  EXPECT_EQ(plain.code, AbortCode::ProtocolError);
  EXPECT_EQ(rig.lastAbort, static_cast<int>(AbortCode::ProtocolError));
}

TEST(SyncSession, HubRefusals) {
  struct Case {
    const char* name;
    void (*setup)(FakeHub&);
    SyncResult::Outcome outcome;
    AbortCode code;
  };
  const Case cases[] = {
      {"busy", [](FakeHub& h) { h.refuseWith = AbortCode::Busy; }, SyncResult::Outcome::HubRefused, AbortCode::Busy},
      {"protocol", [](FakeHub& h) { h.helloProtocol = 2; }, SyncResult::Outcome::DeviceRefused,
       AbortCode::ProtocolVersion},
      {"pairing", [](FakeHub& h) { h.wrongPairing = true; }, SyncResult::Outcome::DeviceRefused, AbortCode::NotPaired},
      {"ack", [](FakeHub& h) { h.wrongAck = true; }, SyncResult::Outcome::DeviceRefused, AbortCode::ProtocolError},
      {"silent", [](FakeHub& h) { h.silent = true; }, SyncResult::Outcome::Lost, AbortCode::None},
  };
  for (const Case& c : cases) {
    Rig rig;
    rig.device.add("Fence");
    rig.hub.add("Paint", kRoleTask);
    const auto before = syncedRecords(*rig.device.store);
    const SyncResult r = rig.sync(c.setup);
    EXPECT_EQ(r.outcome, c.outcome) << c.name;
    EXPECT_EQ(r.code, c.code) << c.name;
    EXPECT_EQ(syncedRecords(*rig.device.store), before) << c.name;  // nothing received
    EXPECT_EQ(rig.pairing().lastSession, 0) << c.name;
    if (c.outcome == SyncResult::Outcome::DeviceRefused) {
      EXPECT_EQ(rig.lastAbort, static_cast<int>(c.code)) << c.name;
    }
  }
}

TEST(SyncSession, LooksCopiedAfterTheDeviceWentBackwards) {
  Rig rig;
  rig.device.add("Fence");
  ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done);
  // An old copy of the card: the hub has seen device versions above it.
  rig.keep.fromDevice = rig.device.store->ownVersion() + 1;
  const SyncResult r = recorded(rig, "looks-copied",
                                "The hub has seen this copy ID go further than the device now says.", [](FakeHub&) {});
  EXPECT_EQ(r.outcome, SyncResult::Outcome::HubRefused);
  EXPECT_EQ(r.code, AbortCode::LooksCopied);
}

TEST(SyncSession, ClockAheadWritesNothing) {
  Rig rig;
  rig.hub.clock.now = kNow + 2 * kDay;  // the hub's records are two days ahead
  rig.hub.add("From the future", kRoleTask);
  rig.hub.clock.now = kNow;
  const auto before = syncedRecords(*rig.device.store);
  const KnowledgeVector vectorBefore = rig.device.store->syncPeers().vector();
  const SyncResult r =
      recorded(rig, "clock-ahead", "The hub's records are two days ahead of both clocks.", [](FakeHub&) {});
  EXPECT_EQ(r.outcome, SyncResult::Outcome::DeviceRefused);
  EXPECT_EQ(r.code, AbortCode::ClockAhead);
  EXPECT_EQ(rig.lastAbort, 9);
  EXPECT_EQ(syncedRecords(*rig.device.store), before);
  EXPECT_EQ(rig.device.store->syncPeers().vector().size(), vectorBefore.size());
}

TEST(SyncSession, ClockComesFromTheHubWhenUnknownOrFarOff) {
  struct Case {
    int64_t device;
    bool set;
  };
  const Case cases[] = {{0, true}, {kNow - 3600000, true}, {kNow + 60000, false}, {kNow - 119000, false}};
  for (const Case& c : cases) {
    Rig rig;
    rig.device.clock.now = c.device;
    const SyncResult r = rig.sync();
    ASSERT_EQ(r.outcome, SyncResult::Outcome::Done);
    EXPECT_EQ(r.clockSet, c.set) << c.device;
    EXPECT_EQ(rig.device.clock.now, c.set ? kNow : c.device);
    EXPECT_EQ(r.clockShiftMs, c.set && c.device != 0 ? kNow - c.device : 0);
  }
}

TEST(SyncSession, ANewHubCopyIdResetsThePeerVector) {
  Rig rig;
  Pairing p = rig.pairing();
  p.peer = 12345;  // the copy ID stored at pairing, before the desktop's reset
  vectorRaise(p.peerVector, 12345, 99);
  p.peerOwnHighest = 99;
  ASSERT_TRUE(rig.device.store->syncPeers().savePairing(p));
  // A hub that answers Abort right after its Hello: the reset is already stored.
  const SyncResult r = rig.sync([](FakeHub& h) { h.cutAfter = 2; });
  EXPECT_EQ(r.outcome, SyncResult::Outcome::Lost);
  rig.device.reopen();
  const Pairing after = rig.pairing();
  EXPECT_EQ(after.peer, rig.hub.store->copyId());
  EXPECT_TRUE(after.peerVector.empty());
  EXPECT_EQ(after.peerOwnHighest, 0u);
}

TEST(SyncSession, KeepalivesAreIgnored) {
  Rig rig;
  rig.device.add("Fence");
  const SyncResult r = rig.sync([](FakeHub& h) { h.keepalives = true; });
  EXPECT_EQ(r.outcome, SyncResult::Outcome::Done);
}

TEST(SyncSession, CancelStopsAtABatchBoundaryAndTheNextSyncFinishes) {
  for (int after : {0, 1, 3}) {
    Rig rig;
    for (int i = 0; i < 3; ++i) rig.device.add("Mine");
    for (int i = 0; i < 3; ++i) rig.hub.add("Theirs", kRoleTask);
    DevHost options(rig.device.clock);
    options.cancelAfter = after;
    std::vector<FakeHub::Line> lines;
    const SyncResult r = rig.sync([](FakeHub& h) { h.batchEntries = 1; }, &lines, &options);
    EXPECT_EQ(r.outcome, SyncResult::Outcome::Cancelled) << after;
    EXPECT_EQ(r.code, AbortCode::Cancelled);
    EXPECT_EQ(rig.lastAbort, 7);
    // Every batch sent before the cancel was acked first.
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines.back().bytes[4], static_cast<uint8_t>(Msg::Abort));
    const SyncResult done = rig.sync();
    ASSERT_EQ(done.outcome, SyncResult::Outcome::Done) << after;
    EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store)) << after;
  }
}

// A session cut after every possible number of messages, then a whole one:
// the stores end equal, and nothing is received twice.
TEST(SyncSession, CutAtEveryMessageBoundaryResumes) {
  // How many messages a whole session takes.
  size_t total = 0;
  auto build = [](Rig& rig) {
    for (int i = 0; i < 3; ++i) rig.device.add("Mine");
    for (int i = 0; i < 3; ++i) rig.hub.add("Theirs", kRoleTask);
  };
  auto setup = [](FakeHub& h) {
    h.batchEntries = 1;
    h.idList = true;
  };
  {
    Rig rig;
    build(rig);
    std::vector<FakeHub::Line> lines;
    ASSERT_EQ(rig.sync(setup, &lines).outcome, SyncResult::Outcome::Done);
    total = lines.size();
  }
  ASSERT_GT(total, 10u);
  for (size_t cut = 0; cut < total; ++cut) {
    Rig rig;
    build(rig);
    const auto hubAtStart = syncedRecords(*rig.hub.store);
    const SyncResult first = rig.sync([&](FakeHub& h) {
      setup(h);
      h.cutAfter = static_cast<int>(cut);
    });
    // Cut before the device's own Done arrives: the device has finished.
    if (cut + 1 < total) {
      EXPECT_NE(first.outcome, SyncResult::Outcome::Done) << cut;
    }
    rig.device.reopen();  // as after a restart
    const SyncResult second = rig.sync(setup);
    ASSERT_EQ(second.outcome, SyncResult::Outcome::Done) << cut;
    EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store)) << cut;
    // Each of the hub's records was written on the device once.
    EXPECT_LE(first.received + second.received, hubAtStart.size()) << cut;
  }
}

// --- A store lock shared with the loop task (design D15) ---

namespace {

// A host whose store steps take a lock shared with another thread, timing each step.
struct LockedHost final : SyncHost {
  Clock& clock;
  std::mutex& lock;
  std::function<void()> betweenSteps;  // runs on each progress call (outside any step)
  int refuseStep = -1;                 // the step (counted from 0) refused, -1 for none
  uint32_t now = 0;
  std::chrono::steady_clock::time_point stepStart;
  double longestStepMs = 0;
  std::atomic<int> begun{0};  // steps begun, read by the other thread
  int steps = 0;              // steps ended
  int afterRefusal = 0;       // steps asked for after the refused one
  bool refused = false;
  int depth = 0;
  bool nested = false;
  LockedHost(Clock& c, std::mutex& m) : clock(c), lock(m) {}
  uint32_t millis() override { return now += 10; }
  int64_t trustedMs() override { return clock.now; }
  void setTrustedMs(int64_t ms) override { clock.now = ms; }
  void progress(uint32_t, uint32_t) override {
    if (betweenSteps) betweenSteps();
  }
  bool storeStep(bool begin) override {
    if (begin) {
      if (refused) ++afterRefusal;
      if (begun.load() == refuseStep) {
        refused = true;
        begun.fetch_add(1);
        return false;
      }
      nested = nested || depth > 0;
      ++depth;
      lock.lock();
      begun.fetch_add(1);
      stepStart = std::chrono::steady_clock::now();
      return true;
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - stepStart).count();
    longestStepMs = std::max(longestStepMs, ms);
    ++steps;
    --depth;
    lock.unlock();
    return true;
  }
};

bool holdsTitle(PimStore& store, const char* title) {
  bool found = false;
  store.forEachItem([&](const ItemSummary& s) { found = found || s.title == title; });
  return found;
}

void retitle(PimStore& store, const RecordId& id, const char* title) {
  Item item;
  ASSERT_TRUE(store.getItem(id, item));
  item.title = title;
  ASSERT_TRUE(store.saveItem(item));
}

}  // namespace

// The loop task edits between two batches the device sends. End must not
// claim that edit (the hub would raise its vector over it and never ask for
// it); the next session sends it.
TEST(SyncSession, AnEditBetweenBatchesIsSentByTheNextSession) {
  Rig rig;
  for (int i = 0; i < 40; ++i) rig.device.add("Note");  // two batches
  std::mutex lock;
  LockedHost host(rig.device.clock, lock);
  bool edited = false;
  host.betweenSteps = [&] {
    if (edited) return;
    edited = true;
    const std::lock_guard<std::mutex> g(lock);  // as the loop task would
    rig.device.add("Typed during the sync");
  };
  FakeHub fake(*rig.hub.store, rig.keep, rig.pairingId, rig.hub.clock.now);
  ASSERT_EQ(runDeviceSession(*rig.device.store, rig.pairing(), rig.address, fake, host).outcome,
            SyncResult::Outcome::Done);
  ASSERT_TRUE(edited);
  EXPECT_FALSE(host.nested);
  EXPECT_FALSE(holdsTitle(*rig.hub.store, "Typed during the sync"));
  ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done);
  EXPECT_TRUE(holdsTitle(*rig.hub.store, "Typed during the sync"));
  EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store));
}

// A listed record edited before its batch is read is not sent in that batch:
// its new version is above End's vector, and a hub that acked the batch must
// not raise its vector past the records still to come. The connection drops
// after that batch; the next session sends the rest and the edit.
TEST(SyncSession, AListedRecordEditedBeforeItsBatchWaitsForTheNextSession) {
  Rig rig;
  std::vector<RecordId> ids;
  for (int i = 0; i < 80; ++i) ids.push_back(rig.device.add("Note"));  // batches of 32, 32, 16
  std::mutex lock;
  LockedHost host(rig.device.clock, lock);
  bool edited = false;
  host.betweenSteps = [&] {  // after batch 1
    if (edited) return;
    edited = true;
    const std::lock_guard<std::mutex> g(lock);
    retitle(*rig.device.store, ids[40], "Edited in batch 2");
  };
  FakeHub fake(*rig.hub.store, rig.keep, rig.pairingId, rig.hub.clock.now);
  fake.cutAfter = 6;  // Hello, Hello, Batch, Ack, Batch, Ack
  EXPECT_EQ(runDeviceSession(*rig.device.store, rig.pairing(), rig.address, fake, host).outcome,
            SyncResult::Outcome::Lost);
  ASSERT_TRUE(edited);
  EXPECT_FALSE(holdsTitle(*rig.hub.store, "Edited in batch 2"));
  ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done);
  EXPECT_TRUE(holdsTitle(*rig.hub.store, "Edited in batch 2"));
  EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store));
}

// An unlisted record (the hub already had it) is edited, then a listed one:
// sending the listed edit would claim the unlisted one, which is never sent.
TEST(SyncSession, AnUnlistedEditThenAListedEditAreBothSentNextSession) {
  Rig rig;
  const RecordId old = rig.device.add("Synced before");
  ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done);
  std::vector<RecordId> ids;
  for (int i = 0; i < 40; ++i) ids.push_back(rig.device.add("Note"));  // two batches
  std::mutex lock;
  LockedHost host(rig.device.clock, lock);
  bool edited = false;
  host.betweenSteps = [&] {
    if (edited) return;
    edited = true;
    const std::lock_guard<std::mutex> g(lock);
    retitle(*rig.device.store, old, "Unlisted edit");
    retitle(*rig.device.store, ids[35], "Listed edit");
  };
  FakeHub fake(*rig.hub.store, rig.keep, rig.pairingId, rig.hub.clock.now);
  ASSERT_EQ(runDeviceSession(*rig.device.store, rig.pairing(), rig.address, fake, host).outcome,
            SyncResult::Outcome::Done);
  ASSERT_TRUE(edited);
  ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done);
  EXPECT_TRUE(holdsTitle(*rig.hub.store, "Unlisted edit"));
  EXPECT_TRUE(holdsTitle(*rig.hub.store, "Listed edit"));
  EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store));
}

// After a reset of the sync identity the records keep their old origins
// (the device's old copy ID and the hub's), which the new vector doesn't
// name: a fresh hub must still get every one.
TEST(SyncSession, AFreshHubGetsEveryRecordAfterAnIdentityReset) {
  Rig rig;
  for (int i = 0; i < 40; ++i) rig.device.add("Device note");
  for (int i = 0; i < 5; ++i) rig.hub.add("Hub note");
  ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done);
  ASSERT_TRUE(rig.device.store->resetSyncIdentity());
  Copy fresh{33};
  HubKeep keep;
  keep.device = rig.device.store->copyId();
  Pairing p;
  p.id = rig.pairingId;
  p.peer = fresh.store->copyId();
  p.name = "New desktop";
  ASSERT_TRUE(rig.device.store->syncPeers().savePairing(p));
  FakeHub fake(*fresh.store, keep, rig.pairingId, fresh.clock.now);
  DevHost host(rig.device.clock);
  ASSERT_EQ(runDeviceSession(*rig.device.store, rig.device.store->syncPeers().pairings().at(0), rig.address, fake, host)
                .outcome,
            SyncResult::Outcome::Done);
  EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*fresh.store));
}

// The host refuses a store step mid-session: the session asks for no more,
// ends Cancelled, and the next session finishes the work.
TEST(SyncSession, ARefusedStoreStepEndsTheSessionCancelled) {
  for (const int refuse : {0, 1, 2, 3}) {
    Rig rig;
    for (int i = 0; i < 40; ++i) rig.device.add("Note");
    for (int i = 0; i < 40; ++i) rig.hub.add("Hub note");
    std::mutex lock;
    LockedHost host(rig.device.clock, lock);
    host.refuseStep = refuse;
    FakeHub fake(*rig.hub.store, rig.keep, rig.pairingId, rig.hub.clock.now);
    const SyncResult r = runDeviceSession(*rig.device.store, rig.pairing(), rig.address, fake, host);
    EXPECT_EQ(r.outcome, SyncResult::Outcome::Cancelled) << refuse;
    EXPECT_EQ(fake.deviceAbort, static_cast<int>(AbortCode::Cancelled)) << refuse;
    EXPECT_EQ(host.afterRefusal, 0) << refuse;
    EXPECT_EQ(host.steps, refuse) << refuse;
    ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done) << refuse;
    EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store)) << refuse;
  }
}

// A "loop task" thread reads and writes the device store under the lock while
// a session runs on another thread with ~64 KB batches both ways. Run under
// -fsanitize=thread to check no store access escapes the steps.
TEST(SyncSession, ALoopTaskUsingTheStoreDuringASessionKeepsBothCopiesWhole) {
  Rig rig;
  for (int i = 0; i < 160; ++i) rig.device.add("Device note", kRoleNote, 1900);  // ~64 KB per 32-entry batch
  for (int i = 0; i < 160; ++i) rig.hub.add("Hub note", kRoleNote, 1900);
  std::mutex lock;
  LockedHost host(rig.device.clock, lock);
  FakeHub fake(*rig.hub.store, rig.keep, rig.pairingId, rig.hub.clock.now);
  const Pairing pairing = rig.pairing();
  std::atomic<bool> finished{false};
  SyncResult result;
  std::thread worker([&] {
    result = runDeviceSession(*rig.device.store, pairing, rig.address, fake, host);
    finished.store(true);
  });
  std::vector<int> readAt;  // steps begun when each read or write ran
  std::vector<int> writeAt;
  double longestWaitMs = 0;
  while (!finished.load()) {
    const auto asked = std::chrono::steady_clock::now();
    {
      const std::lock_guard<std::mutex> g(lock);
      longestWaitMs = std::max(
          longestWaitMs, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - asked).count());
      size_t titles = 0;
      rig.device.store->forEachItem([&](const ItemSummary& s) { titles += s.title.size(); });
      EXPECT_GT(titles, 0u);
      readAt.push_back(host.begun.load());
      if (readAt.size() % 50 == 0) {
        Item item;
        item.title = "Typed while syncing";
        item.roles = kRoleNote;
        EXPECT_TRUE(rig.device.store->createItem(item));
        writeAt.push_back(host.begun.load());
      }
    }
    std::this_thread::yield();
  }
  worker.join();
  ASSERT_EQ(result.outcome, SyncResult::Outcome::Done);
  EXPECT_FALSE(host.nested);
  // Only what ran after the first step began and before the last one began
  // was really in the middle of the session.
  const int last = host.steps;
  const auto inside = [&](const std::vector<int>& at) {
    return std::count_if(at.begin(), at.end(), [&](int b) { return b >= 1 && b < last; });
  };
  const auto reads = inside(readAt);
  const auto writes = inside(writeAt);
  EXPECT_GT(reads, 0);
  EXPECT_GT(writes, 0);
  ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done);  // carries the edits made meanwhile
  EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store));
  std::printf(
      "[store lock] 64 KB batches: %d steps, longest step %.2f ms, longest loop wait %.2f ms, "
      "%ld reads and %ld writes mid-session\n",
      host.steps, host.longestStepMs, longestWaitMs, static_cast<long>(reads), static_cast<long>(writes));
}

// Times the longest store step for one ~1 MB entry each way, with a store of
// `fill` other items (applyBatch rebuilds the time index over all items).
TEST(SyncSession, TimesTheLongestStoreStepForBigEntries) {
  for (const int fill : {0, 2000}) {
    Rig rig;
    for (int i = 0; i < fill; ++i) rig.device.add("Filler", kRoleNote);
    ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done);  // fillers out of the way
    rig.hub.add("Big from the hub", kRoleNote, 1000000);
    rig.device.add("Big from the device", kRoleNote, 1000000);
    std::mutex lock;
    LockedHost host(rig.device.clock, lock);
    FakeHub fake(*rig.hub.store, rig.keep, rig.pairingId, rig.hub.clock.now);
    fake.batchEntries = 1;
    const auto start = std::chrono::steady_clock::now();
    const SyncResult r = runDeviceSession(*rig.device.store, rig.pairing(), rig.address, fake, host);
    const double totalMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    ASSERT_EQ(r.outcome, SyncResult::Outcome::Done);
    EXPECT_TRUE(holdsTitle(*rig.device.store, "Big from the hub"));
    EXPECT_TRUE(holdsTitle(*rig.hub.store, "Big from the device"));
    std::printf("[store lock] 1 MB entries, %d other items: %d steps, longest step %.2f ms, session %.2f ms\n", fill,
                host.steps, host.longestStepMs, totalMs);
  }
}

// --- Background sync on the store gate (task 11.2, design D15) ---

namespace {

class HostGateLock final : public StoreLock {
 public:
  bool take(uint32_t waitMs) override { return m.try_lock_for(std::chrono::milliseconds(waitMs)); }
  void give() override { m.unlock(); }

 private:
  std::recursive_timed_mutex m;
};

// The firmware's background host: timed takes of the gate, refused on a new
// generation; the first step marks the device's edits sent.
struct GateHost final : SyncHost {
  Clock& clock;
  StoreGate& gate;
  uint32_t generation;
  bool first = true;
  uint32_t atHello = 0;
  std::atomic<int> steps{0};
  GateHost(Clock& c, StoreGate& g) : clock(c), gate(g), generation(g.generation()) {}
  uint32_t millis() override { return 0; }
  int64_t trustedMs() override { return clock.now; }
  void setTrustedMs(int64_t ms) override { clock.now = ms; }
  void storeChanged() override { gate.noteChange(); }
  bool storeStep(bool begin) override {
    if (!begin) {
      gate.lock().give();
      return true;
    }
    if (!takeForStep(gate, generation, [] { return false; }, 5)) return false;
    if (first) atHello = gate.editCount();
    first = false;
    steps.fetch_add(1);
    return true;
  }
};

}  // namespace

// Scenario "Editing during a background sync": a loop thread takes the gate
// for each pass and edits now and then; each edit is saved, marked pending,
// and reaches the hub by the next sync. Run under -fsanitize=thread too.
TEST(SyncBackground, EditsDuringABackgroundSessionAreSavedAndSentNext) {
  Rig rig;
  for (int i = 0; i < 160; ++i) rig.device.add("Device note", kRoleNote, 1900);
  for (int i = 0; i < 160; ++i) rig.hub.add("Hub note", kRoleNote, 1900);
  HostGateLock lock;
  StoreGate gate(lock);
  GateHost host(rig.device.clock, gate);
  FakeHub fake(*rig.hub.store, rig.keep, rig.pairingId, rig.hub.clock.now);
  const Pairing pairing = rig.pairing();
  std::atomic<bool> finished{false};
  SyncResult result;
  std::thread worker([&] {
    result = runDeviceSession(*rig.device.store, pairing, rig.address, fake, host);
    if (result.outcome == SyncResult::Outcome::Done) gate.markEditsSent(host.atHello);
    finished.store(true);
  });
  int passes = 0;
  int editsAfterHello = 0;
  while (!finished.load()) {
    {
      const GateHold pass(gate);
      const uint32_t before = rig.device.store->contentVersion();
      if (++passes % 40 == 0) {
        Item item;
        item.title = "Typed during a background sync";
        item.roles = kRoleNote;
        EXPECT_TRUE(rig.device.store->createItem(item));
        if (host.steps.load() > 0) ++editsAfterHello;
      }
      if (rig.device.store->contentVersion() != before) gate.noteEdit();
    }
    std::this_thread::yield();
  }
  worker.join();
  ASSERT_EQ(result.outcome, SyncResult::Outcome::Done);
  EXPECT_GE(gate.changes(), 5u);  // one per received batch: the loop task reloads during the session
  if (editsAfterHello > 0) {
    EXPECT_TRUE(gate.editsPending());
  }
  ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done);
  EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store));
  std::printf("[background] %d loop passes, %d edits after Hello\n", passes, editsAfterHello);
}

// A restore or import (a new generation) ends a background session at its
// next step; both copies stay whole and the next sync finishes.
TEST(SyncBackground, ANewGenerationEndsTheSessionAtItsNextStep) {
  Rig rig;
  for (int i = 0; i < 100; ++i) rig.hub.add("Hub note", kRoleNote, 1900);
  HostGateLock lock;
  StoreGate gate(lock);
  GateHost host(rig.device.clock, gate);
  FakeHub fake(*rig.hub.store, rig.keep, rig.pairingId, rig.hub.clock.now);
  fake.batchEntries = 1;
  struct Ender final : SyncHost {
    GateHost& inner;
    StoreGate& gate;
    int steps = 0;
    Ender(GateHost& h, StoreGate& g) : inner(h), gate(g) {}
    uint32_t millis() override { return 0; }
    int64_t trustedMs() override { return inner.trustedMs(); }
    void setTrustedMs(int64_t ms) override { inner.setTrustedMs(ms); }
    bool storeStep(bool begin) override {
      if (begin && ++steps == 5) gate.endBackgroundSessions();
      return inner.storeStep(begin);
    }
  } ender(host, gate);
  const SyncResult r = runDeviceSession(*rig.device.store, rig.pairing(), rig.address, fake, ender);
  EXPECT_EQ(r.outcome, SyncResult::Outcome::Cancelled);
  const GateHold free(gate, 0);
  EXPECT_TRUE(free.ok());  // nothing left held
  ASSERT_EQ(rig.sync().outcome, SyncResult::Outcome::Done);
  EXPECT_EQ(syncedRecords(*rig.device.store), syncedRecords(*rig.hub.store));
}

// Edits stay pending when the session does not finish (task 11.2 review).
TEST(SyncBackground, EditsStayPendingWhenTheSessionDoesNotFinish) {
  Rig rig;
  HostGateLock lock;
  StoreGate gate(lock);
  gate.noteEdit();
  GateHost host(rig.device.clock, gate);
  FakeHub fake(*rig.hub.store, rig.keep, rig.pairingId, rig.hub.clock.now);
  fake.refuseWith = AbortCode::Busy;  // after the device's Hello step
  const SyncResult r = runDeviceSession(*rig.device.store, rig.pairing(), rig.address, fake, host);
  ASSERT_EQ(r.outcome, SyncResult::Outcome::HubRefused);
  if (r.outcome == SyncResult::Outcome::Done) gate.markEditsSent(host.atHello);
  EXPECT_TRUE(gate.editsPending());
}
