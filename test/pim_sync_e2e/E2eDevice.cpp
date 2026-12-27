// The device's sync session (lib/PimSync runDeviceSession) over plain TCP,
// for the Kotlin hub's end-to-end test (hub-sync task 8.4).
//
//   PimSyncE2eDevice <card dir> <port> <time ms> [<pairing id hex> <hub copy ID hex> [--wait <syncs>]]
//
// Loads every file in <card dir> as /CrossPDA/<name>, opens the store as the
// firmware does, adds the pairing if given and none is held, runs one
// session against 127.0.0.1:<port>, writes the card back and prints the
// result as one JSON line. Exit status 0 once the card is written back.
// --wait: Wait for computer (hub-desktop-redesign 10.1) as the firmware's job
// does it: each connection waits for Go and runs the session, then a new
// connection waits again; after <syncs> sessions the next wait leaves with
// Abort 7. The line then lists every session.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "MemoryFileSystem.h"
#include "PimSyncJobLogic.h"
#include "PimSyncSession.h"
#include "PimSyncWaitCycle.h"

using namespace pim;
using namespace pim::sync;
namespace fs = std::filesystem;

namespace {

class Clock final : public WallClock {
 public:
  int64_t nowMs() override { return now; }
  int64_t now = 0;
};

class Seeded final : public RandomSource {
 public:
  void fill(uint8_t* buf, size_t len) override {
    for (size_t i = 0; i < len; ++i) buf[i] = static_cast<uint8_t>(engine());
  }

 private:
  std::mt19937_64 engine{std::random_device{}()};
};

class Tcp final : public SyncTransport {
 public:
  explicit Tcp(int fd) : fd(fd) {}
  bool write(const uint8_t* data, size_t len) override {
    while (len > 0) {
      const ssize_t n = ::send(fd, data, len, 0);
      if (n <= 0) return false;
      data += n;
      len -= static_cast<size_t>(n);
    }
    return true;
  }
  int read(uint8_t* data, size_t len, uint32_t waitMs) override {
    pollfd p{fd, POLLIN, 0};
    const int r = ::poll(&p, 1, static_cast<int>(waitMs));
    if (r < 0) return -1;
    if (r == 0) return 0;
    const ssize_t n = ::recv(fd, data, len, 0);
    return n <= 0 ? -1 : static_cast<int>(n);
  }

 private:
  int fd;
};

class Host final : public SyncHost {
 public:
  explicit Host(Clock& clock) : clock(clock) {}
  bool leave = false;
  bool cancelRequested() override { return leave; }
  uint32_t millis() override {
    using namespace std::chrono;
    return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
  }
  int64_t trustedMs() override { return clock.now; }
  void setTrustedMs(int64_t ms) override { clock.now = ms; }

 private:
  Clock& clock;
};

bool parseBytes(const char* text, uint8_t* out, size_t len) {
  if (std::strlen(text) != len * 2) return false;
  for (size_t i = 0; i < len; ++i) {
    unsigned v = 0;
    if (std::sscanf(text + 2 * i, "%2x", &v) != 1) return false;
    out[i] = static_cast<uint8_t>(v);
  }
  return true;
}

int connectTo(int port) {
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(static_cast<uint16_t>(port));
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) {
    ::close(fd);
    return -1;
  }
  return fd;
}

const char* outcomeName(SyncResult::Outcome o) {
  switch (o) {
    case SyncResult::Outcome::Done:
      return "done";
    case SyncResult::Outcome::HubRefused:
      return "hubRefused";
    case SyncResult::Outcome::DeviceRefused:
      return "deviceRefused";
    case SyncResult::Outcome::Cancelled:
      return "cancelled";
    case SyncResult::Outcome::Lost:
      break;
  }
  return "lost";
}

const char* waitName(WaitResult::Outcome o) {
  switch (o) {
    case WaitResult::Outcome::Go:
      return "go";
    case WaitResult::Outcome::Started:
      return "started";
    case WaitResult::Outcome::Left:
      return "left";
    case WaitResult::Outcome::OldHub:
      return "oldHub";
    case WaitResult::Outcome::HubRefused:
      return "hubRefused";
    case WaitResult::Outcome::DeviceRefused:
      return "deviceRefused";
    case WaitResult::Outcome::Lost:
      break;
  }
  return "lost";
}

std::string resultJson(const SyncResult& r) {
  char line[256];
  std::snprintf(line, sizeof(line),
                "{\"outcome\": \"%s\", \"code\": %u, \"sent\": %u, \"received\": %u, \"conflicts\": %u, "
                "\"restored\": %u, \"clockSet\": %s}",
                outcomeName(r.outcome), static_cast<unsigned>(r.code), r.sent, r.received, r.conflicts, r.restored,
                r.clockSet ? "true" : "false");
  return line;
}

// The firmware job's waiting cycle (lib/PimSync runWaitCycle, as
// src/activities/pim/PimSyncJob.cpp runs it) without Wi-Fi, discovery or
// TLS. A connection that fails is tried again after 100 ms here, not 30 s;
// after 200 failed tries the cycle ends.
class E2eCycle final : public WaitCycleHost {
 public:
  E2eCycle(PimStore& store, int port, Host& host, int syncs) : store(store), port(port), host(host), syncs(syncs) {}
  SyncHost& syncHost() override { return host; }
  ConnectResult reach() override {
    host.leave = ran >= syncs;
    fd = connectTo(port);
    if (fd < 0) return ConnectResult::Unreachable;
    tcp.reset(new Tcp(fd));
    return ConnectResult::Connected;
  }
  SyncTransport& transport() override { return *tcp; }
  void disconnect() override {
    ::close(fd);
    fd = -1;
  }
  bool pauseBeforeRetry(RetryReason) override {
    ::usleep(100000);
    return ++tries < 200;
  }
  bool leaving() override { return false; }
  void waitEnds(const WaitResult& w) override {
    waits += std::string(waits.empty() ? "" : ", ") + "\"" + waitName(w.outcome) + "\"";
  }
  SyncResult session() override {
    const PString address = "127.0.0.1";
    const SyncResult r = runDeviceSession(store, store.syncPeers().pairings().at(0), address, *tcp, host, true);
    sessions += (sessions.empty() ? "" : ", ") + resultJson(r);
    ++ran;
    return r;
  }
  std::string sessions;
  std::string waits;

 private:
  PimStore& store;
  int port;
  Host& host;
  int syncs;
  int ran = 0;
  int tries = 0;
  int fd = -1;
  std::unique_ptr<Tcp> tcp;
};

std::string waitLoop(PimStore& store, int port, Host& host, int syncs) {
  E2eCycle cycle(store, port, host, syncs);
  runWaitCycle(cycle);
  return "{\"waits\": [" + cycle.waits + "], \"sessions\": [" + cycle.sessions + "]}";
}

}  // namespace

int main(int argc, char** argv) {
  const bool waiting = argc == 8 && std::strcmp(argv[6], "--wait") == 0;
  if (argc != 4 && argc != 6 && !waiting) {
    std::fprintf(stderr,
                 "usage: %s <card dir> <port> <time ms> [<pairing id hex> <hub copy ID hex> [--wait <syncs>]]\n",
                 argv[0]);
    return 2;
  }
  std::signal(SIGPIPE, SIG_IGN);
  const fs::path dir = argv[1];
  MemoryFileSystem card;
  card.makeDirs("/CrossPDA");
  for (const auto& f : fs::directory_iterator(dir)) {
    if (!f.is_regular_file()) continue;
    std::ifstream in(f.path(), std::ios::binary);
    card.putFile("/CrossPDA/" + f.path().filename().string(),
                 std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
  }
  Clock clock;
  clock.now = std::strtoll(argv[3], nullptr, 10);
  Seeded random;
  PimStore store(card, clock, random);
  store.open();
  store.ensureDefaultNotebook("Inbox");
  if (argc >= 6 && store.syncPeers().pairings().empty()) {
    Pairing p;
    uint8_t copy[8];
    if (!parseBytes(argv[4], p.id.data(), 16) || !parseBytes(argv[5], copy, 8)) return 2;
    for (int i = 0; i < 8; ++i) p.peer |= static_cast<CopyId>(copy[i]) << (8 * i);
    p.name = "Desktop";
    if (!store.syncPeers().savePairing(p)) return 3;
  }
  if (store.syncPeers().pairings().empty()) return 3;
  const Pairing pairing = store.syncPeers().pairings().at(0);

  Host host(clock);
  std::string json;
  if (waiting) {
    json = waitLoop(store, std::atoi(argv[2]), host, std::atoi(argv[7]));
  } else {
    const int fd = connectTo(std::atoi(argv[2]));
    if (fd < 0) return 4;
    Tcp transport(fd);
    const PString address = "127.0.0.1";
    json = resultJson(runDeviceSession(store, pairing, address, transport, host));
    ::close(fd);
  }

  // The card back, as it is now: files the store removed are removed.
  for (const auto& f : fs::directory_iterator(dir)) {
    if (f.is_regular_file()) fs::remove(f.path());
  }
  for (const std::string& name : card.fileNames()) {
    if (name.rfind("/CrossPDA/", 0) != 0 || name.find('/', 10) != std::string::npos) continue;
    const std::vector<uint8_t>& bytes = card.contents(name);
    std::ofstream out(dir / name.substr(10), std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  }
  std::printf("%s\n", json.c_str());
  return 0;
}
