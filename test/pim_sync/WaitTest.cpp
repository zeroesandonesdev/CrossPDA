// Wait for computer (hub-desktop-redesign task 10.1, protocol "Waiting for the
// desktop"): the device's waiting loop against a scripted hub on a fake clock,
// and what the job does next.
#include <gtest/gtest.h>

#include <vector>

#include "PimSyncJobLogic.h"
#include "PimSyncSession.h"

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

// The hub's frames, each delivered once the clock reaches its time; reads
// that find nothing move the clock on by their wait.
struct ScriptedHub final : SyncTransport, SyncHost {
  struct At {
    uint32_t ms;
    std::vector<uint8_t> bytes;
  };
  struct Sent {
    uint32_t ms;
    Msg type;
    uint8_t first;  // the first payload byte, if any
  };
  std::vector<At> script;
  uint32_t closeAt = UINT32_MAX;
  uint32_t cancelAt = UINT32_MAX;
  uint32_t now = 0;
  std::vector<Sent> sent;

  bool write(const uint8_t* data, size_t len) override {
    if (now >= closeAt) return false;
    sent.push_back({now, static_cast<Msg>(data[4]), len > 5 ? data[5] : uint8_t{0}});
    return true;
  }
  int read(uint8_t* data, size_t len, uint32_t waitMs) override {
    if (now >= closeAt) return -1;
    if (!script.empty() && script.front().ms <= now) {
      std::vector<uint8_t>& b = script.front().bytes;
      const size_t n = std::min(len, b.size());
      std::copy(b.begin(), b.begin() + n, data);
      b.erase(b.begin(), b.begin() + n);
      if (b.empty()) script.erase(script.begin());
      return static_cast<int>(n);
    }
    now += waitMs;
    return 0;
  }
  uint32_t millis() override { return now; }
  int64_t trustedMs() override { return 0; }
  void setTrustedMs(int64_t) override {}
  bool cancelRequested() override { return now >= cancelAt; }

  std::vector<uint32_t> keepalives() const {
    std::vector<uint32_t> out;
    for (const Sent& s : sent) {
      if (s.type == Msg::Keepalive) out.push_back(s.ms);
    }
    return out;
  }
};

TEST(SyncWait, KeepalivesEveryTenSecondsUntilGo) {
  ScriptedHub hub;
  hub.script = {{9000, frame(Msg::Keepalive)},
                {19000, frame(Msg::Keepalive)},
                {29000, frame(Msg::Keepalive)},
                {35000, frame(Msg::Go)}};
  const WaitResult r = runDeviceWait(hub, hub);
  EXPECT_EQ(r.outcome, WaitResult::Outcome::Go);
  ASSERT_FALSE(hub.sent.empty());
  EXPECT_EQ(hub.sent[0].type, Msg::Wait);
  EXPECT_EQ(hub.sent[0].ms, 0u);
  const std::vector<uint32_t> k = hub.keepalives();
  ASSERT_EQ(k.size(), 3u);
  for (size_t i = 0; i < k.size(); ++i) {
    EXPECT_GE(k[i], 10000u * (i + 1));
    EXPECT_LT(k[i], 10000u * (i + 1) + 400);
  }
}

TEST(SyncWait, OwnKeepalivesDoNotCountAsHearingTheHub) {
  ScriptedHub hub;  // the hub says nothing
  const WaitResult r = runDeviceWait(hub, hub);
  EXPECT_EQ(r.outcome, WaitResult::Outcome::Lost);
  EXPECT_GE(hub.now, 30000u);
  EXPECT_LT(hub.now, 30400u);
  EXPECT_EQ(hub.keepalives().size(), 2u);  // at 10 s and 20 s
}

TEST(SyncWait, LeavingSendsAbortSeven) {
  ScriptedHub hub;
  hub.script = {{4000, frame(Msg::Keepalive)}};
  hub.cancelAt = 5000;
  const WaitResult r = runDeviceWait(hub, hub);
  EXPECT_EQ(r.outcome, WaitResult::Outcome::Left);
  ASSERT_FALSE(hub.sent.empty());
  EXPECT_EQ(hub.sent.back().type, Msg::Abort);
  EXPECT_EQ(hub.sent.back().first, static_cast<uint8_t>(AbortCode::Cancelled));
  EXPECT_LT(hub.now, 5400u);
}

TEST(SyncWait, AbortEightFirstMeansAnOldHub) {
  ScriptedHub hub;
  hub.script = {{50, abortFrame(AbortCode::ProtocolError)}};
  EXPECT_EQ(runDeviceWait(hub, hub).outcome, WaitResult::Outcome::OldHub);

  ScriptedHub later;  // after a Keepalive it is a plain failure
  later.script = {{50, frame(Msg::Keepalive)}, {100, abortFrame(AbortCode::ProtocolError)}};
  const WaitResult r = runDeviceWait(later, later);
  EXPECT_EQ(r.outcome, WaitResult::Outcome::HubRefused);
  EXPECT_EQ(r.code, AbortCode::ProtocolError);

  ScriptedHub busy;
  busy.script = {{50, abortFrame(AbortCode::Busy)}};
  EXPECT_EQ(runDeviceWait(busy, busy).outcome, WaitResult::Outcome::HubRefused);
}

TEST(SyncWait, AnUnexpectedMessageIsRefused) {
  ScriptedHub hub;
  hub.script = {{50, frame(Msg::Ack, {1, 0, 0, 0})}};
  const WaitResult r = runDeviceWait(hub, hub);
  EXPECT_EQ(r.outcome, WaitResult::Outcome::DeviceRefused);
  EXPECT_EQ(hub.sent.back().type, Msg::Abort);
  EXPECT_EQ(hub.sent.back().first, static_cast<uint8_t>(AbortCode::ProtocolError));
}

TEST(SyncWait, ACloseIsLostAndAGoWithExtraBytesIsAGo) {
  ScriptedHub hub;
  hub.closeAt = 3000;
  EXPECT_EQ(runDeviceWait(hub, hub).outcome, WaitResult::Outcome::Lost);

  ScriptedHub later;  // bytes a later version adds are ignored
  later.script = {{50, frame(Msg::Go, {1})}};
  EXPECT_EQ(runDeviceWait(later, later).outcome, WaitResult::Outcome::Go);
}

TEST(SyncWait, WhatTheJobDoesNext) {
  WaitResult w;
  w.outcome = WaitResult::Outcome::Lost;
  EXPECT_EQ(afterWait(w), AfterWait::RetryLater);
  for (auto o : {WaitResult::Outcome::Left, WaitResult::Outcome::OldHub, WaitResult::Outcome::HubRefused,
                 WaitResult::Outcome::DeviceRefused}) {
    w.outcome = o;
    EXPECT_EQ(afterWait(w), AfterWait::End);
  }
  EXPECT_EQ(kWaitRetryMs, 30000u);

  SyncResult s;
  s.outcome = SyncResult::Outcome::Done;
  EXPECT_EQ(afterWaitSession(s), AfterWait::WaitAgain);
  s.outcome = SyncResult::Outcome::Lost;
  EXPECT_EQ(afterWaitSession(s), AfterWait::WaitAgain);
  s.outcome = SyncResult::Outcome::HubRefused;
  s.code = AbortCode::Busy;
  EXPECT_EQ(afterWaitSession(s), AfterWait::WaitAgain);
  s.code = AbortCode::NotPaired;
  EXPECT_EQ(afterWaitSession(s), AfterWait::End);
  s.outcome = SyncResult::Outcome::Cancelled;
  s.code = AbortCode::Cancelled;
  EXPECT_EQ(afterWaitSession(s), AfterWait::End);
}

}  // namespace
