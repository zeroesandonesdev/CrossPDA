#include "PimNotebookPicker.h"

#include <algorithm>
#include <cctype>

namespace pim::ui {

namespace {

bool isZero(const RecordId& id) { return id == RecordId{}; }

PickerRow notebookRow(const PimStore& store, const RecordId& id, const PickerRowKind kind) {
  PickerRow row;
  row.kind = kind;
  row.id = id;
  if (const Notebook* notebook = store.notebook(id)) row.name = notebook->name;
  row.hasChildren = !store.childNotebooks(id).empty();
  return row;
}

PickerRow headingRow(const PickerHeading heading) {
  PickerRow row;
  row.kind = PickerRowKind::Heading;
  row.heading = heading;
  return row;
}

void addShortcuts(PVector<PickerRow>& rows, const PimStore& store, const PVector<RecordId>& ids,
                  const PickerHeading heading) {
  bool headed = false;
  for (const RecordId& id : ids) {
    if (!store.notebook(id)) continue;
    if (!headed) rows.push_back(headingRow(heading));
    headed = true;
    rows.push_back(notebookRow(store, id, PickerRowKind::Shortcut));
  }
}

}  // namespace

void notePickedNotebook(PVector<RecordId>& recent, const RecordId& id) {
  if (isZero(id)) return;
  recent.erase(std::remove(recent.begin(), recent.end(), id), recent.end());
  recent.insert(recent.begin(), id);
  if (recent.size() > kMaxRecentNotebooks) recent.resize(kMaxRecentNotebooks);
}

bool togglePinnedNotebook(PVector<RecordId>& pinned, const RecordId& id) {
  const auto found = std::find(pinned.begin(), pinned.end(), id);
  if (found != pinned.end()) {
    pinned.erase(found);
    return true;
  }
  if (isZero(id) || pinned.size() >= kMaxPinnedNotebooks) return false;
  pinned.push_back(id);
  return true;
}

bool dropMissingNotebooks(PVector<RecordId>& ids, const PimStore& store) {
  const size_t before = ids.size();
  ids.erase(std::remove_if(ids.begin(), ids.end(), [&](const RecordId& id) { return !store.notebook(id); }), ids.end());
  return ids.size() != before;
}

RecordId newItemNotebook(const RecordId& shown, const PimStore& store) {
  return !isZero(shown) && store.notebook(shown) ? shown : store.defaultNotebook();
}

RecordId notebookNamed(const PimStore& store, const PString& name) {
  const auto same = [&name](const PString& other) {
    if (other.size() != name.size()) return false;
    for (size_t i = 0; i < name.size(); ++i) {
      if (std::tolower(static_cast<unsigned char>(other[i])) != std::tolower(static_cast<unsigned char>(name[i])))
        return false;
    }
    return true;
  };
  // Breadth first, so a top-level notebook wins; no notebook is visited twice.
  PVector<RecordId> queue = store.childNotebooks(RecordId{});
  for (size_t i = 0; i < queue.size(); ++i) {
    const Notebook* book = store.notebook(queue[i]);
    if (book && same(book->name)) return queue[i];
    for (const RecordId& child : store.childNotebooks(queue[i])) {
      if (std::find(queue.begin(), queue.end(), child) == queue.end()) queue.push_back(child);
    }
  }
  return RecordId{};
}

PVector<PickerRow> notebookPickerRows(const PimStore& store, const RecordId& level, const PVector<RecordId>& recent,
                                      const PVector<RecordId>& pinned) {
  PVector<PickerRow> rows;
  if (isZero(level) || !store.notebook(level)) {
    PickerRow all;
    all.kind = PickerRowKind::All;
    rows.push_back(all);
    addShortcuts(rows, store, recent, PickerHeading::Recent);
    addShortcuts(rows, store, pinned, PickerHeading::Pinned);
    rows.push_back(headingRow(PickerHeading::Notebooks));
    for (const RecordId& id : store.childNotebooks(RecordId{}))
      rows.push_back(notebookRow(store, id, PickerRowKind::Notebook));
    return rows;
  }
  const Notebook* here = store.notebook(level);
  PickerRow up;
  up.kind = PickerRowKind::Up;
  up.id = here->parent;
  if (const Notebook* parent = store.notebook(here->parent)) up.name = parent->name;
  rows.push_back(up);
  rows.push_back(notebookRow(store, level, PickerRowKind::AllIn));
  for (const RecordId& id : store.childNotebooks(level))
    rows.push_back(notebookRow(store, id, PickerRowKind::Notebook));
  return rows;
}

}  // namespace pim::ui
