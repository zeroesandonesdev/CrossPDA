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
// A foreground job holds the store (PimService::holdForSync) from start()
// until finish(), or for Wait only during each session (serviceHold): the
// loop task leaves the store alone and the Sync screen shows nothing else.
// A background job never holds it; its store steps take the store gate
// (PimStoreGate.h). Follow-up (2026-12-27): fold serviceHold into the gate.
// Loop task, except where a function says otherwise.
namespace pim_sync_job {

// Wait: Wait for computer (protocol "Waiting for the desktop"); each Go from
// the computer runs a session, then the job waits again until cancel().
// Background: automatic sync (design D14), started by serviceBackground()
// and never shown: state() and busy() see Idle, finish() leaves it alone.
enum class Kind : uint8_t { Sync, Pair, Wait, Background };

enum class State : uint8_t { Idle, Running, Done };

enum class Stage : uint8_t {
  Joining,      // Wi-Fi
  Finding,      // remembered addresses and the broadcast
  Choosing,     // pairing: found() lists hubs; choose() or chooseAddress()
  Connecting,   // TCP and the TLS handshake
  Exchanging,   // the session: progress() counts
  Code,         // pairing: code() is shown; confirmCode()
  Waiting,      // Wait: connected, waiting for Go; waitInfo()
  Unreachable,  // Wait: no connection; tries again in 30 s
  NoWifi,       // Wait: Wi-Fi not joined again; tries again in 30 s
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
  bool live = false;        // Background: wait like Wait; otherwise one sync, then Wi-Fi off
};

struct FoundHub {
  pim::PString name;
  char address[24] = {};  // "a.b.c.d:port"
};
constexpr size_t kMaxFound = 4;

struct Outcome {
  Kind kind = Kind::Sync;
  Failure failure = Failure::None;
  bool waitRefused = false;  // background: the hub refused the wait (Abort), no session
  bool sessionRan = false;   // sync: the result below is the session's (Wait: the last one)
  pim::sync::SyncResult sync;
  uint16_t syncs = 0;                                                             // Wait: sessions run
  pim::sync::WaitResult::Outcome waitEnd = pim::sync::WaitResult::Outcome::Lost;  // Wait: why waiting ended
  // Wait: false once a good wait followed a session that didn't finish, so
  // leaving then shows no failure and leaves the failed mark.
  bool lastSyncStands = true;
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
// Stages Waiting and Unreachable: the computer's name and the sessions run
// so far; progress() keeps the last session's counts.
uint16_t waitInfo(pim::PString& hubName);
// Wait: grants and releases the store for each session (the worker asks);
// the Sync screen calls it while the job runs. No grant while `mayGrant` is
// false (a popup is open whose buttons may write the store).
void serviceHold(bool mayGrant);
// Stage Code: the 6-digit code and the hub's name.
uint32_t code(pim::PString& hubName);
void confirmCode(bool match);
// A sync stops at the next batch boundary (Abort 7); before the session, at
// once. Pairing sends PairCancel. Waiting sends Abort 7 and ends.
void cancel();
// Sleep, a takeover, a screen that takes the radio: breaks the connection
// and waits up to `waitMs`, longer while a foreground store step runs; a
// waiting connection first gets a moment to send Abort 7. Call it holding
// the gate (a loop pass): a background worker is then between store steps.
// No new store step starts after it. False if the worker is still running.
bool stop(unsigned long waitMs);
// After Done: what happened. finish() sets the strip's failed mark,
// releases the store and returns to Idle (the next loop pass reloads what
// the session changed); every path that ends a foreground job calls it.
const Outcome& outcome();
void finish();

// Background sync (hub-desktop-redesign design D14, D15). Each loop pass,
// holding the store gate: collects an ended background job, then starts,
// asks for Hello, or stops one, from the Automatic sync setting, USB power
// (debounced, UsbPower) and the pause policy, which is all here: a book, USB
// Drive, the web server and Wi-Fi screens (radioTaken), the Sync screen or
// a closed store stop it at once; a News or weather refresh or the lock
// screen after kPauseGraceMs. Edits are allowed meanwhile: each store step
// waits for the loop's pass to end.
void serviceBackground();
// The ended background job's result is taken (also by start()).
void collectBackground();
// A screen takes the radio or the card (USB Drive, the web server, a Wi-Fi
// screen): `true` stops a background job before returning (up to 3 s) and
// keeps it stopped until the matching `false`.
void radioTaken(bool taken);
// The sleep timer waits: a live background job, plugged in.
bool keepsAwake();
// The Sync screen shows: the background job stops for it.
void setSyncScreenOpen(bool open);
// After a wake from sleep: the battery mode syncs once.
void noteWake();
// A background step is writing a big batch (kBigStepBytes): about a second.
// Any task.
bool bigStepRunning();

}  // namespace pim_sync_job

#endif  // CROSSPDA_PIM
