// The shared waiting cycle (hub-desktop-redesign task 11.2, lib/PimSync
// runWaitCycle) against scripted connections, holds and sessions. The
// firmware's Wait for computer, its live background sync and the end-to-end
// test device all run it.
#include <gtest/gtest.h>

#include <deque>
#include <string>
#include <vector>

#include "PimSyncWaitCycle.h"

using namespace pim;
using namespace pim::sync;

namespace {

std::vector<uint8_t> frame(Msg type, const std::vector<uint8_t>& payload = {}) {
  std::vector<uint8_t> m(5 + payload.size());
  const uint32_t n = static_cast<uint32_t>(m.size());
  for (int k = 0; k < 4; ++k) m[k] = static_cast<uint8_t>(n >> (8 * k));
  m[4] = static_cast<uint8_t>(type);
  std::copy(payload.begin(), payload.end(), m.begin() + 5);
  return m;
}

std::vector<uint8_t> abortFrame(AbortCode code) { return frame(Msg::Abort, {static_cast<uint8_t>(code), 0, 0}); }

// What one connection does: the hub's frames (delivered at once), or a close.
struct Conn {
  ConnectResult result = ConnectResult::Connected;
  std::vector<uint8_t> hub;  // the hub's bytes after the device's Wait
  bool closes = false;       // closed after the bytes: the wait is lost
};

struct FakeCycle final : WaitCycleHost, SyncHost, SyncTransport {
  std::deque<Conn> conns;
  std::deque<HoldResult> holds;
  std::deque<SyncResult> results;
  std::deque<bool> pauses;  // pauseBeforeRetry answers; true when empty
  int startAt = -1;         // the connection (from 0) where the device starts by itself
  std::string log;          // what happened, in order
  uint32_t now = 0;
  int connected = -1;  // the connection in use
  bool open = false;
  Conn current;

  // WaitCycleHost
  SyncHost& syncHost() override { return *this; }
  ConnectResult reach() override {
    if (conns.empty()) {
      log += "leave ";
      return ConnectResult::Left;
    }
    current = conns.front();
    conns.pop_front();
    if (current.result != ConnectResult::Connected) {
      log += "connect-failed ";
      return current.result;
    }
    ++connected;
    open = true;
    log += "connect ";
    return ConnectResult::Connected;
  }
  SyncTransport& transport() override { return *this; }
  void disconnect() override {
    EXPECT_TRUE(open);
    open = false;
    log += "close ";
  }
  bool pauseBeforeRetry(RetryReason why) override {
    log += why == RetryReason::Unreachable ? "pause-unreachable "
           : why == RetryReason::NoWifi    ? "pause-wifi "
                                           : "pause-busy ";
    if (pauses.empty()) return true;
    const bool go = pauses.front();
    pauses.pop_front();
    return go;
  }
  bool leaving() override { return false; }
  void waitBegins() override { log += "wait "; }
  HoldResult acquire() override {
    if (holds.empty()) return HoldResult::Granted;
    const HoldResult h = holds.front();
    holds.pop_front();
    return h;
  }
  SyncResult session() override {
    log += "session ";
    SyncResult r;
    r.outcome = SyncResult::Outcome::Done;
    if (!results.empty()) {
      r = results.front();
      results.pop_front();
    }
    return r;
  }
  void sessionEnded(const SyncResult&) override { log += "release "; }

  // SyncHost
  uint32_t millis() override { return now; }
  int64_t trustedMs() override { return 0; }
  void setTrustedMs(int64_t) override {}
  bool startWanted() override { return connected == startAt; }

  // SyncTransport: the device's frames go to the log by type.
  bool write(const uint8_t* data, size_t len) override {
    const Msg type = static_cast<Msg>(data[4]);
    if (type == Msg::Abort) log += "abort" + std::to_string(len > 5 ? data[5] : 0) + " ";
    return open;
  }
  int read(uint8_t* data, size_t len, uint32_t waitMs) override {
    if (!current.hub.empty()) {
      const size_t n = std::min(len, current.hub.size());
      std::copy(current.hub.begin(), current.hub.begin() + n, data);
      current.hub.erase(current.hub.begin(), current.hub.begin() + n);
      return static_cast<int>(n);
    }
    if (current.closes) return -1;
    now += waitMs;
    return 0;
  }
};

Conn conn(ConnectResult r) {
  Conn c;
  c.result = r;
  return c;
}
Conn go() { return Conn{ConnectResult::Connected, frame(Msg::Go), false}; }
SyncResult outcome(SyncResult::Outcome o, AbortCode code = AbortCode::None) {
  SyncResult r;
  r.outcome = o;
  r.code = code;
  return r;
}

}  // namespace

TEST(WaitCycle, EachGoRunsASessionThenANewConnectionWaits) {
  FakeCycle c;
  c.conns = {go(), go()};
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(c.log, "connect wait session release close connect wait session release close leave ");
  EXPECT_EQ(r.end, WaitCycleResult::End::Left);
  EXPECT_EQ(r.waitEnd, WaitResult::Outcome::Left);
  EXPECT_EQ(r.syncs, 2);
  EXPECT_TRUE(r.sessionRan);
  EXPECT_TRUE(r.lastSyncStands);
}

TEST(WaitCycle, UnreachableAndNoWifiPauseBeforeTheNextTry) {
  FakeCycle c;
  c.conns = {conn(ConnectResult::Unreachable), conn(ConnectResult::NoWifi), go()};
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(c.log,
            "connect-failed pause-unreachable connect-failed pause-wifi connect wait session release close leave ");
  EXPECT_EQ(r.syncs, 1);
}

TEST(WaitCycle, APauseThatEndsLeaves) {
  FakeCycle c;
  c.conns = {conn(ConnectResult::Unreachable), go()};
  c.pauses = {false};
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(c.log, "connect-failed pause-unreachable ");
  EXPECT_EQ(r.end, WaitCycleResult::End::Left);
  EXPECT_FALSE(r.sessionRan);
}

TEST(WaitCycle, ABusyStoreAnswersGoWithAbort6AndWaitsAgainLater) {
  FakeCycle c;
  c.conns = {go(), go()};
  c.holds = {HoldResult::Busy};
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(c.log, "connect wait abort6 close pause-busy connect wait session release close leave ");
  EXPECT_EQ(r.syncs, 1);
}

TEST(WaitCycle, LeavingWhileTheHoldIsAskedForSendsAbort7) {
  FakeCycle c;
  c.conns = {go(), go()};
  c.holds = {HoldResult::Left};
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(c.log, "connect wait abort7 close ");
  EXPECT_EQ(r.end, WaitCycleResult::End::Left);
  EXPECT_EQ(r.waitEnd, WaitResult::Outcome::Left);
  EXPECT_EQ(r.syncs, 0);
}

TEST(WaitCycle, TheDeviceStartsByItselfWithoutAGo) {
  FakeCycle c;
  c.conns = {Conn{}, go()};  // no Go on the first connection
  c.startAt = 0;
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(c.log, "connect wait session release close connect wait session release close leave ");
  EXPECT_EQ(r.syncs, 2);
}

TEST(WaitCycle, ALostWaitTriesAgainAfterThePause) {
  FakeCycle c;
  c.conns = {Conn{ConnectResult::Connected, {}, true}, go()};
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(c.log, "connect wait close pause-unreachable connect wait session release close leave ");
  EXPECT_EQ(r.syncs, 1);
}

TEST(WaitCycle, AnOldHubEndsTheCycle) {
  FakeCycle c;
  c.conns = {Conn{ConnectResult::Connected, abortFrame(AbortCode::ProtocolError)}, go()};
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(r.end, WaitCycleResult::End::OldHub);
  EXPECT_EQ(c.log, "connect wait close ");
}

TEST(WaitCycle, AHubRefusalEndsTheCycleAsTheResult) {
  FakeCycle c;
  c.conns = {Conn{ConnectResult::Connected, frame(Msg::Keepalive)}, go()};
  const std::vector<uint8_t> refusal = abortFrame(AbortCode::NotPaired);
  c.conns.front().hub.insert(c.conns.front().hub.end(), refusal.begin(), refusal.end());
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(r.end, WaitCycleResult::End::Refused);
  EXPECT_EQ(r.sync.outcome, SyncResult::Outcome::HubRefused);
  EXPECT_EQ(r.sync.code, AbortCode::NotPaired);
  EXPECT_TRUE(r.lastSyncStands);
}

TEST(WaitCycle, ASessionRefusedForGoodEndsTheCycle) {
  FakeCycle c;
  c.conns = {go(), go()};
  c.results = {outcome(SyncResult::Outcome::HubRefused, AbortCode::NotPaired)};
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(r.end, WaitCycleResult::End::Session);
  EXPECT_EQ(r.syncs, 1);
  EXPECT_EQ(c.log, "connect wait session release close ");
}

TEST(WaitCycle, ABusyHubOrALostSessionWaitsAgain) {
  FakeCycle c;
  c.conns = {go(), go(), go()};
  c.results = {outcome(SyncResult::Outcome::HubRefused, AbortCode::Busy), outcome(SyncResult::Outcome::Lost)};
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(r.syncs, 3);
  EXPECT_EQ(r.sync.outcome, SyncResult::Outcome::Done);
}

TEST(WaitCycle, AFailedConnectEndsTheCycle) {
  FakeCycle c;
  c.conns = {conn(ConnectResult::Failed), go()};
  const WaitCycleResult r = runWaitCycle(c);
  EXPECT_EQ(r.end, WaitCycleResult::End::Failed);
  EXPECT_EQ(c.log, "connect-failed ");
}

TEST(WaitCycle, ALostSessionStopsStandingOnceTheNextWaitBegins) {
  FakeCycle c;
  c.conns = {go(), Conn{ConnectResult::Connected, abortFrame(AbortCode::Cancelled)}};
  c.results = {outcome(SyncResult::Outcome::Lost)};
  c.pauses = {true};
  WaitCycleResult r = runWaitCycle(c);
  // The lost session, then a wait the hub refused: the refusal is the result.
  EXPECT_EQ(r.end, WaitCycleResult::End::Refused);
  EXPECT_TRUE(r.lastSyncStands);

  FakeCycle d;
  d.conns = {go(), Conn{ConnectResult::Connected, {}, true}};
  d.results = {outcome(SyncResult::Outcome::Lost)};
  d.pauses = {true, false};
  r = runWaitCycle(d);
  EXPECT_EQ(r.end, WaitCycleResult::End::Left);
  EXPECT_EQ(r.sync.outcome, SyncResult::Outcome::Lost);
  EXPECT_FALSE(r.lastSyncStands);
}
