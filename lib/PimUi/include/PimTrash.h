#pragma once

// Deleting and the Trash (spec pim-item-screens "Deleting asks for
// confirmation and names the effect", "Trash screen"; core-data-model
// design D13).
#include <PimStore.h>

namespace pim::ui {

// The role an item is named by, from most to least specific: task, event,
// contact, note. 0 for an item with no role.
uint8_t mainRole(uint8_t roles);

// What deleting an item does to the items attached to it or that it is
// attached to: those links go, the items stay.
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
