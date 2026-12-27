#pragma once

#include <atomic>
#include <cstdint>

// The store's lock between the loop task and a sync worker
// (hub-desktop-redesign design D15). The loop task holds it for each loop
// pass; the worker takes it for each store step (SyncHost::storeStep), with
// timed waits, so a stop or a sleep never waits for the loop.
//
// Lock order: store gate, then RenderLock, then the SD card's StorageLock.
// The render task never takes the gate and never reads the store.
namespace pim::sync {

// A recursive mutex: the same task may take it again.
class StoreLock {
 public:
  virtual ~StoreLock() = default;
  // False if not had within `waitMs`.
  virtual bool take(uint32_t waitMs) = 0;
  virtual void give() = 0;
};

class StoreGate {
 public:
  explicit StoreGate(StoreLock& lock) : storeLock(lock) {}
  StoreGate(const StoreGate&) = delete;
  StoreGate& operator=(const StoreGate&) = delete;

  StoreLock& lock() { return storeLock; }

  // Bumped by a restore, an import or a pairing removal: a background
  // session that began before refuses its next store step and ends.
  uint32_t generation() const { return gen.load(); }
  void endBackgroundSessions() { gen.fetch_add(1); }

  // Bumped by the worker after a background session wrote records; the loop
  // task reloads what it keeps from the store when it moves.
  uint32_t changes() const { return changed.load(); }
  void noteChange() { changed.fetch_add(1); }

  // Device edits: the loop task notes a pass that wrote items. The worker
  // reads editCount() at its Hello (under the lock) and, once that session
  // ends Done, marks the edits up to it sent.
  void noteEdit() { edits.fetch_add(1); }
  uint32_t editCount() const { return edits.load(); }
  void markEditsSent(const uint32_t upTo) { editsSent.store(upTo); }
  bool editsPending() const { return edits.load() != editsSent.load(); }

 private:
  StoreLock& storeLock;
  std::atomic<uint32_t> gen{0};
  std::atomic<uint32_t> changed{0};
  std::atomic<uint32_t> edits{0};
  std::atomic<uint32_t> editsSent{0};
};

// Takes the gate for one store step of a sync that began at `generation`:
// waits in slices of `sliceMs`, and gives up (holding nothing) once
// `stop()` is true or the generation has moved on.
template <typename Stop>
bool takeForStep(StoreGate& gate, const uint32_t generation, Stop stop, const uint32_t sliceMs = 50) {
  for (;;) {
    if (stop() || gate.generation() != generation) return false;
    if (gate.lock().take(sliceMs)) break;
  }
  if (gate.generation() != generation || stop()) {
    gate.lock().give();
    return false;
  }
  return true;
}

// Holds the gate while in scope (the loop task's pass, the sleep path).
class GateHold {
 public:
  explicit GateHold(StoreGate& g, const uint32_t waitMs = UINT32_MAX) : gate(g), held(g.lock().take(waitMs)) {}
  ~GateHold() { release(); }
  bool ok() const { return held; }
  void release() {
    if (held) gate.lock().give();
    held = false;
  }
  GateHold(const GateHold&) = delete;
  GateHold& operator=(const GateHold&) = delete;

 private:
  StoreGate& gate;
  bool held;
};

}  // namespace pim::sync
