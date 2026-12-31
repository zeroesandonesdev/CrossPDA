// The emulator builds this on Winsock when its build sets CROSSPDA_EMULATOR_SYNC.
#if CROSSPDA_PIM && (!CROSSPOINT_EMULATOR || CROSSPDA_EMULATOR_SYNC)

#include "PimSyncJob.h"

#include <Arduino.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <Logging.h>
#include <PimDevice.h>
#include <PimMemory.h>
#include <PimPairing.h>
#include <PimStoreGate.h>
#include <PimSyncCrypto.h>
#include <PimSyncWaitCycle.h>
#include <TrustedTime.h>
#include <WiFi.h>
#include <errno.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
// After WiFi.h: wolfSSL's settings come from the build flags.
#include <wolfssl/ssl.h>
#include <wolfssl/wolfcrypt/settings.h>
// For options.encThenMac, as SecureClient reads ssl->buffers.
#include <wolfssl/internal.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>

#include "PimService.h"
#include "PimStripDraw.h"
#include "PimWeatherFetch.h"
#include "WifiCredentialStore.h"
#include "activities/ActivityManager.h"
#include "network/RadioOwner.h"
#include "network/SavedWifiJoin.h"
#if !CROSSPOINT_EMULATOR
#include "network/WifiPowerSaveGuard.h"
#endif
#if CROSSPDA_NEWS
#include "activities/news/NewsFetch.h"
#endif

#if !defined(HAVE_ENCRYPT_THEN_MAC) || defined(NO_PSK) || !defined(HAVE_AES_CBC) || defined(NO_WOLFSSL_CLIENT)
#error "device sync needs wolfSSL with PSK, AES-CBC, encrypt-then-MAC and the client (platformio.ini [crosspda])"
#endif

using pim::sync::Refusal;
using pim_sync_job::Failure;
using pim_sync_job::Kind;
using pim_sync_job::Stage;
using pim_sync_job::State;

namespace {

constexpr uint32_t kRememberedConnectMs = 3000;  // protocol "Discovery" step 1
constexpr uint32_t kConnectMs = 5000;            // protocol "Session security"
constexpr uint32_t kHandshakeMs = 15000;
constexpr uint32_t kWriteMs = 10000;
constexpr uint32_t kSliceMs = 200;       // waits are cut into slices to see a stop
constexpr uint32_t kChooseMs = 120000;   // pairing: the user picks a hub
constexpr uint32_t kDiscoveryMs = 3000;  // replies are collected for 3 s
constexpr uint32_t kDiscoveryResendMs = 1000;
constexpr uint32_t kHeapLogEveryMs = 5000;

std::atomic<bool> running{false};
std::atomic<bool> cancelFlag{false};
std::atomic<bool> hardStop{false};  // sleep: every wait fails
// A foreground (ungated) store step runs: stop() waits for it past its time,
// so a sleep never cuts a write. Background steps need none: stop() runs
// holding the gate, so no background step is running then.
std::atomic<bool> foregroundStepNow{false};
std::atomic<uint8_t> endState{static_cast<uint8_t>(State::Idle)};
std::atomic<uint8_t> stageNow{static_cast<uint8_t>(Stage::Joining)};
std::atomic<uint32_t> sentNow{0};
std::atomic<uint32_t> receivedNow{0};
std::atomic<int8_t> pairAnswer{0};  // 1 match, -1 cancel
std::atomic<int8_t> choice{-1};     // Choosing: a found hub, or kChoseAddress
constexpr int8_t kChoseAddress = 100;
std::atomic<uint32_t> codeNow{0};
// The longest store step of this job, wall-clock (preemption included), for the log. Worker only.
uint32_t longestStoreStepMs = 0;
std::atomic<bool> waitingNow{false};  // Wait: in runDeviceWait, where a stop lets Abort 7 out first
std::atomic<uint16_t> waitSyncsNow{0};
std::atomic<bool> waitNameSet{false};     // waitHubName is written once, then this is set
constexpr unsigned long kLeaveMs = 1000;  // a waiting connection's time to send Abort 7 before a sleep
// Wait for computer's per-session store hold (acquireHold, serviceHold).
std::atomic<bool> holdWanted{false};     // worker: a session is about to start
std::atomic<bool> holdGranted{false};    // loop task: PimService is held for it
std::atomic<bool> releaseWanted{false};  // worker: the session ended
constexpr uint32_t kHoldWaitMs = 5000;   // well inside the hub's 30 s for Hello after Go
// Background sync (design D14, D15).
std::atomic<bool> backgroundNow{false};  // the running (or last, until collected) job is a background one
std::atomic<bool> startAsked{false};     // live: send Hello without a Go (SyncHost::startWanted)
std::atomic<bool> bigStepNow{false};     // a big received batch is being written
std::atomic<bool> syncScreenOpen{false};
uint32_t jobGeneration = 0;                  // the store gate's generation at start()
constexpr unsigned long kTakeoverMs = 3000;  // a manual job stops a background one first

// Set on the loop task before the worker starts, or by the worker before it
// publishes the stage that lets the loop read them.
pim_sync_job::Request request;
bool wasJoined = false;
pim_sync_job::FoundHub foundHubs[pim_sync_job::kMaxFound];
std::atomic<uint8_t> foundCount{0};
char typedAddress[64] = {};               // chooseAddress(), before `choice` is stored
pim::PString codeHubName;                 // before Stage::Code is stored
pim::PString waitHubName;                 // Wait: before waitNameSet
pim::PVector<pim::Pairing> waitPairings;  // Wait: copied by start(), then by the worker under a granted hold

pim_sync_job::Outcome& result() {
  static pim_sync_job::Outcome last;
  return last;
}

void setStage(const Stage s) { stageNow.store(static_cast<uint8_t>(s)); }
bool stopped() { return hardStop.load(); }
bool cancelledOrStopped() { return cancelFlag.load() || hardStop.load(); }

// ---- Sockets (lwIP), with waits cut into slices so a stop is seen ----

// 1 ready, 0 timed out or stopped, -1 a socket error.
int waitFd(const int fd, const bool forWrite, uint32_t waitMs) {
  for (;;) {
    if (stopped()) return 0;
    const uint32_t slice = waitMs < kSliceMs ? waitMs : kSliceMs;
    fd_set set;
    FD_ZERO(&set);
    FD_SET(fd, &set);
    timeval tv{static_cast<time_t>(slice / 1000), static_cast<suseconds_t>((slice % 1000) * 1000)};
    const int r = select(fd + 1, forWrite ? nullptr : &set, forWrite ? &set : nullptr, nullptr, &tv);
    if (r > 0) return 1;
    if (r < 0 && errno != EINTR) return -1;
    if (waitMs <= slice) return 0;
    waitMs -= slice;
  }
}

class Socket {
 public:
  Socket() = default;
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;
  ~Socket() { close(); }

  void close() {
    if (fd >= 0) lwip_close(fd);
    fd = -1;
  }

  bool connect(const sockaddr_in& to, const uint32_t timeoutMs) {
    close();
    fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return false;
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    const int r = ::connect(fd, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
    if (r < 0 && errno != EINPROGRESS) {
      close();
      return false;
    }
    if (r < 0) {
      int err = 0;
      socklen_t len = sizeof(err);
      if (waitFd(fd, true, timeoutMs) <= 0 || getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) != 0 || err != 0) {
        close();
        return false;
      }
    }
    const int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    return true;
  }

  // Bytes read, 0 if none came within `waitMs`, -1 once closed or broken.
  int read(uint8_t* data, const size_t len, const uint32_t waitMs) {
    if (fd < 0) return -1;
    const int ready = waitFd(fd, false, waitMs);
    if (ready < 0) return -1;
    if (ready == 0) return stopped() ? -1 : 0;
    const int n = recv(fd, data, len, 0);
    if (n > 0) return n;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return 0;
    return -1;
  }

  bool write(const uint8_t* data, size_t len) {
    while (len > 0) {
      if (fd < 0 || waitFd(fd, true, kWriteMs) <= 0) return false;
      const int n = send(fd, data, len, 0);
      if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) continue;
      if (n <= 0) return false;
      data += n;
      len -= static_cast<size_t>(n);
    }
    return true;
  }

 private:
  int fd = -1;
};

// Plain TCP: pairing.
class PlainTransport final : public pim::sync::SyncTransport {
 public:
  explicit PlainTransport(Socket& s) : sock(s) {}
  bool write(const uint8_t* data, size_t len) override { return sock.write(data, len); }
  int read(uint8_t* data, size_t len, uint32_t waitMs) override { return sock.read(data, len, waitMs); }

 private:
  Socket& sock;
};

// ---- TLS-PSK (wolfSSL) ----

struct PskSecret {
  char identity[33] = {};
  uint8_t key[32] = {};
};
PskSecret* pskNow = nullptr;  // the worker's, while it connects

unsigned int pskClient(WOLFSSL*, const char*, char* identity, const unsigned int idMax, unsigned char* key,
                       const unsigned int keyMax) {
  if (pskNow == nullptr || idMax < sizeof(pskNow->identity) || keyMax < sizeof(pskNow->key)) return 0;
  std::memcpy(identity, pskNow->identity, sizeof(pskNow->identity));
  std::memcpy(key, pskNow->key, sizeof(pskNow->key));
  return sizeof(pskNow->key);
}

class TlsTransport final : public pim::sync::SyncTransport {
 public:
  explicit TlsTransport(Socket& s) : sock(s) {}
  TlsTransport(const TlsTransport&) = delete;
  TlsTransport& operator=(const TlsTransport&) = delete;
  ~TlsTransport() {
    if (ssl) wolfSSL_free(ssl);
    if (ctx) wolfSSL_CTX_free(ctx);
  }

  // The handshake with `secret`'s identity and key; Failure::None when done.
  Failure handshake(PskSecret& secret) {
    ctx = wolfSSL_CTX_new(wolfTLSv1_2_client_method());
    if (!ctx) return Failure::NoMemory;
    wolfSSL_CTX_set_verify(ctx, WOLFSSL_VERIFY_NONE, nullptr);        // no certificates: the key authenticates
    wolfSSL_CTX_set_session_cache_mode(ctx, WOLFSSL_SESS_CACHE_OFF);  // no resumption, no key copy kept
    if (wolfSSL_CTX_set_cipher_list(ctx, "ECDHE-PSK-AES128-CBC-SHA256") != WOLFSSL_SUCCESS) return Failure::Handshake;
    wolfSSL_CTX_set_psk_client_callback(ctx, &pskClient);
    wolfSSL_SetIORecv(ctx, &TlsTransport::ioRecv);
    wolfSSL_SetIOSend(ctx, &TlsTransport::ioSend);
    ssl = wolfSSL_new(ctx);
    if (!ssl) return Failure::NoMemory;
    wolfSSL_SetIOReadCtx(ssl, this);
    wolfSSL_SetIOWriteCtx(ssl, this);
    wolfSSL_UseSupportedCurve(ssl, WOLFSSL_ECC_X25519);
    wolfSSL_UseSupportedCurve(ssl, WOLFSSL_ECC_SECP256R1);
    pskNow = &secret;
    const uint32_t started = millis();
    int ret;
    ioWaitMs = kSliceMs;
    while ((ret = wolfSSL_connect(ssl)) != WOLFSSL_SUCCESS) {
      const int err = wolfSSL_get_error(ssl, ret);
      if ((err != WOLFSSL_ERROR_WANT_READ && err != WOLFSSL_ERROR_WANT_WRITE) || cancelledOrStopped() ||
          millis() - started >= kHandshakeMs) {
        pskNow = nullptr;
        LOG_INF("SYNC", "TLS handshake failed: %d after %lu ms", err, millis() - started);
        if (cancelledOrStopped()) return Failure::Cancelled;
        return err == MEMORY_E ? Failure::NoMemory : brokenIo ? Failure::NoConnection : Failure::Handshake;
      }
    }
    pskNow = nullptr;
    if (!ssl->options.encThenMac) {  // required (protocol "Session security")
      LOG_ERR("SYNC", "Hub did not use encrypt-then-MAC");
      return Failure::Handshake;
    }
    LOG_INF("SYNC", "TLS %s %s in %lu ms; internal heap %u free, largest %u", wolfSSL_get_version(ssl),
            wolfSSL_get_cipher(ssl), millis() - started,
            static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
            static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
    return Failure::None;
  }

  bool write(const uint8_t* data, size_t len) override {
    while (len > 0) {
      const int n = wolfSSL_write(ssl, data, static_cast<int>(len));
      if (n <= 0) return false;
      data += n;
      len -= static_cast<size_t>(n);
    }
    return true;
  }

  int read(uint8_t* data, size_t len, uint32_t waitMs) override {
    ioWaitMs = waitMs;
    const int n = wolfSSL_read(ssl, data, static_cast<int>(len));
    if (n > 0) return n;
    return wolfSSL_get_error(ssl, n) == WOLFSSL_ERROR_WANT_READ ? 0 : -1;
  }

 private:
  static int ioRecv(WOLFSSL*, char* buf, int sz, void* ctx) {
    auto* self = static_cast<TlsTransport*>(ctx);
    const int n = self->sock.read(reinterpret_cast<uint8_t*>(buf), static_cast<size_t>(sz), self->ioWaitMs);
    if (n == 0) return WOLFSSL_CBIO_ERR_WANT_READ;
    if (n < 0) {
      self->brokenIo = true;
      return WOLFSSL_CBIO_ERR_CONN_CLOSE;
    }
    return n;
  }
  static int ioSend(WOLFSSL*, char* buf, int sz, void* ctx) {
    auto* self = static_cast<TlsTransport*>(ctx);
    if (self->sock.write(reinterpret_cast<const uint8_t*>(buf), static_cast<size_t>(sz))) return sz;
    self->brokenIo = true;
    return WOLFSSL_CBIO_ERR_CONN_CLOSE;
  }

  Socket& sock;
  WOLFSSL_CTX* ctx = nullptr;
  WOLFSSL* ssl = nullptr;
  uint32_t ioWaitMs = kSliceMs;
  bool brokenIo = false;
};

// ---- Addresses and discovery ----

bool resolve(const char* text, const uint16_t defaultPort, sockaddr_in& out) {
  char host[48];
  uint16_t port = 0;
  if (!pim::sync::splitAddress(text, host, sizeof(host), port, defaultPort)) return false;
  std::memset(&out, 0, sizeof(out));
  out.sin_family = AF_INET;
  out.sin_port = htons(port);
  return inet_aton(host, &out.sin_addr) != 0;  // splitAddress allows IPv4 literals only
}

void formatAddress(const sockaddr_in& a, char* out, const size_t size) {
  char ip[16];
  inet_ntoa_r(a.sin_addr, ip, sizeof(ip));
  std::snprintf(out, size, "%s:%u", ip, static_cast<unsigned>(ntohs(a.sin_port)));
}

// Broadcasts a request of `kind` and collects replies (protocol
// "Discovery"). `onReply` gets each well-formed one and its sender; return
// true there to stop. Failure::None unless the socket or buffer failed.
template <typename OnReply>
Failure broadcast(const pim::sync::Looking kind, const uint8_t nonce[16], OnReply onReply) {
  // A whole reply (up to 255 tags), so a long one is not cut; PSRAM, as it
  // is too big for the worker's stack.
  pim::PsramBuffer reply(pim::sync::kDiscoveryReplyMax);
  if (!reply.ok()) return Failure::NoMemory;
  const int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0) return Failure::NoConnection;
  const int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one));
  sockaddr_in any{};
  any.sin_family = AF_INET;
  any.sin_addr.s_addr = htonl(INADDR_ANY);
  bind(fd, reinterpret_cast<sockaddr*>(&any), sizeof(any));
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(pim::sync::kDiscoveryPort);
  to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
  uint8_t req[pim::sync::kDiscoveryRequestSize];
  pim::sync::discoveryRequest(kind, nonce, req);
  const uint32_t start = millis();
  uint32_t lastSend = 0;
  int sends = 0;
  bool done = false;
  while (!done && !cancelledOrStopped() && millis() - start < kDiscoveryMs) {
    if (sends < 3 && (sends == 0 || millis() - lastSend >= kDiscoveryResendMs)) {
      sendto(fd, req, sizeof(req), 0, reinterpret_cast<sockaddr*>(&to), sizeof(to));
      lastSend = millis();
      ++sends;
    }
    const int ready = waitFd(fd, false, kSliceMs);
    if (ready < 0) break;
    if (ready == 0) continue;
    sockaddr_in from{};
    socklen_t fromLen = sizeof(from);
    const int n = recvfrom(fd, reply.data(), reply.size(), 0, reinterpret_cast<sockaddr*>(&from), &fromLen);
    pim::sync::DiscoveryReply parsed;
    if (n > 0 && pim::sync::parseDiscoveryReply(reply.data(), static_cast<size_t>(n), kind, parsed)) {
      from.sin_port = htons(parsed.port);
      done = onReply(parsed, from);
    }
  }
  lwip_close(fd);
  return Failure::None;
}

// ---- The host the session calls back ----

class JobHost final : public pim::sync::SyncHost, public pim::sync::PairingDisplay {
 public:
  uint32_t millis() override { return ::millis(); }
  int64_t trustedMs() override { return PIM_SERVICE.nowMs(); }
  void setTrustedMs(const int64_t ms) override {
    // Forward only, and never more than a year past the floor (TrustedTime).
    trustedtime::adopt(ms / 1000);
    trustedtime::note();
  }
  // A background job also ends once a restore, import or pairing removal
  // moved the gate's generation on, waiting or not.
  bool cancelRequested() override {
    return cancelFlag.load() || (backgroundNow.load() && PIM_SERVICE.storeGate().generation() != jobGeneration);
  }
  void progress(const uint32_t sent, const uint32_t received) override {
    sentNow.store(sent);
    receivedNow.store(received);
    const uint32_t now = ::millis();
    if (now - lastHeapLog < kHeapLogEveryMs) return;
    lastHeapLog = now;
    LOG_INF("SYNC", "Batch %u/%u: internal heap %u free, largest %u", static_cast<unsigned>(sent),
            static_cast<unsigned>(received),
            static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
            static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
  }
  // A background job takes the store gate from the loop task for each step
  // (design D15), in slices, and gives up on a cancel, a sleep or a new
  // generation. A foreground job skips the gate: its hold (holdForSync)
  // keeps the loop task off the store, and the loop skips the gate meanwhile.
  bool storeStep(const bool begin) override {
    const bool gated = backgroundNow.load();
    pim::sync::StoreGate& gate = PIM_SERVICE.storeGate();
    if (!begin) {
      longestStoreStepMs = std::max<uint32_t>(longestStoreStepMs, ::millis() - stepStart);
      if (gated) gate.lock().give();
      foregroundStepNow.store(false);
      return true;
    }
    if (gated && !pim::sync::takeForStep(gate, jobGeneration, &cancelledOrStopped)) return false;
    if (!gated) {
      foregroundStepNow.store(true);  // set before the check: stop() sees one or the other
      if (hardStop.load()) {
        foregroundStepNow.store(false);
        return false;
      }
    }
    if (firstStep) {  // the Hello: edits up to here are sent if the session ends Done
      editsAtHello = gate.editCount();
      startAsked.store(false);
      firstStep = false;
    }
    stepStart = ::millis();
    return true;
  }
  void storeChanged() override { PIM_SERVICE.storeGate().noteChange(); }
  // The strip says so while it runs (a strip-only redraw): the loop task
  // waits for the step.
  void bigStep(const bool on) override {
    bigStepNow.store(on);
    // Only organiser screens draw the strip. A background step holds the
    // gate, so the loop task can't change the screen meanwhile; a foreground
    // job has its Sync screen in front.
    if (!backgroundNow.load() || activityManager.isOrganiserShown()) pim_strip::requestTick();
  }
  bool startWanted() override { return startAsked.load(); }
  void sessionBegins() { firstStep = true; }
  // After a session: edits are sent once it ended Done; a foreground one
  // also has the loop task reload (settings, pairing, cursors).
  void sessionEnded(const pim::sync::SyncResult& r) {
    if (r.outcome == pim::sync::SyncResult::Outcome::Done) PIM_SERVICE.storeGate().markEditsSent(editsAtHello);
    if (!backgroundNow.load()) PIM_SERVICE.storeGate().noteChange();
  }
  int pairChoice() override { return stopped() ? -1 : pairAnswer.load(); }
  void showCode(const uint32_t code, const pim::PString& hubName) override {
    codeHubName = hubName;
    codeNow.store(code);
    setStage(Stage::Code);
  }

 private:
  uint32_t lastHeapLog = 0;
  uint32_t stepStart = 0;
  bool firstStep = true;
  uint32_t editsAtHello = 0;
};

// Wipes the pairing keys of a worker's copy when it goes.
struct KeyWipe {
  pim::PVector<pim::Pairing>& list;
  ~KeyWipe() {
    for (pim::Pairing& p : list) pim::sync::wipe(p.key, sizeof(p.key));
  }
};

// The pairings to try, most recently synced first (request.pairing only, if set).
size_t pairingOrder(const pim::PVector<pim::Pairing>& list, size_t* order, const size_t max) {
  size_t n = 0;
  for (size_t i = 0; i < list.size() && n < max; ++i) {
    if (request.pairing != pim::RecordId{} && list[i].id != request.pairing) continue;
    if (request.kind == Kind::Background && list[i].lastSession == 0) continue;  // the first sync is a manual one
    size_t at = n++;
    while (at > 0 && list[order[at - 1]].lastSession < list[i].lastSession) {
      order[at] = order[at - 1];
      --at;
    }
    order[at] = i;
  }
  return n;
}

// Finds a paired hub and connects to it (a typed address, the remembered
// addresses, then the broadcast): Failure::None with `chosen` (in `pairings`)
// and `addr`.
Failure findHub(const pim::PVector<pim::Pairing>& pairings, Socket& sock, int& chosen, sockaddr_in& addr) {
  constexpr size_t kMaxTry = 16;
  size_t order[kMaxTry];
  const size_t count = pairingOrder(pairings, order, kMaxTry);
  if (count == 0) return Failure::NotFound;
  setStage(Stage::Finding);
  chosen = -1;
  if (request.address[0] != '\0') {
    // The screen picks the computer first when there is more than one.
    chosen = static_cast<int>(order[0]);
    if (!resolve(request.address, pim::sync::kSyncPort, addr) || !sock.connect(addr, kConnectMs)) {
      return cancelledOrStopped() ? Failure::Cancelled : Failure::NoConnection;
    }
    return Failure::None;
  }
  for (size_t i = 0; chosen < 0 && i < count && !cancelledOrStopped(); ++i) {
    const pim::Pairing& p = pairings[order[i]];
    if (p.address.empty() || !resolve(p.address.c_str(), pim::sync::kSyncPort, addr)) continue;
    if (sock.connect(addr, kRememberedConnectMs)) chosen = static_cast<int>(order[i]);
  }
  if (chosen < 0 && !cancelledOrStopped()) {
    uint8_t nonce[16];
    esp_fill_random(nonce, sizeof(nonce));
    bool newer = false;
    pim::PVector<pim::Pairing> candidates;
    const KeyWipe wipeCandidates{candidates};
    for (size_t i = 0; i < count; ++i) candidates.push_back(pairings[order[i]]);
    const Failure sent = broadcast(pim::sync::Looking::PairedHub, nonce,
                                   [&](const pim::sync::DiscoveryReply& reply, const sockaddr_in& from) {
                                     if (reply.protocol != pim::sync::kProtocolVersion) {
                                       newer = true;
                                       return false;
                                     }
                                     const int match = pim::sync::matchReply(reply, candidates, nonce);
                                     if (match < 0) return false;
                                     chosen = static_cast<int>(order[match]);
                                     addr = from;
                                     return true;
                                   });
    if (sent == Failure::NoMemory) return sent;
    if (chosen < 0) {
      return cancelledOrStopped() ? Failure::Cancelled : newer ? Failure::NeedsUpdating : Failure::NotFound;
    }
    setStage(Stage::Connecting);
    if (!sock.connect(addr, kConnectMs)) return cancelledOrStopped() ? Failure::Cancelled : Failure::NoConnection;
  }
  return chosen < 0 ? Failure::Cancelled : Failure::None;
}

// The TLS handshake with `pairing`'s key.
Failure secure(const pim::Pairing& pairing, TlsTransport& tls) {
  setStage(Stage::Connecting);
  PskSecret secret;
  const pim::RecordIdText id = pim::toHex(pairing.id);
  std::memcpy(secret.identity, id.data(), sizeof(secret.identity));
  const bool keyed = pim::sync::subKey(pairing.key, "CrossPDA psk", secret.key);
  const Failure failure = keyed ? tls.handshake(secret) : Failure::NoMemory;
  pim::sync::wipe(secret.key, sizeof(secret.key));
  return failure;
}

void runSync(pim_sync_job::Outcome& out) {
  pim::PimStore& store = PIM_SERVICE.store();
  JobHost host;
  // A copy: the session saves pairings, which may move the list.
  pim::PVector<pim::Pairing> pairings;
  const KeyWipe wipePairings{pairings};
  {
    const pim::sync::StoreStep step(host);
    if (!step.ok()) {
      out.failure = Failure::Cancelled;
      return;
    }
    pairings = store.syncPeers().pairings();
  }
  Socket sock;
  int chosen = -1;
  sockaddr_in addr{};
  out.failure = findHub(pairings, sock, chosen, addr);
  if (out.failure != Failure::None) return;
  const pim::Pairing& pairing = pairings[static_cast<size_t>(chosen)];
  out.hubName = pairing.name;
  TlsTransport tls(sock);
  out.failure = secure(pairing, tls);
  if (out.failure != Failure::None) return;
  char text[24];
  formatAddress(addr, text, sizeof(text));
  const pim::PString address(text);
  if (backgroundNow.load() && !pim::sync::heapAfterHandshakeOk(ESP.getFreeHeap(), ESP.getMaxAllocHeap())) {
    out.failure = Failure::NoMemory;
    return;
  }
  setStage(Stage::Exchanging);
  host.sessionBegins();
  out.sync = pim::sync::runDeviceSession(store, pairing, address, tls, host);
  out.sessionRan = true;
  host.sessionEnded(out.sync);
}

#if !CROSSPOINT_EMULATOR
// Wait for computer: modem sleep between DTIM beacons while nothing but
// Keepalives (10 s apart) moves; the previous mode comes back after.
struct ModemSleep {
  ModemSleep() = default;
  ~ModemSleep() { end(); }
  void begin() {
    if (on) return;
    if (esp_wifi_get_ps(&previous) != ESP_OK) previous = WIFI_PS_NONE;
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    on = true;
  }
  void end() {
    if (on) esp_wifi_set_ps(previous);
    on = false;
  }
  ModemSleep(const ModemSleep&) = delete;
  ModemSleep& operator=(const ModemSleep&) = delete;

 private:
  wifi_ps_type_t previous = WIFI_PS_NONE;
  bool on = false;
};
#else
struct ModemSleep {
  void begin() {}
  void end() {}
};
struct WifiPowerSaveGuard {};
#endif

// Waits out the retry delay showing `stage` (Unreachable, NoWifi, or Waiting
// after a busy store); false on cancel or stop.
bool pauseBeforeRetry(const Stage stage) {
  setStage(stage);
  ModemSleep sleep;
  sleep.begin();
  const uint32_t start = millis();
  while (millis() - start < pim::sync::kWaitRetryMs) {
    if (cancelledOrStopped()) return false;
    delay(kSliceMs);
  }
  return !cancelledOrStopped();
}

// Gives the hold back: a granted one is released by the loop task, and a
// grant that comes after this is undone there (serviceHold).
void releaseHold() {
  holdWanted.store(false);
  if (holdGranted.load()) releaseWanted.store(true);
}

// Wait for computer holds the store only for each session: after Go the
// worker asks, the Sync screen's loop grants it (serviceHold), and after the
// session the loop reloads PimService and releases it. False when the user
// left, the device sleeps or no grant came within kHoldWaitMs.
bool acquireHold() {
  holdWanted.store(true);
  const uint32_t start = millis();
  while (releaseWanted.load() || !holdGranted.load()) {  // a release still due makes a grant stale
    if (cancelledOrStopped() || millis() - start >= kHoldWaitMs) {
      releaseHold();  // a grant that comes late is handed back
      return false;
    }
    delay(20);
  }
  return true;
}

// The waiting cycle's connections (lib/PimSync runWaitCycle): Wait for
// computer, or live background sync. One connection at a time: its socket
// and TLS objects go before the next one is made. The pairings were copied
// by start() and are copied again after each session, in a store step.
class JobCycle final : public pim::sync::WaitCycleHost {
 public:
  JobCycle(pim_sync_job::Outcome& out, JobHost& host) : out(out), host(host), background(backgroundNow.load()) {}

  pim::sync::SyncHost& syncHost() override { return host; }

  pim::sync::ConnectResult reach() override {
    using pim::sync::ConnectResult;
    if (WiFi.status() != WL_CONNECTED) {
      // Rejoined by this job: turned off at its end (RadioOwner.h).
      radio_owner::take(radio_owner::kSync, false);
      setStage(Stage::Joining);
      if (!savedwifi::join(&cancelledOrStopped)) return ConnectResult::NoWifi;
    }
    // Made per connection (a few dozen bytes; wolfSSL's own state is far larger).
    tls.reset(new (std::nothrow) TlsTransport(sock));
    Failure failure = tls ? findHub(waitPairings, sock, chosen, addr) : Failure::NoMemory;
    if (failure == Failure::None) {
      const pim::Pairing& pairing = waitPairings[static_cast<size_t>(chosen)];
      out.hubName = pairing.name;
      request.pairing = pairing.id;  // later connections go to this computer only
      if (!waitNameSet.load()) {
        waitHubName = pairing.name;
        waitNameSet.store(true);
      }
      failure = secure(pairing, *tls);
    }
    // Background: the loop task keeps enough heap for its screens (design D15).
    if (failure == Failure::None && background &&
        !pim::sync::heapAfterHandshakeOk(ESP.getFreeHeap(), ESP.getMaxAllocHeap())) {
      LOG_INF("SYNC", "Background sync ends: heap %u, largest %u", static_cast<unsigned>(ESP.getFreeHeap()),
              static_cast<unsigned>(ESP.getMaxAllocHeap()));
      failure = Failure::NoMemory;
    }
    if (failure == Failure::None) return ConnectResult::Connected;
    disconnect();
    if (failure == Failure::Cancelled) return ConnectResult::Left;
    if (failure == Failure::NotFound || failure == Failure::NoConnection) return ConnectResult::Unreachable;
    out.failure = failure;
    return ConnectResult::Failed;
  }

  pim::sync::SyncTransport& transport() override { return *tls; }

  void disconnect() override {
    tls.reset();
    sock.close();
  }

  bool pauseBeforeRetry(const pim::sync::RetryReason why) override {
    using pim::sync::RetryReason;
    return ::pauseBeforeRetry(why == RetryReason::NoWifi        ? Stage::NoWifi
                              : why == RetryReason::Unreachable ? Stage::Unreachable
                                                                : Stage::Waiting);
  }

  bool leaving() override {
    return cancelledOrStopped() || (background && PIM_SERVICE.storeGate().generation() != jobGeneration);
  }

  void waitBegins() override {
    setStage(Stage::Waiting);
    modem.begin();
    waitingNow.store(true);
  }

  void waitEnds(const pim::sync::WaitResult&) override {
    waitingNow.store(false);
    modem.end();
  }

  // Wait for computer asks the Sync screen for the store (serviceHold); a
  // background session takes the gate step by step instead.
  pim::sync::HoldResult acquire() override {
    setStage(Stage::Exchanging);
    if (background) {
      // After a long wait the loop task may have used the heap meanwhile.
      if (pim::sync::heapAfterHandshakeOk(ESP.getFreeHeap(), ESP.getMaxAllocHeap())) {
        return pim::sync::HoldResult::Granted;
      }
      return cancelledOrStopped() ? pim::sync::HoldResult::Left : pim::sync::HoldResult::Busy;
    }
    if (acquireHold()) return pim::sync::HoldResult::Granted;
    return cancelledOrStopped() ? pim::sync::HoldResult::Left : pim::sync::HoldResult::Busy;
  }

  pim::sync::SyncResult session() override {
    sentNow.store(0);
    receivedNow.store(0);
    char text[24];
    formatAddress(addr, text, sizeof(text));
    const pim::PString address(text);
    const WifiPowerSaveGuard awake;
    host.sessionBegins();
    return pim::sync::runDeviceSession(PIM_SERVICE.store(), waitPairings[static_cast<size_t>(chosen)], address, *tls,
                                       host, true);
  }

  void sessionEnded(const pim::sync::SyncResult& result) override {
    {
      const pim::sync::StoreStep step(host);  // a refused step ends the cycle (leaving())
      if (step.ok()) {
        for (pim::Pairing& p : waitPairings) pim::sync::wipe(p.key, sizeof(p.key));
        waitPairings = PIM_SERVICE.store().syncPeers().pairings();  // the session saved the address
      }
    }
    host.sessionEnded(result);
    if (!background) releaseHold();
    waitSyncsNow.store(++syncs);
  }

 private:
  pim_sync_job::Outcome& out;
  JobHost& host;
  const bool background;
  Socket sock;
  std::unique_ptr<TlsTransport> tls;
  ModemSleep modem;
  int chosen = -1;
  sockaddr_in addr{};
  uint16_t syncs = 0;
};

void runWait(pim_sync_job::Outcome& out) {
  using End = pim::sync::WaitCycleResult::End;
  const KeyWipe wipePairings{waitPairings};
  JobHost host;
  JobCycle cycle(out, host);
  const pim::sync::WaitCycleResult r = pim::sync::runWaitCycle(cycle);
  out.syncs = r.syncs;
  out.sessionRan = r.sessionRan;
  out.lastSyncStands = r.lastSyncStands;
  out.waitEnd = r.waitEnd;
  if (r.sessionRan || r.end == End::Refused) out.sync = r.sync;
  out.waitRefused = r.end == End::Refused;
  if (r.end == End::OldHub) out.failure = Failure::NeedsUpdating;
  if (r.end == End::Left && out.syncs == 0) out.failure = Failure::Cancelled;
}

void runPair(pim_sync_job::Outcome& out) {
  setStage(Stage::Finding);
  uint8_t nonce[16];
  esp_fill_random(nonce, sizeof(nonce));
  uint8_t n = 0;
  if (request.address[0] == '\0') {
    const Failure sent = broadcast(pim::sync::Looking::HubToPair, nonce,
                                   [&](const pim::sync::DiscoveryReply& reply, const sockaddr_in& from) {
                                     if (reply.protocol != pim::sync::kProtocolVersion) return false;
                                     char text[24];
                                     formatAddress(from, text, sizeof(text));
                                     for (uint8_t i = 0; i < n; ++i) {
                                       if (std::strcmp(foundHubs[i].address, text) == 0)
                                         return false;  // answered twice
                                     }
                                     foundHubs[n].name = reply.name;
                                     std::memcpy(foundHubs[n].address, text, sizeof(text));
                                     return ++n >= pim_sync_job::kMaxFound;
                                   });
    if (sent == Failure::NoMemory) {
      out.failure = sent;
      return;
    }
    foundCount.store(n);
    setStage(Stage::Choosing);
    const uint32_t start = millis();
    while (choice.load() < 0 && !cancelledOrStopped() && millis() - start < kChooseMs) delay(50);
    const int8_t picked = choice.load();
    if (picked < 0) {
      out.failure = cancelledOrStopped() ? Failure::Cancelled : Failure::NotFound;
      return;
    }
    const char* chosen = picked == kChoseAddress ? typedAddress : picked < n ? foundHubs[picked].address : "";
    std::snprintf(request.address, sizeof(request.address), "%s", chosen);
    if (picked < n) out.hubName = foundHubs[picked].name;
  }
  sockaddr_in addr{};
  setStage(Stage::Connecting);
  Socket sock;
  if (!resolve(request.address, pim::sync::kPairPort, addr) || !sock.connect(addr, kConnectMs)) {
    out.failure = cancelledOrStopped() ? Failure::Cancelled : Failure::NoConnection;
    return;
  }
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char name[24];
  std::snprintf(name, sizeof(name), "CrossPDA %02X%02X%02X", mac[3], mac[4], mac[5]);
  // The pairing keeps the host only: later syncs use the sync port.
  char text[16];
  inet_ntoa_r(addr.sin_addr, text, sizeof(text));
  pim::EspRandomSource random;
  PlainTransport plain(sock);
  JobHost host;
  out.pair = pim::sync::runDevicePairing(PIM_SERVICE.store(), random, pim::PString(name), pim::PString(text), plain,
                                         host, host);
  if (!codeHubName.empty()) out.hubName = codeHubName;
}

void worker(void*) {
  const uint32_t started = millis();
  longestStoreStepMs = 0;
  pim_sync_job::Outcome out;
  out.kind = request.kind;
  radio_owner::take(radio_owner::kSync, wasJoined);
  if (!wasJoined) {
    setStage(Stage::Joining);
    if (!savedwifi::join(&cancelledOrStopped)) {
      out.failure = cancelledOrStopped() ? Failure::Cancelled : Failure::WifiFailed;
    }
  }
  if (out.failure == Failure::None) {
    if (request.kind == Kind::Sync || (request.kind == Kind::Background && !request.live)) {
      runSync(out);
    } else if (request.kind == Kind::Wait || request.kind == Kind::Background) {
      runWait(out);
    } else {
      runPair(out);
    }
  }
  // The hold stays until finish(). The radio goes off if no other job uses
  // it and a job joined it (RadioOwner.h); after a stop, sleep or the screen
  // that stopped this job owns it.
  if (radio_owner::release(radio_owner::kSync, !hardStop.load()) && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
  LOG_INF("SYNC",
          "Job %u done in %lu ms: failure %u, outcome %u code %u, syncs %u, sent %u, received %u; longest store step "
          "%u ms; "
          "lowest heap %u, stack %u unused",
          static_cast<unsigned>(out.kind), millis() - started, static_cast<unsigned>(out.failure),
          static_cast<unsigned>(out.kind != Kind::Pair ? static_cast<uint8_t>(out.sync.outcome)
                                                       : static_cast<uint8_t>(out.pair.outcome)),
          static_cast<unsigned>(out.sync.code), static_cast<unsigned>(out.syncs), static_cast<unsigned>(out.sync.sent),
          static_cast<unsigned>(out.sync.received), static_cast<unsigned>(longestStoreStepMs),
          static_cast<unsigned>(ESP.getMinFreeHeap()), static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
  result() = std::move(out);
  endState.store(static_cast<uint8_t>(State::Done));
  running.store(false);
  vTaskDelete(nullptr);
}

pim::sync::RadioMode radioMode() {
  switch (WiFi.getMode()) {
    case WIFI_MODE_STA:
      return pim::sync::RadioMode::Station;
    case WIFI_MODE_AP:
      return pim::sync::RadioMode::AccessPoint;
    case WIFI_MODE_APSTA:
      return pim::sync::RadioMode::Both;
    default:
      return pim::sync::RadioMode::Off;
  }
}

}  // namespace

namespace pim_sync_job {

Refusal start(const Request& req) {
  if (!PIM_SERVICE.storeLockOk()) return Refusal::NoMemory;  // no gate, no worker
  // A manual job ends a background one first (scenario "Manual sync still
  // blocks"); the radio that one joined is turned off by this one's end.
  if (running.load() && backgroundNow.load() && req.kind != Kind::Background) {
    stop(kTakeoverMs);
    collectBackground();
  }
  pim::sync::GuardInputs in;
  in.storeWritable = PIM_SERVICE.isOpen() && PIM_SERVICE.store().writable();
  in.pairing = req.kind == Kind::Pair;
  in.pairings = in.storeWritable ? PIM_SERVICE.store().syncPeers().pairings().size() : 0;
  in.jobRunning = running.load();
  in.weatherBusy = pim_weather::busy();
#if CROSSPDA_NEWS
  in.newsBusy = news_fetch::busy();
#endif
  in.wifiJoined = WiFi.status() == WL_CONNECTED;
  in.radio = radioMode();
  uint16_t battery = 0;
  in.battery = powerManager.readBatteryPercentage(battery) ? battery : -1;
  if (!in.wifiJoined) {
    WIFI_STORE.loadFromFile();
    in.savedNetworks = WIFI_STORE.getCredentialCount();
  }
  in.freeHeap = ESP.getFreeHeap();
  in.largestBlock = ESP.getMaxAllocHeap();
  const Refusal refusal = pim::sync::checkGuards(in);
  if (refusal != Refusal::None) {
    LOG_INF("SYNC", "Not started: refusal %u (heap %u, largest %u)", static_cast<unsigned>(refusal),
            static_cast<unsigned>(in.freeHeap), static_cast<unsigned>(in.largestBlock));
    return refusal;
  }
  // Learned words go to the store now: the hold stops later saves. Wait
  // holds the store per session (serviceHold), so it saves them then; a
  // background job never holds it (the gate guards each step).
  const bool holdNow = req.kind == Kind::Sync || req.kind == Kind::Pair;
  if (holdNow) PIM_SERVICE.saveLearnedWordsNow();
  request = req;
  wasJoined = in.wifiJoined;
  result() = Outcome();
  cancelFlag.store(false);
  hardStop.store(false);
  sentNow.store(0);
  receivedNow.store(0);
  pairAnswer.store(0);
  choice.store(-1);
  foundCount.store(0);
  codeNow.store(0);
  codeHubName.clear();
  waitingNow.store(false);
  waitSyncsNow.store(0);
  waitNameSet.store(false);
  waitHubName.clear();
  waitPairings.clear();
  if (req.kind == Kind::Wait || (req.kind == Kind::Background && req.live)) {
    waitPairings = PIM_SERVICE.store().syncPeers().pairings();
  }
  backgroundNow.store(req.kind == Kind::Background);
  bigStepNow.store(false);
  startAsked.store(false);
  jobGeneration = PIM_SERVICE.storeGate().generation();
  holdWanted.store(false);
  holdGranted.store(false);
  releaseWanted.store(false);
  setStage(Stage::Joining);
  endState.store(static_cast<uint8_t>(State::Running));
  if (holdNow) PIM_SERVICE.holdForSync(true);
  running.store(true);
  if (xTaskCreatePinnedToCore(&worker, "PimSync", pim::sync::kWorkerStack, nullptr, 1, nullptr, ARDUINO_RUNNING_CORE) !=
      pdPASS) {
    running.store(false);
    backgroundNow.store(false);
    if (holdNow) PIM_SERVICE.holdForSync(false);
    endState.store(static_cast<uint8_t>(State::Idle));
    LOG_ERR("SYNC", "Worker not started");
    return Refusal::NoMemory;
  }
  return Refusal::None;
}

// A background job is not shown: the screens see Idle.
State state() {
  if (backgroundNow.load()) return State::Idle;
  return running.load() ? State::Running : static_cast<State>(endState.load());
}

bool busy() { return running.load() && !backgroundNow.load(); }

Stage stage() { return static_cast<Stage>(stageNow.load()); }

void progress(uint32_t& sent, uint32_t& received) {
  sent = sentNow.load();
  received = receivedNow.load();
}

size_t found(FoundHub* out, const size_t max) {
  if (stage() != Stage::Choosing) return 0;
  const size_t n = foundCount.load() < max ? foundCount.load() : max;
  for (size_t i = 0; i < n; ++i) out[i] = foundHubs[i];
  return n;
}

void choose(const size_t index) {
  if (index < foundCount.load()) choice.store(static_cast<int8_t>(index));
}

void chooseAddress(const char* address) {
  if (stage() != Stage::Choosing || choice.load() >= 0) return;
  std::snprintf(typedAddress, sizeof(typedAddress), "%s", address);
  choice.store(kChoseAddress);
}

void serviceHold(const bool mayGrant) {
  if (releaseWanted.load()) {  // nothing is granted in the same call
    if (holdGranted.load()) {
      PIM_SERVICE.holdForSync(false);  // the next loop pass reloads what the session changed
      holdGranted.store(false);
    }
    releaseWanted.store(false);
    return;
  }
  if (!mayGrant || !holdWanted.load() || holdGranted.load()) return;
  PIM_SERVICE.saveLearnedWordsNow();  // the hold stops later saves
  PIM_SERVICE.holdForSync(true);
  holdGranted.store(true);
  if (!holdWanted.load()) {  // the worker gave up meanwhile (releaseHold saw no grant)
    PIM_SERVICE.holdForSync(false);
    holdGranted.store(false);
  }
}

uint16_t waitInfo(pim::PString& hubName) {
  if (waitNameSet.load()) hubName = waitHubName;
  return waitSyncsNow.load();
}

uint32_t code(pim::PString& hubName) {
  if (stage() != Stage::Code) return 0;
  hubName = codeHubName;
  return codeNow.load();
}

void confirmCode(const bool match) { pairAnswer.store(match ? 1 : -1); }

void cancel() {
  cancelFlag.store(true);
  pairAnswer.store(-1);
}

bool stop(const unsigned long waitMs) {
  if (!running.load()) return true;
  cancel();
  const unsigned long start = millis();
  // A waiting connection sees the cancel within a slice and sends Abort 7.
  while (running.load() && waitingNow.load() && millis() - start < kLeaveMs) delay(20);
  hardStop.store(true);
  // Past `waitMs` only while a foreground store step runs, so a sleep never
  // cuts a write; network waits end at once on hardStop, and no new step
  // starts.
  while (running.load() && (millis() - start < waitMs || foregroundStepNow.load())) delay(20);
  if (!running.load()) return true;
  // Sleep goes ahead; PimService::nextWake asks for a recheck wake then.
  LOG_ERR("SYNC", "Sync still running after %lu ms", millis() - start);
  return false;
}

const Outcome& outcome() { return result(); }

void finish() {
  if (running.load() || backgroundNow.load() || endState.load() != static_cast<uint8_t>(State::Done)) return;
  const Outcome& out = result();
  if (out.kind != Kind::Pair) {
    // The strip's failed mark: set by a failed sync, cleared by a good one;
    // a cancel leaves it, and so does leaving after a later good wait.
    using SyncOutcome = pim::sync::SyncResult::Outcome;
    const bool cancelled = out.failure == Failure::Cancelled || out.sync.outcome == SyncOutcome::Cancelled;
    if (!cancelled && out.lastSyncStands) {
      PIM_SERVICE.setStatusMark(pim::ui::StatusMark::SyncFailed, out.sync.outcome != SyncOutcome::Done);
    }
  }
  holdWanted.store(false);
  holdGranted.store(false);
  releaseWanted.store(false);
  PIM_SERVICE.holdForSync(false);  // the store is the loop task's again
  endState.store(static_cast<uint8_t>(State::Idle));
}

namespace {
// The background controller's state. Loop task.
uint32_t lastTryMs = 0;
bool lastFailed = false;
bool woke = false;
bool usbPlugged = false;
pim::sync::UsbPower usbPower;
bool softPaused = false;
uint32_t softSinceMs = 0;
std::atomic<uint8_t> radioTakers{0};
constexpr unsigned long kRadioStopMs = 3000;
}  // namespace

void collectBackground() {
  if (running.load() || !backgroundNow.load() || endState.load() != static_cast<uint8_t>(State::Done)) return;
  const Outcome& out = result();
  lastTryMs = millis();
  lastFailed = pim::sync::backgroundEndFailed(out.failure != Failure::None && out.failure != Failure::Cancelled,
                                              out.sessionRan, out.waitRefused, out.lastSyncStands, out.sync.outcome);
  // Only a good background sync changes the strip: an unreachable computer is normal here.
  if (out.sessionRan && out.sync.outcome == pim::sync::SyncResult::Outcome::Done) {
    PIM_SERVICE.setStatusMark(pim::ui::StatusMark::SyncFailed, false);
  }
  backgroundNow.store(false);
  endState.store(static_cast<uint8_t>(State::Idle));
}

// The pause policy (owner, 2026-12-27) lives here: the background job keeps
// its connection on every screen but a book, USB Drive, the web server and
// the Wi-Fi screens (radioTaken), the Sync screen, and a closed or read-only
// store; a News or weather refresh and the lock screen stop it after
// kPauseGraceMs.
void serviceBackground() {
  collectBackground();
  const uint32_t now = millis();
  usbPlugged = usbPower.update(gpio.isUsbConnected(), now, gpio.usbInferredFromCharging(),
                               static_cast<int>(powerManager.getBatteryPercentage()));
  const pim::ui::SyncSettings& settings = PIM_SERVICE.settings().sync;
  const bool runningBackground = running.load() && backgroundNow.load();
  if (settings.mode == 0 && !runningBackground) return;  // Off: nothing to read
  pim::sync::BackgroundInputs in;
  in.mode = static_cast<pim::sync::AutoSync>(settings.mode);
  in.intervalMinutes = settings.intervalMinutes;
  in.nowMs = now;
  in.usb = usbPlugged;
  in.paused = activityManager.isReaderActivity() || activityManager.requiresExclusiveStorageLoop() ||
              radioTakers.load() > 0 || syncScreenOpen.load() || !PIM_SERVICE.isOpen() ||
              !PIM_SERVICE.store().writable() || PIM_SERVICE.tidyPending();
  bool soft = pim_weather::busy() || PimService::locked();
#if CROSSPDA_NEWS
  soft = soft || news_fetch::busy();
#endif
  if (soft && !softPaused) softSinceMs = now;
  softPaused = soft;
  in.softPaused = soft;
  in.softSinceMs = softSinceMs;
  in.foregroundJob = running.load() && !backgroundNow.load();
  in.running = runningBackground;
  in.live = runningBackground && request.live;
  if (!in.paused) {
    for (const pim::Pairing& p : PIM_SERVICE.store().syncPeers().pairings()) {
      in.synced = in.synced || p.lastSession != 0;
      in.lastSessionUtcMs = std::max(in.lastSessionUtcMs, p.lastSession);
    }
  }
  in.editsPending = PIM_SERVICE.storeGate().editsPending();
  in.lastEditMs = PIM_SERVICE.lastEditMs();
  in.lastTryMs = lastTryMs;
  in.lastFailed = lastFailed;
  in.woke = woke;
  in.nowUtcMs = PIM_SERVICE.nowMs();
  switch (pim::sync::decideBackground(in)) {
    case pim::sync::BackgroundAction::None:
      return;
    case pim::sync::BackgroundAction::Stop:
      if (!cancelFlag.load()) LOG_INF("SYNC", "Background sync stops");
      cancel();
      return;
    case pim::sync::BackgroundAction::AskToStart:
      startAsked.store(true);
      return;
    case pim::sync::BackgroundAction::StartLive:
    case pim::sync::BackgroundAction::StartOnce: {
      Request req;
      req.kind = Kind::Background;
      req.live = pim::sync::liveWanted(in.mode, usbPlugged);
      lastTryMs = now;  // a refused start waits like a failed one
      const Refusal refusal = start(req);
      lastFailed = refusal != Refusal::None;
      woke = false;  // a wake is decided once
      LOG_INF("SYNC", "Background %s: refusal %u", req.live ? "live" : "sync", static_cast<unsigned>(refusal));
      return;
    }
  }
}

bool keepsAwake() {
  const pim::ui::SyncSettings& settings = PIM_SERVICE.settings().sync;
  return running.load() && backgroundNow.load() && request.live &&
         pim::sync::keepsAwake(static_cast<pim::sync::AutoSync>(settings.mode), usbPower.charging());
}

void radioTaken(const bool taken) {
  if (!taken) {
    if (radioTakers.load() > 0) radioTakers.fetch_sub(1);
    return;
  }
  radioTakers.fetch_add(1);
  radio_owner::screenTakes();
  if (!running.load() || !backgroundNow.load()) return;
  LOG_INF("SYNC", "Background sync stops: a screen takes the radio or the card");
  if (stop(kRadioStopMs)) collectBackground();
}

void setSyncScreenOpen(const bool open) { syncScreenOpen.store(open); }

void noteWake() { woke = true; }

bool bigStepRunning() { return bigStepNow.load() && running.load(); }

}  // namespace pim_sync_job

#elif CROSSPDA_PIM

// An emulator build without its network support: every job is refused as
// having no saved network, so the screens can be checked up to that step.
#include "PimSyncJob.h"

namespace pim_sync_job {

pim::sync::Refusal start(const Request&) { return pim::sync::Refusal::NoWifi; }
State state() { return State::Idle; }
bool busy() { return false; }
Stage stage() { return Stage::Joining; }
void progress(uint32_t& sent, uint32_t& received) { sent = received = 0; }
size_t found(FoundHub*, size_t) { return 0; }
void choose(size_t) {}
void chooseAddress(const char*) {}
uint32_t code(pim::PString&) { return 0; }
void confirmCode(bool) {}
uint16_t waitInfo(pim::PString&) { return 0; }
void serviceHold(bool) {}
void serviceBackground() {}
bool keepsAwake() { return false; }
void radioTaken(bool) {}
void setSyncScreenOpen(bool) {}
void noteWake() {}
bool bigStepRunning() { return false; }
void cancel() {}
bool stop(unsigned long) { return true; }
const Outcome& outcome() {
  static Outcome none;
  return none;
}
void finish() {}

}  // namespace pim_sync_job

#endif  // CROSSPDA_PIM
