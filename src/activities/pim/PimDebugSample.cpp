#include "PimDebugSample.h"

#if CROSSPDA_PIM && defined(CROSSPOINT_SERIAL_TEST_HOOKS)

#include <Arduino.h>
#include <HalMemory.h>
#include <I18n.h>
#include <Logging.h>
#include <PimSampleData.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "PimService.h"
#include "activities/RenderLock.h"
#include "util/TaskWatchdog.h"

namespace pim_debug {

namespace {

constexpr uint32_t kMaxItems = 100000;
constexpr uint32_t kMaxTextKb = 64 * 1024;
constexpr uint32_t kFallbackToday = 20270101;  // the clock isn't set

struct Reopened {
  bool ok = false;
  unsigned long openMs = 0;  // compaction included
  bool compacted = false;
  long long compactMs = 0;
};

// Run with the render lock held: screens read the store.
Reopened reopen(pim::PimStore& store) {
  Reopened out;
  const unsigned long start = millis();
  const pim::PimStore::OpenResult result = store.open();
  out.openMs = millis() - start;
  out.ok = result.log.status != pim::Log::OpenStatus::Failed;
  out.compacted = result.compacted;
  out.compactMs = static_cast<long long>(result.compactMs);
  if (out.ok) store.ensureDefaultNotebook(pim::PString(tr(STR_PIM_INBOX)));
  LOG_INF("PIM", "Sample: store reopened in %lu ms%s (compaction %lld ms)", out.openMs, out.ok ? "" : ", failed",
          out.compactMs);
  return out;
}

uint32_t listedItems(pim::PimStore& store) {
  uint32_t count = 0;
  store.forEachItem([&count](const pim::ItemSummary&) { ++count; }, pim::PimStore::Hidden::Include);
  return count;
}

// " items=... log=... heap=... psram=...", the store and memory now.
void printState(pim::PimStore& store) {
  const auto heap = HalMemory::getInternalHeap();
  const auto psram = HalMemory::getPsramHeap();
  logSerial.printf(
      " items=%u log=%llu live=%llu cachedText=%u heapFree=%u heapLargest=%u psramFree=%u psramLargest=%u\n",
      static_cast<unsigned>(listedItems(store)), static_cast<unsigned long long>(store.storeLog().loadedBytes()),
      static_cast<unsigned long long>(store.storeLog().liveRecordBytes()),
      static_cast<unsigned>(store.cachedBodyBytes()), static_cast<unsigned>(heap.freeBytes),
      static_cast<unsigned>(heap.largestBlockBytes), static_cast<unsigned>(psram.freeBytes),
      static_cast<unsigned>(psram.largestBlockBytes));
}

void progress(const uint32_t done) {
  resetTaskWatchdogIfSubscribed();
  if (done > 0 && done % 256 == 0) {
    LOG_INF("PIM", "Sample: %u done", static_cast<unsigned>(done));
    delay(1);  // a long run still lets the idle task run
  }
}

bool storeReady() {
  if (PIM_SERVICE.isOpen() && PIM_SERVICE.store().writable() && !PimService::locked() && !PIM_SERVICE.syncHeld())
    return true;
  logSerial.printf("PIMSAMPLE_ERR store not open, read-only, locked or syncing\n");
  return false;
}

void create(pim::ui::SampleSpec spec) {
  uint32_t seconds = 0;
  if (!PIM_SERVICE.localNow(spec.today, seconds)) spec.today = kFallbackToday;
  pim::PimStore& store = PIM_SERVICE.store();
  RenderLock lock;
  // The sample's words must not be learned.
  pim::PimStore::ItemSavedHook itemHook;
  pim::PimStore::NameSavedHook nameHook;
  store.swapSaveHooks(itemHook, nameHook);
  const unsigned long start = millis();
  const pim::ui::SampleCounts counts = pim::ui::createSampleData(store, spec, progress);
  const unsigned long createMs = millis() - start;
  store.swapSaveHooks(itemHook, nameHook);
  LOG_INF("PIM", "Sample: %u items, %u notebooks, %llu text bytes in %lu ms; %u failed",
          static_cast<unsigned>(counts.items), static_cast<unsigned>(counts.notebooks),
          static_cast<unsigned long long>(counts.textBytes), createMs, static_cast<unsigned>(counts.failed));
  const Reopened opened = reopen(store);
  logSerial.printf(
      "PIMSAMPLE_OK created=%u notebooks=%u failed=%u text=%llu createMs=%lu openMs=%lu compacted=%d "
      "compactMs=%lld",
      static_cast<unsigned>(counts.items), static_cast<unsigned>(counts.notebooks),
      static_cast<unsigned>(counts.failed), static_cast<unsigned long long>(counts.textBytes), createMs, opened.openMs,
      opened.compacted ? 1 : 0, opened.compactMs);
  printState(store);
}

void clear() {
  pim::PimStore& store = PIM_SERVICE.store();
  RenderLock lock;
  const unsigned long start = millis();
  const pim::ui::SampleClearCounts counts = pim::ui::clearSampleData(store, progress);
  const unsigned long clearMs = millis() - start;
  const Reopened opened = reopen(store);
  logSerial.printf(
      "PIMSAMPLE_OK deleted=%u notebooks=%u kept=%u failed=%u clearMs=%lu openMs=%lu compacted=%d "
      "compactMs=%lld",
      static_cast<unsigned>(counts.items), static_cast<unsigned>(counts.notebooks), static_cast<unsigned>(counts.kept),
      static_cast<unsigned>(counts.failed), clearMs, opened.openMs, opened.compacted ? 1 : 0, opened.compactMs);
  printState(store);
}

void compact() {
  if (!storeReady()) return;
  pim::PimStore& store = PIM_SERVICE.store();
  RenderLock lock;
  int64_t tookMs = 0;
  const bool ok = store.compactNow(&tookMs);
  logSerial.printf("%s compactMs=%lld", ok ? "PIMSAMPLE_OK" : "PIMSAMPLE_ERR compaction failed",
                   static_cast<long long>(tookMs));
  printState(store);
}

// Reads one decimal number after spaces into `out`; false if there is none
// (`out` kept). Sets `bad` for a sign, other text or more than `max`.
bool readNumber(const char*& at, const uint32_t max, uint32_t& out, bool& bad) {
  while (*at == ' ') ++at;
  if (*at == '\0') return false;
  uint64_t value = 0;
  const char* digits = at;
  while (*at >= '0' && *at <= '9') {
    value = value * 10 + static_cast<uint64_t>(*at - '0');
    if (value > max) break;
    ++at;
  }
  if (at == digits || value > max || (*at != ' ' && *at != '\0')) {
    bad = true;
    return false;
  }
  out = static_cast<uint32_t>(value);
  return true;
}

// A create or clear waits for the home screen (QueueAndGoHome).
enum class Job : uint8_t { None, Create, Clear };
Job queued = Job::None;
pim::ui::SampleSpec queuedSpec;
unsigned long queuedAt = 0;
constexpr unsigned long kQueueTimeoutMs = 10000;

Result queue(const Job job, const pim::ui::SampleSpec& spec) {
  if (!storeReady()) return Result::Done;
  if (queued != Job::None) {
    logSerial.printf("PIMSAMPLE_ERR one is already waiting\n");
    return Result::Done;
  }
  queued = job;
  queuedSpec = spec;
  queuedAt = millis();
  return Result::QueueAndGoHome;
}

}  // namespace

Result runCommand(const char* command) {
  if (std::strcmp(command, "PIMSTATS") == 0) {
    if (!PIM_SERVICE.isOpen()) {
      logSerial.printf("PIMSTATS store not open\n");
      return Result::Done;
    }
    logSerial.printf("PIMSTATS");
    printState(PIM_SERVICE.store());
    return Result::Done;
  }
  if (std::strncmp(command, "PIMAUTOSYNC ", 12) == 0) {
    // Settings > Sync > Automatic sync, until its screen (task 11.3).
    unsigned mode = 0;
    unsigned minutes = 0;
    const int read = std::sscanf(command + 12, "%u %u", &mode, &minutes);
    pim::ui::SyncSettings sync = PIM_SERVICE.settings().sync;
    if (read >= 1) sync.mode = static_cast<uint8_t>(mode);
    if (read >= 2) sync.intervalMinutes = static_cast<uint8_t>(minutes);
    const bool valid = read >= 1 && mode <= 3 && (read < 2 || minutes == 15 || minutes == 30 || minutes == 60);
    if (!valid || !PIM_SERVICE.setSync(sync)) {
      logSerial.printf("PIMAUTOSYNC_ERR\n");
    } else {
      logSerial.printf("PIMAUTOSYNC_OK mode %u interval %u\n", static_cast<unsigned>(sync.mode),
                       static_cast<unsigned>(sync.intervalMinutes));
    }
    return Result::Done;
  }
  if (std::strncmp(command, "PIMSAMPLE", 9) != 0 || (command[9] != ' ' && command[9] != '\0')) {
    return Result::NotMine;
  }
  const char* args = command + 9;
  while (*args == ' ') ++args;
  pim::ui::SampleSpec spec;
  if (std::strcmp(args, "CLEAR") == 0) return queue(Job::Clear, spec);
  if (std::strcmp(args, "COMPACT") == 0) {
    compact();
    return Result::Done;
  }
  if (std::strcmp(args, "JOPLIN") == 0) {
    // The owner's Joplin notes (core-data-model 8.1).
    spec.items = 360;
    spec.notebooks = 112;
    spec.textBytes = 1250 * 1024;
    return queue(Job::Create, spec);
  }
  bool bad = false;
  uint32_t textKb = 0;
  const bool hasItems = readNumber(args, kMaxItems, spec.items, bad);
  if (hasItems && readNumber(args, pim::ui::kSampleMaxNotebooks, spec.notebooks, bad)) {
    readNumber(args, kMaxTextKb, textKb, bad);
  }
  while (*args == ' ') ++args;
  if (bad || !hasItems || spec.items == 0 || *args != '\0' || spec.notebooks > spec.items) {
    logSerial.printf("PIMSAMPLE_ERR use PIMSAMPLE <items 1-%u> [notebooks up to items and %u] [textKB up to %u]\n",
                     static_cast<unsigned>(kMaxItems), static_cast<unsigned>(pim::ui::kSampleMaxNotebooks),
                     static_cast<unsigned>(kMaxTextKb));
    return Result::Done;
  }
  spec.textBytes = textKb * 1024;
  return queue(Job::Create, spec);
}

void runQueued(const bool screenSettled) {
  if (queued == Job::None) return;
  if (!screenSettled) {
    if (millis() - queuedAt < kQueueTimeoutMs) return;
    logSerial.printf("PIMSAMPLE_ERR home screen not reached\n");
    queued = Job::None;
    return;
  }
  const Job job = queued;
  queued = Job::None;
  if (!storeReady()) return;
  if (job == Job::Create) {
    create(queuedSpec);
  } else {
    clear();
  }
}

}  // namespace pim_debug

#endif
