#include "PimSyncWaitCycle.h"

#include "PimSyncJobLogic.h"

namespace pim::sync {

WaitCycleResult runWaitCycle(WaitCycleHost& host) {
  using End = WaitCycleResult::End;
  using WaitOutcome = WaitResult::Outcome;
  WaitCycleResult out;
  bool retry = false;
  RetryReason why = RetryReason::Unreachable;
  auto later = [&](RetryReason reason) {
    retry = true;
    why = reason;
  };
  for (;;) {
    if (retry && !host.pauseBeforeRetry(why)) break;
    retry = false;
    if (host.leaving()) break;
    switch (host.reach()) {
      case ConnectResult::Connected:
        break;
      case ConnectResult::Unreachable:
        later(RetryReason::Unreachable);
        continue;
      case ConnectResult::NoWifi:
        later(RetryReason::NoWifi);
        continue;
      case ConnectResult::Left:
        out.waitEnd = WaitOutcome::Left;
        return out;
      case ConnectResult::Failed:
        out.end = End::Failed;
        return out;
    }
    // A session that ended badly stays the result only if nothing good came after it.
    if (out.sync.outcome != SyncResult::Outcome::Done) out.lastSyncStands = false;
    host.waitBegins();
    const WaitResult waited = runDeviceWait(host.transport(), host.syncHost());
    host.waitEnds(waited);
    out.waitEnd = waited.outcome;
    if (waited.outcome == WaitOutcome::Go || waited.outcome == WaitOutcome::Started) {
      const HoldResult hold = host.acquire();
      if (hold != HoldResult::Granted) {
        const bool left = hold == HoldResult::Left;
        sendAbort(host.transport(), left ? AbortCode::Cancelled : AbortCode::CantStore);
        host.disconnect();
        if (left) break;
        later(RetryReason::StoreBusy);  // the computer is fine: the waiting text stays
        continue;
      }
      out.sync = host.session();
      out.sessionRan = true;
      out.lastSyncStands = true;
      ++out.syncs;
      host.sessionEnded(out.sync);
      host.disconnect();
      const AfterWait next = afterWaitSession(out.sync);
      if (next == AfterWait::End) {
        out.end = End::Session;
        return out;
      }
      if (next == AfterWait::RetryLater) later(RetryReason::Unreachable);
      continue;
    }
    host.disconnect();
    const AfterWait next = afterWait(waited);
    if (next != AfterWait::End) {
      if (next == AfterWait::RetryLater) later(RetryReason::Unreachable);
      continue;
    }
    if (waited.outcome == WaitOutcome::OldHub) {
      out.end = End::OldHub;
      return out;
    }
    if (waited.outcome == WaitOutcome::HubRefused || waited.outcome == WaitOutcome::DeviceRefused) {
      out.sync = SyncResult();
      out.sync.outcome = waited.outcome == WaitOutcome::HubRefused ? SyncResult::Outcome::HubRefused
                                                                   : SyncResult::Outcome::DeviceRefused;
      out.sync.code = waited.code;
      out.lastSyncStands = true;
      out.end = End::Refused;
      return out;
    }
    break;  // Left
  }
  out.end = End::Left;
  out.waitEnd = WaitOutcome::Left;
  return out;
}

}  // namespace pim::sync
