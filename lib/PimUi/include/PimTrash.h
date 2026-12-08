#pragma once

// Deleting and the Trash (spec pim-item-screens "Deleting asks for
// confirmation and names the effect", "Trash screen"; core-data-model
// design D13).
#include <PimLinks.h>
#include <PimStore.h>

namespace pim::ui {

// What deleting an item does to its linkedItems(): those links go, the
// items stay.
struct DeleteEffect {
  uint32_t linked = 0;  // items that lose their link to it
  uint8_t role = 0;     // their shared main role, or 0 if they differ
};
DeleteEffect deleteEffect(const PimStore& store, const RecordId& id);

// A title short enough for a confirmation, so the sentences after it still
// fit: at most `maxBytes`, cut between characters and ended with "...".
void shortTitle(const char* title, char* out, size_t size, size_t maxBytes);

// Trashed items, newest deletion first (unknown times last).
PVector<RecordId> trashNewestFirst(const PimStore& store);

}  // namespace pim::ui
