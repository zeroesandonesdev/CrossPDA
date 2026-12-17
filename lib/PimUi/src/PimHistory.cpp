#include "PimHistory.h"

#include <cassert>

namespace pim::ui {

void ScreenHistory::resetTo(const HistoryEntry& home, const HistoryEntry* app) {
  entries[0] = home;
  count = 1;
  if (app) entries[count++] = *app;
}

void ScreenHistory::push(const HistoryEntry& entry) {
  assert(count > 0);  // resetTo() first, so Home is at the bottom
  if (count == kMaxDepth) {
    // Keep Home at the bottom; drop the oldest screen above it.
    for (size_t i = 1; i + 1 < count; ++i) entries[i] = entries[i + 1];
    --count;
  }
  entries[count++] = entry;
}

bool ScreenHistory::pop() {
  if (count <= 1) return false;
  --count;
  return true;
}

void ScreenHistory::setAnchor(const ScrollAnchor& anchor) {
  if (count > 0) entries[count - 1].anchor = anchor;
}

bool returnsToMarked(const uint8_t marked, const ScreenHistory& history) {
  return marked != 0 && !history.empty() && history.top().screen == marked;
}

}  // namespace pim::ui
