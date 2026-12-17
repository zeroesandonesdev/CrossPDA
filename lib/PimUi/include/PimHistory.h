#pragma once

// Screen history for organiser screens (spec pim-navigation, design D4).
// The app strip resets it to Home then the app, links push, Back pops. Each
// entry keeps only what a screen needs to rebuild itself from the store.
// State that doesn't fit an entry (a search query) stays with its screen.
#include <PimEntry.h>

#include <cassert>
#include <cstddef>
#include <cstdint>

#include "PimFrameLayout.h"

namespace pim::ui {

// Where a screen was scrolled to: the first visible item, or a time (a
// timeline position, design D9, or a calendar view's date) with an item to
// break ties.
struct ScrollAnchor {
  RecordId item{};
  int64_t time = 0;
};

struct HistoryEntry {
  uint8_t screen = 0;  // screen or view kind; values belong to src/activities/pim
  AppSlot app = AppSlot::Today;
  RecordId item{};  // the screen's subject: the item shown, or a list's notebook
  ScrollAnchor anchor;
};

class ScreenHistory {
 public:
  static constexpr size_t kMaxDepth = 16;

  // Strip slot: the Launcher (home), then the app's screen; pass app = nullptr
  // for the Launcher alone. Call this before anything else, so the bottom entry is home.
  void resetTo(const HistoryEntry& home, const HistoryEntry* app);
  // Opening a link. Above kMaxDepth the oldest entry after Home is dropped.
  void push(const HistoryEntry& entry);
  // Back: false when only Home (or nothing) is left, and nothing changes.
  bool pop();
  // Call before leaving a screen, so Back returns to the same place.
  void setAnchor(const ScrollAnchor& anchor);

  bool empty() const { return count == 0; }
  size_t size() const { return count; }
  // The current screen; check empty() first.
  const HistoryEntry& top() const {
    assert(count > 0);
    return entries[count - 1];
  }
  const HistoryEntry& at(size_t index) const {
    assert(index < count);
    return entries[index];
  }

 private:
  HistoryEntry entries[kMaxDepth];
  size_t count = 0;
};

// Leaving a book or a CrossPoint screen opened from the organiser, by any
// way out (the reader's Home key included), returns to the screen kind
// `marked` recorded when it was opened, if the history still ends there.
// 0: nothing marked.
bool returnsToMarked(uint8_t marked, const ScreenHistory& history);

}  // namespace pim::ui
