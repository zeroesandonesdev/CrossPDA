#include "PimSearchResults.h"

#include <algorithm>
#include <iterator>

#include "PimLinks.h"

namespace pim::ui {

PVector<SearchRow> searchRows(PimStore& store, const PString& query, const uint8_t first, const size_t limit) {
  const PVector<PimStore::SearchHit> hits = store.search(query);
  uint8_t order[] = {kRoleNote, kRoleTask, kRoleEvent, kRoleContact};
  uint8_t* const at = std::find(std::begin(order), std::end(order), first);
  if (at != std::end(order)) std::rotate(std::begin(order), at, at + 1);  // `first` to the front, the rest in order
  PVector<SearchRow> rows;
  size_t items = 0;
  for (const uint8_t role : order) {
    bool headed = false;
    for (const PimStore::SearchHit& hit : hits) {
      if (items >= limit) break;
      const ItemSummary* summary = store.summary(hit.item);
      if (!summary || summary->is(ItemSummary::kTrashed) || mainRole(summary->roles) != role) continue;
      if (!headed) {
        SearchRow heading;
        heading.heading = true;
        heading.role = role;
        rows.push_back(heading);
        headed = true;
      }
      SearchRow row;
      row.role = role;
      row.id = hit.item;
      row.title = summary->title;
      rows.push_back(row);
      ++items;
    }
  }
  return rows;
}

}  // namespace pim::ui
