#pragma once

#if CROSSPDA_PIM && defined(CROSSPOINT_SERIAL_TEST_HOOKS)

#include <cstdint>

// Serial commands for device measurements (pim-apps-ui 15.3,
// core-data-model 8.1); only in builds with the serial test hooks:
//   CMD:PIMSAMPLE <items> [notebooks] [textKB]  add sample data, then reopen
//   CMD:PIMSAMPLE JOPLIN                        360 items, 112 notebooks, 1.25 MB
//   CMD:PIMSAMPLE CLEAR                         delete the sample data, then reopen
//   CMD:PIMSAMPLE COMPACT                       compact the store now
//   CMD:PIMSTATS                                items, log size, memory
//   CMD:PIMAUTOSYNC <mode 0-3> [15|30|60]       automatic sync (PimSettings.h area 14)
// Each prints one PIMSAMPLE_OK / PIMSTATS / PIMAUTOSYNC_OK line, or an _ERR one.
namespace pim_debug {

enum class Result : uint8_t {
  NotMine,         // not one of these commands
  Done,            // run, or refused
  QueueAndGoHome,  // the caller shows Home; runQueued() then runs it
};

// `command` is the text after "CMD:". Loop task, which owns the store. A
// create or clear reopens the store, so it waits until the caller has
// replaced every screen (and the history) with Home: none keeps what the
// old store gave, nor names a deleted item.
Result runCommand(const char* command);

// Call on each loop pass before the screens run: runs a queued create or
// clear once `screenSettled` (no screen change pending); gives up after
// 10 s.
void runQueued(bool screenSettled);

}  // namespace pim_debug

#endif
