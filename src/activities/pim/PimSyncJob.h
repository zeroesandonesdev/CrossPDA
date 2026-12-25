#pragma once

#if CROSSPDA_PIM

#include <PimEntry.h>
#include <PimSyncJobLogic.h>
#include <PimSyncSession.h>

#include <cstddef>
#include <cstdint>

// The device's sync and pairing job (hub-sync task 7.1): a worker task, pinned
// like the News refresh, that joins a saved Wi-Fi network, finds the hub
// (typed address, remembered addresses, then a UDP broadcast) and runs a
// session over TLS-PSK (wolfSSL, TLS 1.2, ECDHE-PSK-AES128-CBC-SHA256 with
// encrypt-then-MAC) or pairing over plain TCP (docs/pim-sync-protocol.md).
// It holds the store (PimService::holdForSync) from start() until finish():
// the Sync screen shows nothing else. Loop task, except where a function says otherwise.
namespace pim_sync_job {

enum class Kind : uint8_t { Sync, Pair };

enum class State : uint8_t { Idle, Running, Done };

enum class Stage : uint8_t {
  Joining,     // Wi-Fi
  Finding,     // remembered addresses and the broadcast
  Choosing,    // pairing: found() lists hubs; choose() or chooseAddress()
  Connecting,  // TCP and the TLS handshake
  Exchanging,  // the session: progress() counts
  Code,        // pairing: code() is shown; confirmCode()
};

// Why a job ended without a session or pairing result.
enum class Failure : uint8_t {
  None,
  WifiFailed,     // no saved network joined
  NotFound,       // no paired hub answered (or, pairing, none chosen in time)
  NoConnection,   // TCP connect failed or the connection broke
  Handshake,      // TLS refused: the hub doesn't hold this pairing
  NeedsUpdating,  // the hub speaks another protocol version
  NoMemory,
  Cancelled,  // before the session started
};

struct Request {
  Kind kind = Kind::Sync;
  pim::RecordId pairing{};  // Sync: this pairing only; zero: any
  char address[64] = {};    // typed "host" or "host:port"; empty: find it
};

struct FoundHub {
  pim::PString name;
  char address[24] = {};  // "a.b.c.d:port"
};
constexpr size_t kMaxFound = 4;

struct Outcome {
  Kind kind = Kind::Sync;
  Failure failure = Failure::None;
  bool sessionRan = false;  // sync: the result below is the session's
  pim::sync::SyncResult sync;
  pim::sync::PairResult pair;
  pim::PString hubName;
};

// Checks the guards, holds the store and starts the worker; Refusal::None
// when it started. A running News refresh must be stopped first.
pim::sync::Refusal start(const Request& request);
State state();
bool busy();  // any task
Stage stage();
void progress(uint32_t& sent, uint32_t& received);
// Stage Choosing: the hubs found for pairing.
size_t found(FoundHub* out, size_t max);
// Stage Choosing: pair with found hub `index`, or a typed address.
void choose(size_t index);
void chooseAddress(const char* address);
// Stage Code: the 6-digit code and the hub's name.
uint32_t code(pim::PString& hubName);
void confirmCode(bool match);
// A sync stops at the next batch boundary (Abort 7); before the session, at
// once. Pairing sends PairCancel.
void cancel();
// Sleep: breaks the connection and waits up to `waitMs`, longer while the
// store is being written; false if the worker is still running (the store
// stays held).
bool stop(unsigned long waitMs);
// After Done: what happened. finish() reloads PimService after a session,
// sets the strip's failed mark, releases the store and returns to Idle;
// every path that ends a job calls it.
const Outcome& outcome();
void finish();

}  // namespace pim_sync_job

#endif  // CROSSPDA_PIM
