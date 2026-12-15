#pragma once

// The notebook picker's lists and rows (spec pim-navigation "Notebook picker
// selects the category in every app"). The screen in src/activities/pim
// only draws these rows and routes taps.
#include <PimStore.h>

#include <cstdint>

#include "PimSettings.h"

namespace pim::ui {

// Moves `id` to the front of `recent`, keeping at most kMaxRecentNotebooks.
// All (a zero ID) is not recorded.
void notePickedNotebook(PVector<RecordId>& recent, const RecordId& id);
// Pins `id` at the end, or unpins it. False when it can't be pinned
// because kMaxPinnedNotebooks are pinned already.
bool togglePinnedNotebook(PVector<RecordId>& pinned, const RecordId& id);
// Removes notebooks that no longer exist; true if any was removed.
bool dropMissingNotebooks(PVector<RecordId>& ids, const PimStore& store);
// The notebook new items go into: the one shown, or the default under All.
RecordId newItemNotebook(const RecordId& shown, const PimStore& store);
// Details, Move, New notebook: the notebook named `name` (ASCII case
// ignored), nearest the top level first; all zeros if none.
RecordId notebookNamed(const PimStore& store, const PString& name);

enum class PickerRowKind : uint8_t {
  All,       // every notebook (root level only)
  Heading,   // "Recent", "Pinned" or "Notebooks"; not tappable
  Up,        // back to the parent level
  AllIn,     // the level's own notebook, with everything below it
  Notebook,  // a notebook: opens its level if it has children, else picks it
  Shortcut,  // a recent or pinned notebook: always picks it
};
enum class PickerHeading : uint8_t { Recent, Pinned, Notebooks };

struct PickerRow {
  PickerRowKind kind = PickerRowKind::Notebook;
  PickerHeading heading = PickerHeading::Notebooks;  // for Heading rows
  RecordId id{};                                     // the notebook; for Up, the level to return to
  PString name;                                      // for notebook rows; for Up and AllIn, the level's
  bool hasChildren = false;
};

// The rows of one level. `level` all zeros is the root: All, the recent and
// pinned notebooks (each under a heading, if any), then the top-level tree.
// Other levels: Up, "All in" the level, then its children. Missing recent or
// pinned notebooks are skipped.
PVector<PickerRow> notebookPickerRows(const PimStore& store, const RecordId& level, const PVector<RecordId>& recent,
                                      const PVector<RecordId>& pinned);

}  // namespace pim::ui
