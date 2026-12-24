#pragma once

// Sample data for device measurements (pim-apps-ui 15.3, core-data-model
// 8.1): a mix of notes, tasks, events and contacts in nested notebooks,
// made the same way each time. Only the debug serial command uses it.
#include <PimStore.h>

#include <cstdint>
#include <functional>

namespace pim::ui {

// Every sample item carries this source reference (source kind Other), and
// every sample notebook sits under a top-level notebook of this name.
constexpr const char* kSampleReference = "crosspda-debug-sample";
constexpr const char* kSampleRootName = "Sample data";
// One body is at most this long.
constexpr uint32_t kSampleMaxBody = 32 * 1024;
// Notebooks below the root, at most; never more than the items either.
constexpr uint32_t kSampleMaxNotebooks = 5000;

struct SampleSpec {
  uint32_t items = 0;
  uint32_t notebooks = 0;  // below the root; 0: one per 30 items
  uint32_t textBytes = 0;  // body text in all; 0: 400 bytes per item
  uint32_t today = 0;      // YYYYMMDD; dates are spread around it
};

struct SampleCounts {
  uint32_t items = 0;
  uint32_t notebooks = 0;
  uint32_t failed = 0;  // saves refused
  uint64_t textBytes = 0;
};

// Called every few items with the number done (0 while making notebooks),
// to feed the watchdog.
using SampleProgress = std::function<void(uint32_t done)>;

// Adds the sample under a new root notebook. Clear the store's save hooks
// first, or the sample's words are learned.
SampleCounts createSampleData(PimStore& store, const SampleSpec& spec, const SampleProgress& progress);

// Deletes, for good, the items in the sample notebooks that carry
// kSampleReference, then the sample notebooks left empty. Anything else
// there (the user's own items) is kept, with its notebooks.
struct SampleClearCounts {
  uint32_t items = 0;
  uint32_t notebooks = 0;
  uint32_t kept = 0;  // items in a sample notebook that aren't sample data
  uint32_t failed = 0;
};
SampleClearCounts clearSampleData(PimStore& store, const SampleProgress& progress);

}  // namespace pim::ui
