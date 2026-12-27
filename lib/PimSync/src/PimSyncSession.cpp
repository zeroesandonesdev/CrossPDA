#include "PimSyncSession.h"

#include <algorithm>
#include <cstring>

#include "PimPairing.h"

namespace pim {
namespace sync {

const uint8_t kSyncAreas[2] = {1, 13};

void sendAbort(SyncTransport& t, AbortCode code) {
  MessageWriter w(Msg::Abort);
  w.u8(static_cast<uint8_t>(code));
  w.text("", 0);
  const PVector<uint8_t>& m = w.finish();
  t.write(m.data(), m.size());
}

namespace {

using Got = FrameReader::Got;

constexpr uint32_t kIdleMs = 30000;         // "Timing, keepalive and cancel"
constexpr uint32_t kKeepaliveMs = 10000;    // waiting: Keepalive after 10 s without sending
constexpr uint32_t kWaitSliceMs = 200;      // waiting: how often a cancel is seen
constexpr uint32_t kWaitMaxMessage = 1024;  // waiting: Keepalive, Go or an Abort with a short reason
constexpr uint32_t kPairStepMs = 10000;     // pairing, per message
constexpr uint32_t kPairUserMs = 120000;    // pairing steps 5-7
constexpr int64_t kClockMarginMs = 120000;
constexpr uint32_t kPairMaxMessage = 512;  // the largest pairing message is under 100 bytes

uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }

bool send(SyncTransport& t, MessageWriter& w) {
  const PVector<uint8_t>& m = w.finish();
  return t.write(m.data(), m.size());
}

// SyncHost::bigStep around a step when `on`.
class BigStep {
 public:
  BigStep(SyncHost& h, bool on) : h(h), on(on) {
    if (on) h.bigStep(true);
  }
  ~BigStep() {
    if (on) h.bigStep(false);
  }
  BigStep(const BigStep&) = delete;
  BigStep& operator=(const BigStep&) = delete;

 private:
  SyncHost& h;
  bool on;
};

// Waits for the next message other than Keepalive; `idleMs` restarts with
// every byte that arrives.
Got expect(FrameReader& r, SyncTransport& t, SyncHost& h, uint32_t idleMs) {
  uint32_t start = h.millis();
  uint32_t seen = r.bytesIn;
  for (;;) {
    const uint32_t waited = h.millis() - start;
    if (waited >= idleMs) return Got::Closed;
    const Got g = r.poll(t, idleMs - waited);
    if (g == Got::Message && r.type() == Msg::Keepalive) {
      start = h.millis();
      continue;
    }
    if (g != Got::Waiting) return g;
    if (r.bytesIn != seen) {
      seen = r.bytesIn;
      start = h.millis();
    }
  }
}

PVector<uint8_t> common(const uint8_t* mine, size_t n, const PVector<uint8_t>& theirs) {
  PVector<uint8_t> out;
  for (size_t i = 0; i < n; ++i) {
    if (std::find(theirs.begin(), theirs.end(), mine[i]) != theirs.end()) out.push_back(mine[i]);
  }
  return out;
}

// The hub's ID list, in PSRAM; growth that can't be had is reported, not fatal.
struct IdList {
  RecordId* ids = nullptr;
  size_t count = 0;
  size_t cap = 0;
  ~IdList() { psramFree(ids); }
  bool add(const uint8_t* bytes, size_t n) {
    if (count + n > cap) {
      const size_t want = std::max<size_t>(std::max<size_t>(cap * 2, count + n), 1024);
      auto* grown = static_cast<RecordId*>(psramTryAlloc(want * sizeof(RecordId)));
      if (grown == nullptr) return false;
      if (count > 0) std::memcpy(grown, ids, count * sizeof(RecordId));
      psramFree(ids);
      ids = grown;
      cap = want;
    }
    std::memcpy(ids + count, bytes, n * sizeof(RecordId));
    count += n;
    return true;
  }
};

struct Owned {
  uint8_t* p;
  explicit Owned(size_t n) : p(static_cast<uint8_t*>(psramTryAlloc(n))) {}
  ~Owned() { psramFree(p); }
  Owned(const Owned&) = delete;
  Owned& operator=(const Owned&) = delete;
};

class Session {
 public:
  Session(PimStore& store, const Pairing& pairing, const PString& address, SyncTransport& t, SyncHost& h,
          bool fromWaiting)
      : store(store), peers(store.syncPeers()), p(pairing), address(address), t(t), h(h), fromWaiting(fromWaiting) {}

  SyncResult run() {
    if (hello() && sendChanges() && receiveChanges() && finish()) out.outcome = SyncResult::Outcome::Done;
    return out;
  }

 private:
  KnowledgeVector ownVector() const {
    KnowledgeVector v = vector;
    if (store.ownVersion() > 0) vectorRaise(v, store.copyId(), store.ownVersion());
    return v;
  }

  bool lost() {
    out.outcome = SyncResult::Outcome::Lost;
    return false;
  }

  // A store step (SyncHost::storeStep) that refuse() ends before it sends
  // Abort, so the store lock is never held over a network write.
  struct Locked {
    Session& s;
    StoreStep step;
    explicit Locked(Session& session) : s(session), step(session.h) { s.active = &step; }
    ~Locked() { s.active = nullptr; }
    bool ok() const { return step.ok(); }
    void release() { step.release(); }
    Locked(const Locked&) = delete;
    Locked& operator=(const Locked&) = delete;
  };

  bool refuse(AbortCode code) {
    if (active != nullptr) active->release();
    sendAbort(t, code);
    out.outcome = code == AbortCode::Cancelled ? SyncResult::Outcome::Cancelled : SyncResult::Outcome::DeviceRefused;
    out.code = code;
    return false;
  }

  bool emit(MessageWriter& w) { return send(t, w) || lost(); }

  // The next message; false (outcome set) on Abort, a close or a bad frame.
  bool receive() {
    switch (expect(r, t, h, kIdleMs)) {
      case Got::Message:
        break;
      case Got::Bad:
        return refuse(AbortCode::ProtocolError);
      case Got::NoMemory:
        return refuse(AbortCode::CantStore);
      default:
        return lost();
    }
    if (r.type() != Msg::Abort) return true;
    out.outcome = SyncResult::Outcome::HubRefused;
    out.code = static_cast<AbortCode>(r.payloadSize() > 0 ? r.payload()[0] : 0);
    return false;
  }

  bool cancelled() { return h.cancelRequested() && !refuse(AbortCode::Cancelled); }

  bool hello() {
    Hello mine;
    {
      Locked step(*this);
      if (!step.ok()) return refuse(AbortCode::Cancelled);  // the store was refused
      vector = peers.vector();
      mine.copy = store.copyId();
      mine.vector = ownVector();
    }
    mine.pairing = p.id;
    mine.timeMs = h.trustedMs();
    mine.areas.assign(kSyncAreas, kSyncAreas + sizeof(kSyncAreas));
    MessageWriter w(Msg::Hello);
    writeHello(w, mine);
    if (!emit(w) || !receive()) return false;
    while (fromWaiting && r.type() == Msg::Go) {  // sent before the hub saw this Hello
      if (!receive()) return false;
    }
    if (r.type() != Msg::Hello) return refuse(AbortCode::ProtocolError);
    Reader in(r.payload(), r.payloadSize());
    if (!readHello(in, hub)) return refuse(AbortCode::ProtocolError);
    if (hub.protocol != kProtocolVersion) return refuse(AbortCode::ProtocolVersion);
    if (hub.format > kFormatVersion) return refuse(AbortCode::FormatVersion);
    if (hub.pairing != p.id) return refuse(AbortCode::NotPaired);
    if (hub.role != 2) return refuse(AbortCode::ProtocolError);
    if (hub.copy != p.peer) {  // the hub's store is another copy now (D10)
      p.peer = hub.copy;
      p.peerVector.clear();
      p.peerOwnHighest = 0;
      Locked step(*this);
      if (!step.ok()) return refuse(AbortCode::Cancelled);  // the store was refused
      if (!peers.savePairing(p)) return refuse(AbortCode::CantStore);
    }
    const int64_t before = h.trustedMs();
    if (hub.timeMs > 0 &&
        (before <= 0 || hub.timeMs - before > kClockMarginMs || before - hub.timeMs > kClockMarginMs)) {
      h.setTrustedMs(hub.timeMs);
      out.clockSet = true;
      out.clockShiftMs = before > 0 ? hub.timeMs - before : 0;
    }
    shared = common(kSyncAreas, sizeof(kSyncAreas), hub.areas);
    return !cancelled();
  }

  bool sendChanges() {
    const PVector<uint8_t> previous = common(kSyncAreas, sizeof(kSyncAreas), p.areas);
    PVector<RecordId> ids;
    PVector<VectorEntry> chosen;  // each listed record's origin and version when chosen
    KnowledgeVector sentVector;   // End claims only what was chosen to send
    {
      Locked step(*this);
      if (!step.ok()) return refuse(AbortCode::Cancelled);  // the store was refused
      ids = store.idsToSend(hub.vector, shared, previous);
      chosen.resize(ids.size());
      for (size_t k = 0; k < ids.size(); ++k) store.recordVersion(ids[k], chosen[k].version, chosen[k].copy);
      sentVector = ownVector();
    }
    Owned small(kBatchHead + kBatchBytes);
    if (small.p == nullptr) return refuse(AbortCode::CantStore);
    uint32_t sequence = 0;
    // A batch carries only the version chosen with sentVector, so neither a
    // batch nor End claims more than was sent: a record changed since the
    // list was chosen goes next session, and one removed meanwhile
    // (compacted, so the hub already holds it) is skipped.
    const auto stillToSend = [&](const size_t k) {
      uint64_t version = 0;
      CopyId origin = 0;
      return store.recordVersion(ids[k], version, origin) && version == chosen[k].version && origin == chosen[k].copy;
    };
    for (size_t i = 0; i < ids.size();) {
      uint8_t* batch = small.p;
      size_t fill = kBatchHead;
      uint16_t count = 0;
      // Reading this batch; released before it is sent.
      Locked step(*this);
      if (!step.ok()) return refuse(AbortCode::Cancelled);  // the store was refused
      while (i < ids.size() && !stillToSend(i)) ++i;
      if (i == ids.size()) break;
      const uint32_t first = store.recordSize(ids[i]);
      Owned big(first > kBatchBytes ? kBatchHead + first : 0);
      if (first > kBatchBytes) {  // sent alone
        if (big.p == nullptr) return refuse(AbortCode::CantStore);
        batch = big.p;
        const BigStep bigRead(h, first >= kBigStepBytes);
        if (!store.readRecord(ids[i], batch + fill)) return refuse(AbortCode::CantStore);
        fill += first;
        count = 1;
        ++i;
      }
      while (batch == small.p && i < ids.size() && count < kBatchEntries) {
        if (!stillToSend(i)) {
          ++i;
          continue;
        }
        const uint32_t size = store.recordSize(ids[i]);
        if (size > kBatchBytes || fill - kBatchHead + size > kBatchBytes) break;
        if (!store.readRecord(ids[i], batch + fill)) return refuse(AbortCode::CantStore);
        fill += size;
        ++count;
        ++i;
      }
      step.release();
      ++sequence;
      for (int k = 0; k < 4; ++k) {
        batch[k] = static_cast<uint8_t>(fill >> (8 * k));
        batch[5 + k] = static_cast<uint8_t>(sequence >> (8 * k));
      }
      batch[4] = static_cast<uint8_t>(Msg::Batch);
      batch[9] = static_cast<uint8_t>(count);
      batch[10] = static_cast<uint8_t>(count >> 8);
      if (!t.write(batch, fill)) return lost();
      if (!receive()) return false;
      if (r.type() != Msg::Ack || r.payloadSize() < 4 || le32(r.payload()) != sequence)
        return refuse(AbortCode::ProtocolError);
      out.sent += count;
      h.progress(out.sent, out.received);
      if (cancelled()) return false;
    }
    MessageWriter end(Msg::End);
    end.vector(sentVector);
    return emit(end);
  }

  bool receiveBatch(uint32_t sequence) {
    Reader in(r.payload(), r.payloadSize());
    const uint32_t got = in.u32();
    const uint16_t count = in.u16();
    if (!in.good() || got != sequence) return refuse(AbortCode::ProtocolError);
    const uint8_t* entries = r.payload() + 6;
    const size_t avail = r.payloadSize() - 6;
    size_t len = 0;
    uint64_t peerHighest = 0;
    for (uint16_t k = 0; k < count; ++k) {  // bytes after `count` entries are ignored
      if (avail - len < 40) return refuse(AbortCode::ProtocolError);
      const uint32_t size = le32(entries + len + 2);
      if (size < 40 || size > avail - len) return refuse(AbortCode::ProtocolError);
      if (getLe64(entries + len + 24) == p.peer) peerHighest = std::max(peerHighest, getLe64(entries + len + 32));
      len += size;
    }
    PimStore::ApplyReport report;
    if (cancelled()) return false;  // a pause or a stop: nothing more is written
    {
      const BigStep big(h, len >= kBigStepBytes);
      Locked step(*this);
      if (!step.ok()) return refuse(AbortCode::Cancelled);  // the store was refused
      switch (store.applyBatch(entries, len, h.trustedMs(), shared, vector, &report)) {
        case PimStore::ApplyStatus::Ok:
          break;
        case PimStore::ApplyStatus::ClockAhead:
          return refuse(AbortCode::ClockAhead);
        case PimStore::ApplyStatus::Damaged:
          return refuse(AbortCode::ProtocolError);
        default:
          return refuse(AbortCode::CantStore);
      }
      if (!peers.saveVector(vector)) return refuse(AbortCode::CantStore);
      if (peerHighest > p.peerOwnHighest) {  // with the vector, as the protocol says
        p.peerOwnHighest = peerHighest;
        if (!peers.savePairing(p)) return refuse(AbortCode::CantStore);
      }
    }
    out.received += report.written;
    if (report.written > 0) h.storeChanged();
    out.settingsChanged = out.settingsChanged || report.settingsChanged;
    out.pinChanged = out.pinChanged || report.pinChanged;
    MessageWriter ack(Msg::Ack);
    ack.u32(sequence);
    if (!emit(ack)) return false;
    h.progress(out.sent, out.received);
    return !cancelled();
  }

  bool receiveChanges() {
    for (uint32_t sequence = 1;; ++sequence) {
      if (!receive()) return false;
      if (r.type() == Msg::End) break;
      if (r.type() != Msg::Batch) return refuse(AbortCode::ProtocolError);
      if (!receiveBatch(sequence)) return false;
    }
    KnowledgeVector theirs;
    Reader in(r.payload(), r.payloadSize());
    if (!in.vector(theirs)) return refuse(AbortCode::ProtocolError);
    Locked step(*this);
    if (!step.ok()) return refuse(AbortCode::Cancelled);  // the store was refused
    for (const VectorEntry& e : theirs) {
      if (e.copy != store.copyId()) vectorRaise(vector, e.copy, e.version);
    }
    if (vector.size() > 256) return refuse(AbortCode::CantStore);  // as the hub does
    return peers.saveVector(vector) || refuse(AbortCode::CantStore);
  }

  bool finish() {
    IdList listed;
    bool listing = false;
    bool last = false;
    uint32_t nextChunk = 0;
    Done done;
    for (;;) {
      if (!receive()) return false;
      Reader in(r.payload(), r.payloadSize());
      if (r.type() == Msg::Done && listing == last) {
        if (!readDone(in, done)) return refuse(AbortCode::ProtocolError);
        break;
      }
      if (r.type() != Msg::IdList || last) return refuse(AbortCode::ProtocolError);
      const uint32_t chunk = in.u32();
      last = in.u8() == 1;
      const uint32_t n = in.u32();
      const uint8_t* ids = n <= kIdListChunk ? in.skip(n * 16) : nullptr;
      if (ids == nullptr || chunk != nextChunk) return refuse(AbortCode::ProtocolError);  // chunks count from 0
      if (!listed.add(ids, n)) return refuse(AbortCode::CantStore);
      listing = true;
      nextChunk = chunk + 1;
    }
    Done mine;
    {
      Locked step(*this);
      if (!step.ok()) return refuse(AbortCode::Cancelled);  // the store was refused
      if (listing && !store.dropUnlisted(listed.ids, listed.count, done.vector, shared))
        return refuse(AbortCode::CantStore);
      p.peerVector = done.vector;
      p.lastSession = h.trustedMs();
      p.areas = hub.areas;
      p.address = address;
      if (!peers.savePairing(p)) return refuse(AbortCode::CantStore);
      mine.vector = ownVector();
    }
    if (listing) h.storeChanged();
    out.conflicts = done.conflicts;
    out.restored = done.restored;
    MessageWriter w(Msg::Done);
    writeDone(w, mine);
    return emit(w);
  }

  PimStore& store;
  SyncPeers& peers;
  Pairing p;
  const PString& address;
  SyncTransport& t;
  SyncHost& h;
  bool fromWaiting;
  KnowledgeVector vector;  // this copy's, as stored
  Hello hub;
  PVector<uint8_t> shared;
  FrameReader r;
  SyncResult out;
  StoreStep* active = nullptr;
};

}  // namespace

FrameReader::~FrameReader() { psramFree(buf); }

Got FrameReader::poll(SyncTransport& transport, uint32_t waitMs) {
  if (done) {
    done = false;
    fill = 0;
    want = 0;
  }
  if (fill < 4) {
    const int n = transport.read(head + fill, 4 - fill, waitMs);
    if (n < 0) return Got::Closed;
    fill += n;
    bytesIn += n;
    if (fill < 4) return Got::Waiting;
    want = le32(head);
    if (want < kMinMessage || want > maxSize) return Got::Bad;
    if (want > cap) {
      psramFree(buf);
      buf = static_cast<uint8_t*>(psramTryAlloc(want));
      cap = buf == nullptr ? 0 : want;
      if (buf == nullptr) return Got::NoMemory;
    }
    std::memcpy(buf, head, 4);
  }
  if (fill < want) {
    const int n = transport.read(buf + fill, want - fill, waitMs);
    if (n < 0) return Got::Closed;
    fill += n;
    bytesIn += n;
    if (fill < want) return Got::Waiting;
  }
  done = true;
  return Got::Message;
}

SyncResult runDeviceSession(PimStore& store, const Pairing& pairing, const PString& address, SyncTransport& transport,
                            SyncHost& host, bool fromWaiting) {
  Session session(store, pairing, address, transport, host, fromWaiting);
  return session.run();
}

WaitResult runDeviceWait(SyncTransport& t, SyncHost& h) {
  using Outcome = WaitResult::Outcome;
  WaitResult out;
  auto refuse = [&](AbortCode code, Outcome outcome) {
    sendAbort(t, code);
    out.outcome = outcome;
    out.code = code;
    return out;
  };
  FrameReader r;
  r.maxSize = kWaitMaxMessage;
  MessageWriter wait(Msg::Wait);
  if (!send(t, wait)) return out;
  uint32_t heard = h.millis();  // the hub's bytes and our own Keepalives run on separate clocks
  uint32_t sent = heard;
  uint32_t seen = r.bytesIn;
  bool heardAny = false;  // an Abort 8 before anything else comes from a hub without Wait
  for (;;) {
    if (h.cancelRequested()) return refuse(AbortCode::Cancelled, Outcome::Left);
    if (h.startWanted()) {
      out.outcome = Outcome::Started;
      return out;
    }
    const uint32_t now = h.millis();
    if (now - heard >= kIdleMs) return out;
    if (now - sent >= kKeepaliveMs) {
      MessageWriter k(Msg::Keepalive);
      if (!send(t, k)) return out;
      sent = now;
    }
    const Got g = r.poll(t, kWaitSliceMs);
    if (r.bytesIn != seen) {
      seen = r.bytesIn;
      heard = h.millis();
    }
    switch (g) {
      case Got::Waiting:
        continue;
      case Got::Closed:
        return out;
      case Got::Bad:
        return refuse(AbortCode::ProtocolError, Outcome::DeviceRefused);
      case Got::NoMemory:
        return refuse(AbortCode::CantStore, Outcome::DeviceRefused);
      case Got::Message:
        break;
    }
    switch (r.type()) {
      case Msg::Keepalive:
        heardAny = true;
        continue;
      case Msg::Go:
        out.outcome = Outcome::Go;
        return out;
      case Msg::Abort:
        out.code = static_cast<AbortCode>(r.payloadSize() > 0 ? r.payload()[0] : 0);
        out.outcome = !heardAny && out.code == AbortCode::ProtocolError ? Outcome::OldHub : Outcome::HubRefused;
        return out;
      default:
        return refuse(AbortCode::ProtocolError, Outcome::DeviceRefused);
    }
  }
}

namespace {

class Pairer {
 public:
  Pairer(SyncTransport& t, SyncHost& h) : t(t), h(h) { r.maxSize = kPairMaxMessage; }

  PairResult cancel(uint8_t reason) {
    MessageWriter w(Msg::PairCancel);
    w.u8(reason);
    send(t, w);
    out.outcome = PairResult::Outcome::Cancelled;
    out.reason = reason;
    return out;
  }

  // The next message of type `want` within `ms`; false with `out` set.
  bool next(Msg want, uint32_t ms) {
    const Got g = expect(r, t, h, ms);
    if (g == Got::Message && r.type() == want) return true;
    if (g == Got::Message && r.type() == Msg::PairCancel) {
      out.outcome = PairResult::Outcome::Cancelled;
      out.reason = r.payloadSize() > 0 ? r.payload()[0] : 0;
      out.byHub = true;
    } else if (g == Got::Message || g == Got::Bad || g == Got::NoMemory) {
      cancel(pair_cancel::kMalformed);
    } else {
      out.outcome = PairResult::Outcome::Lost;
    }
    return false;
  }

  SyncTransport& t;
  SyncHost& h;
  FrameReader r;
  PairResult out;
};

}  // namespace

PairResult runDevicePairing(PimStore& store, RandomSource& random, const PString& name, const PString& address,
                            SyncTransport& transport, SyncHost& host, PairingDisplay& display) {
  Pairer pr(transport, host);
  if (name.empty() || name.size() > kNameMax) {  // a local mistake: nothing is sent
    pr.out.outcome = PairResult::Outcome::Cancelled;
    pr.out.reason = pair_cancel::kMalformed;
    return pr.out;
  }
  MessageWriter hello(Msg::PairHello);
  hello.u16(kProtocolVersion);
  hello.u64(store.copyId());
  hello.text(name.data(), name.size());
  if (!send(transport, hello) || !pr.next(Msg::PairCommit, kPairStepMs)) return pr.out;
  Reader commit(pr.r.payload(), pr.r.payloadSize());
  if (commit.u16() != kProtocolVersion) {
    pr.out.outcome = PairResult::Outcome::VersionDiffers;
    return pr.out;
  }
  const CopyId hubCopy = commit.u64();
  PString hubName;
  uint8_t promised[32];
  if (!commit.text(hubName, kNameMax) || hubName.empty() || !commit.bytes(promised, 32))
    return pr.cancel(pair_cancel::kMalformed);

  struct Secret {  // wiped on every return
    uint8_t priv[32];
    uint8_t shared[32];
    PairingSecrets derived;
    ~Secret() { wipe(this, sizeof(*this)); }
  } s;
  uint8_t pub[32];
  uint8_t nonce[16];
  static const uint8_t kBase[32] = {9};
  random.fill(s.priv, 32);
  random.fill(nonce, 16);
  if (!x25519(s.priv, kBase, pub)) return pr.cancel(pair_cancel::kKeyCheck);
  MessageWriter key(Msg::PairKey);
  key.bytes(pub, 32);
  key.bytes(nonce, 16);
  if (!send(transport, key) || !pr.next(Msg::PairReveal, kPairStepMs)) return pr.out;
  Reader reveal(pr.r.payload(), pr.r.payloadSize());
  uint8_t hubPub[32];
  uint8_t hubNonce[16];
  uint8_t check[32];
  if (!reveal.bytes(hubPub, 32) || !reveal.bytes(hubNonce, 16)) return pr.cancel(pair_cancel::kMalformed);
  const bool committed = commitment(hubPub, hubNonce, check);
  const PairingSide dev{store.copyId(), name.data(), name.size(), pub, nonce};
  const PairingSide hub{hubCopy, hubName.data(), hubName.size(), hubPub, hubNonce};
  if (!committed || !sameBytes(check, promised, 32) || !x25519(s.priv, hubPub, s.shared) ||
      !derivePairing(s.shared, dev, hub, s.derived)) {
    return pr.cancel(pair_cancel::kKeyCheck);
  }
  pr.out.code = s.derived.code;
  display.showCode(s.derived.code, hubName);
  const uint32_t start = host.millis();
  for (;;) {  // step 5: the user compares the codes; the hub may cancel meanwhile
    const int choice = host.pairChoice();
    if (choice < 0) return pr.cancel(pair_cancel::kUser);
    if (choice > 0) break;
    if (host.millis() - start >= kPairUserMs) return pr.cancel(pair_cancel::kTimeout);
    const Got g = pr.r.poll(transport, 100);
    if (g == Got::Closed) {
      pr.out.outcome = PairResult::Outcome::Lost;
      return pr.out;
    }
    if (g == Got::Message && pr.r.type() == Msg::Keepalive) continue;
    if (g == Got::Message && pr.r.type() == Msg::PairCancel) {
      pr.out.outcome = PairResult::Outcome::Cancelled;
      pr.out.reason = pr.r.payloadSize() > 0 ? pr.r.payload()[0] : 0;
      pr.out.byHub = true;
      return pr.out;
    }
    if (g == Got::Message || g == Got::Bad || g == Got::NoMemory) return pr.cancel(pair_cancel::kMalformed);
  }
  MessageWriter confirm(Msg::PairConfirm);
  confirm.bytes(s.derived.deviceConfirm, 32);
  const uint32_t waited = host.millis() - start;
  if (!send(transport, confirm) || !pr.next(Msg::PairConfirm, waited < kPairUserMs ? kPairUserMs - waited : 1)) {
    return pr.out;
  }
  Reader theirs(pr.r.payload(), pr.r.payloadSize());
  uint8_t hubConfirm[32];
  if (!theirs.bytes(hubConfirm, 32) || !sameBytes(hubConfirm, s.derived.hubConfirm, 32))
    return pr.cancel(pair_cancel::kConfirmCheck);
  Pairing p;
  std::memcpy(p.id.data(), s.derived.id, 16);
  std::memcpy(p.key, s.derived.key, 32);
  p.peer = hubCopy;
  p.name = hubName;
  p.address = address;
  pr.out.pairingId = p.id;
  SyncPeers& peers = store.syncPeers();
  pr.out.outcome = peers.savePairing(p) ? PairResult::Outcome::Paired : PairResult::Outcome::StoreFailed;
  for (size_t i = peers.pairings().size(); pr.out.outcome == PairResult::Outcome::Paired && i-- > 0;) {
    const Pairing& old = peers.pairings()[i];  // an earlier pairing with this hub is replaced
    if (old.peer == hubCopy && old.id != p.id) peers.removePairing(old.id);
  }
  wipe(p.key, sizeof(p.key));
  return pr.out;
}

}  // namespace sync
}  // namespace pim
