#pragma once

// Organiser lists (design D1): row heights by density, paging, and the
// Notes list's manual order (spec pim-item-screens "Notes list in Memo
// style"). The screens in src/activities/pim draw the rows.
#include <PimStore.h>

#include <cstddef>
#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

// Spec pim-appearance "Density is a user setting": 48, 64 or 80 px rows.
int16_t listRowHeight(Density density);
// Whole rows that fit in `contentHeight`, at least 1.
uint8_t listRowsPerPage(Density density, int16_t contentHeight);
// The first row of the page `delta` pages from the one starting at `top`,
// or `top` if there is no such page.
uint32_t turnListPage(uint32_t top, int delta, uint32_t count, uint8_t perPage);
// The first row of the page holding `index`.
uint32_t listPageTop(uint32_t index, uint8_t perPage);

// A note in a list, with its notebook: notes move only within their notebook.
struct OrderedNote {
  RecordId id{};
  RecordId notebook{};
};

// The notes in `root` and every notebook below it (all zeros = every
// notebook), in notebook tree order, then each notebook's manual order.
PVector<OrderedNote> notesUnder(const PimStore& store, const RecordId& root);

enum class NoteMove : uint8_t { Up, Down, ToTop };

// For moving notes[index]: the note to put it before (PimStore::moveNoteBefore),
// all zeros for the end of its notebook. False if it can't move that way.
bool noteMoveTarget(const PVector<OrderedNote>& notes, size_t index, NoteMove move, RecordId& before);

}  // namespace pim::ui
