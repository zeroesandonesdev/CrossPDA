#pragma once

// Linked items on record views (spec pim-item-screens "Linked items are on
// the view, never in a menu", "Attaching an existing note").
#include <PimStore.h>

namespace pim::ui {

// The role an item is named by, from most to least specific: task, event,
// contact, note. 0 for an item with no role.
uint8_t mainRole(uint8_t roles);

struct LinkedItem {
  RecordId id{};
  uint8_t role = 0;  // mainRole() of the item
};

// The items attached to `id` or that it is attached to, trashed ones left
// out (and the item itself, should sync link it to itself), grouped by main role (task, event, contact, note) and then by title.
// Subtasks and tags are not "linked items": they are shown on their own.
PVector<LinkedItem> linkedItems(const PimStore& store, const RecordId& id);

// Notes that can be attached to `id`: not trashed, not `id` itself and not
// already linked to it, most recently changed first, at most `limit`.
PVector<RecordId> attachableNotes(const PimStore& store, const RecordId& id, size_t limit);

}  // namespace pim::ui
