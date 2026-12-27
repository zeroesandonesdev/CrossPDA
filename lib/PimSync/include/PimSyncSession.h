#pragma once

// The device side of a sync session and of pairing (docs/pim-sync-protocol.md
// "Session", "Pairing"). No Arduino calls: the SyncJob supplies the TLS or
// TCP connection and the clocks; host tests supply in-memory pipes.
#include <cstddef>
#include <cstdint>

#include "PimStore.h"
#include "PimSyncWire.h"

namespace pim {
namespace sync {

class SyncTransport {
 public:
  virtual ~SyncTransport() = default;
  // Sends every byte; false once the connection is broken.
  virtual bool write(const uint8_t* data, size_t len) = 0;
  // Up to `len` bytes, waiting at most `waitMs`: the count read, 0 if none
  // came in time, -1 once the connection is closed or broken.
  virtual int read(uint8_t* data, size_t len, uint32_t waitMs) = 0;
};

class SyncHost {
 public:
  virtual ~SyncHost() = default;
  virtual uint32_t millis() = 0;  // monotonic, for timeouts
  // Milliseconds since 1970 UTC as trusted by the device, or 0 if unknown.
  virtual int64_t trustedMs() = 0;
  virtual void setTrustedMs(int64_t ms) = 0;
  // Polled at batch boundaries ("Timing, keepalive and cancel").
  virtual bool cancelRequested() { return false; }
  // Records sent and received so far, for the progress line.
  virtual void progress(uint32_t sent, uint32_t received) {
    (void)sent;
    (void)received;
  }
  // Pairing step 5: 1 the user confirmed the code, -1 cancelled, 0 not yet.
  virtual int pairChoice() { return 0; }
  // True before each step that reads or writes the store, false after it; no
  // step spans a network send or receive. A background sync locks the store
  // here. Returning false from `begin` refuses the step: nothing is locked,
  // the session touches the store no more and ends Cancelled.
  virtual bool storeStep(bool begin) {
    (void)begin;
    return true;
  }
  // After a step that wrote records (a received batch, the dropped records),
  // so the loop task's caches follow during the session.
  virtual void storeChanged() {}
  // Around a store step on kBigStepBytes or more (applying a received batch,
  // reading an entry to send), which may take about a second: a short note
  // on the screen.
  virtual void bigStep(bool on) { (void)on; }
  // Polled with cancelRequested() while waiting (runDeviceWait): true when
  // the device has its own changes to send, so it starts without a Go.
  virtual bool startWanted() { return false; }
};

// Not the 64 KB batch size: a full 64 KB batch step is an ordinary pause
// (about 50-170 ms on the card, design D15), so the note only marks the rare
// entries that pause the screen for most of a second.
constexpr size_t kBigStepBytes = 256 * 1024;

// One store step for SyncHost::storeStep while in scope; check ok() first.
class StoreStep {
 public:
  explicit StoreStep(SyncHost& h) : host(h), held(h.storeStep(true)) {}
  ~StoreStep() { release(); }
  bool ok() const { return held; }
  // Ends the step early (before the scope ends).
  void release() {
    if (held) host.storeStep(false);
    held = false;
  }
  StoreStep(const StoreStep&) = delete;
  StoreStep& operator=(const StoreStep&) = delete;

 private:
  SyncHost& host;
  bool held;
};

// Reads one framed message at a time into a reusable PSRAM buffer.
class FrameReader {
 public:
  enum class Got : uint8_t { Message, Waiting, Closed, Bad, NoMemory };
  FrameReader() = default;
  ~FrameReader();
  FrameReader(const FrameReader&) = delete;
  FrameReader& operator=(const FrameReader&) = delete;
  // One read of at most `waitMs`; Message once a whole message is in.
  Got poll(SyncTransport& transport, uint32_t waitMs);
  Msg type() const { return static_cast<Msg>(buf[4]); }
  const uint8_t* payload() const { return buf + 5; }
  size_t payloadSize() const { return want - 5; }

 private:
  uint8_t* buf = nullptr;
  size_t cap = 0;
  uint8_t head[4] = {};

 public:
  uint32_t maxSize = kMaxMessage;  // pairing lowers it

 private:
  size_t want = 0;  // the whole message, once the length field is in
  size_t fill = 0;
  bool done = false;

 public:
  uint32_t bytesIn = 0;  // every byte read, for idle timeouts
};

// Settings areas this firmware syncs (design D13).
extern const uint8_t kSyncAreas[2];

struct SyncResult {
  enum class Outcome : uint8_t {
    Done,
    HubRefused,     // the hub sent Abort `code`
    DeviceRefused,  // this device sent Abort `code`
    Cancelled,      // Abort 7 sent at a batch boundary
    Lost,           // closed, broken or timed out
  };
  Outcome outcome = Outcome::Lost;
  AbortCode code = AbortCode::None;
  uint32_t sent = 0;      // records the hub acked
  uint32_t received = 0;  // records written here
  uint32_t conflicts = 0;
  uint32_t restored = 0;
  bool clockSet = false;         // the trusted time came from the hub's Hello
  int64_t clockShiftMs = 0;      // hub time minus the old trusted time (0 if unknown)
  bool settingsChanged = false;  // reload PimService's settings and cursors
  bool pinChanged = false;
};

// Runs one session over a connected, authenticated transport. `pairing` is
// the sync file's entry for this hub; `address` is stored with it at Done.
// The caller holds edits, compaction and backups, and closes the connection.
// `fromWaiting`: the connection waited first, so a Go that crosses this
// device's Hello is skipped.
SyncResult runDeviceSession(PimStore& store, const Pairing& pairing, const PString& address, SyncTransport& transport,
                            SyncHost& host, bool fromWaiting = false);

struct WaitResult {
  enum class Outcome : uint8_t {
    Go,             // the hub said Go: run the session on this connection
    Started,        // host.startWanted(): run the session on this connection, no Go
    Left,           // Abort 7 sent: the user left, or the device sleeps
    Lost,           // closed, broken or 30 s of silence
    OldHub,         // Abort 8 before anything else: the hub doesn't know Wait
    HubRefused,     // another Abort from the hub
    DeviceRefused,  // this device sent Abort `code` (a bad or unexpected message)
  };
  Outcome outcome = Outcome::Lost;
  AbortCode code = AbortCode::None;
};

// Protocol "Waiting for the desktop": sends Wait over a connected,
// authenticated transport, then Keepalive every 10 s until the hub says Go.
// host.cancelRequested() and host.startWanted() are polled about every 200 ms.
WaitResult runDeviceWait(SyncTransport& transport, SyncHost& host);

// Sends Abort `code` with no reason; the connection is not closed.
void sendAbort(SyncTransport& transport, AbortCode code);

// PairCancel reasons (protocol "Message types", 0x25).
namespace pair_cancel {
constexpr uint8_t kUser = 1;
constexpr uint8_t kCodesDiffer = 2;
constexpr uint8_t kKeyCheck = 3;
constexpr uint8_t kConfirmCheck = 4;
constexpr uint8_t kTimeout = 5;
constexpr uint8_t kMalformed = 6;
}  // namespace pair_cancel

struct PairResult {
  enum class Outcome : uint8_t {
    Paired,
    Cancelled,       // PairCancel `reason` sent or received
    VersionDiffers,  // the hub speaks another protocol version
    Lost,
    StoreFailed,
  };
  Outcome outcome = Outcome::Lost;
  uint8_t reason = 0;  // pair_cancel::
  bool byHub = false;  // the hub sent the PairCancel
  uint32_t code = 0;   // shown at step 5
  RecordId pairingId{};
};

// The device's side of pairing over plain TCP. `name` is this device's name
// (1-64 bytes). The code is offered through host.pairChoice() polling;
// `showCode` is called once with it before polling starts.
class PairingDisplay {
 public:
  virtual ~PairingDisplay() = default;
  virtual void showCode(uint32_t code, const PString& hubName) = 0;
};
PairResult runDevicePairing(PimStore& store, RandomSource& random, const PString& name, const PString& address,
                            SyncTransport& transport, SyncHost& host, PairingDisplay& display);

}  // namespace sync
}  // namespace pim
