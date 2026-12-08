#include "PimList.h"

#include <algorithm>
#include <unordered_map>

namespace pim::ui {

int16_t listRowHeight(const Density density) {
  switch (density) {
    case Density::Small:
      return 48;
    case Density::Large:
      return 80;
    default:
      return 64;
  }
}

uint8_t listRowsPerPage(const Density density, const int16_t contentHeight) {
  return static_cast<uint8_t>(std::max(1, contentHeight / listRowHeight(density)));
}

uint32_t turnListPage(const uint32_t top, const int delta, const uint32_t count, const uint8_t perPage) {
  if (delta < 0) return top >= perPage ? top - perPage : 0;
  return top + perPage < count ? top + perPage : top;
}

uint32_t listPageTop(const uint32_t index, const uint8_t perPage) { return index / perPage * perPage; }

namespace {

// Notebook -> position in tree order, in PSRAM like the store's maps.
using TreeOrder = std::unordered_map<RecordId, uint32_t, RecordIdHash, std::equal_to<RecordId>,
                                     PsramAllocator<std::pair<const RecordId, uint32_t>>>;

void addTree(const PimStore& store, const RecordId& notebook, TreeOrder& order) {
  for (const RecordId& child : store.childNotebooks(notebook)) {
    // A synced loop of parents must not recurse forever.
    if (order.emplace(child, static_cast<uint32_t>(order.size())).second) addTree(store, child, order);
  }
}

}  // namespace

PVector<OrderedNote> notesUnder(const PimStore& store, const RecordId& root) {
  TreeOrder order;
  if (root != RecordId{}) order.emplace(root, 0);
  addTree(store, root, order);
  struct Found {
    const ItemSummary* note;
    RecordId notebook;
    uint32_t treeIndex;
  };
  PVector<Found> found;
  found.reserve(store.itemCount());
  // Private notes are listed: the PIN that hides them comes with task 11.1.
  store.forEachItem([&](const ItemSummary& item) {
    if (!item.has(kRoleNote)) return;
    const RecordId notebook = store.notebookOf(item);
    const auto at = order.find(notebook);
    if (at != order.end()) found.push_back({&item, notebook, at->second});
  });
  // Within a notebook, the order notesInNotebook() gives.
  std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
    if (a.treeIndex != b.treeIndex) return a.treeIndex < b.treeIndex;
    if (a.note->notePosition != b.note->notePosition) return a.note->notePosition < b.note->notePosition;
    return a.note->created != b.note->created ? a.note->created < b.note->created : a.note->id < b.note->id;
  });
  PVector<OrderedNote> out;
  out.reserve(found.size());
  for (const Found& f : found) out.push_back({f.note->id, f.notebook});
  return out;
}

bool noteMoveTarget(const PVector<OrderedNote>& notes, const size_t index, const NoteMove move, RecordId& before) {
  if (index >= notes.size()) return false;
  const RecordId& notebook = notes[index].notebook;
  auto sameNotebook = [&](const size_t i) { return notes[i].notebook == notebook; };
  if (move == NoteMove::Down) {
    size_t next = index + 1;
    while (next < notes.size() && !sameNotebook(next)) ++next;
    if (next >= notes.size()) return false;  // last in its notebook
    size_t after = next + 1;
    while (after < notes.size() && !sameNotebook(after)) ++after;
    before = after < notes.size() ? notes[after].id : RecordId{};
    return true;
  }
  size_t target = index;
  for (size_t i = index; i-- > 0;) {
    if (!sameNotebook(i)) continue;
    target = i;
    if (move == NoteMove::Up) break;
  }
  if (target == index) return false;  // first in its notebook
  before = notes[target].id;
  return true;
}

}  // namespace pim::ui
