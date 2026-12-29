#include "PimSearchResults.h"

#include <algorithm>
#include <iterator>

#include "PimLinks.h"

namespace pim::ui {

namespace {

// mainRole(), or the project role for a project (which has no other role).
uint8_t groupRole(const uint8_t roles) {
  const uint8_t role = mainRole(roles);
  return role != 0 ? role : static_cast<uint8_t>(roles & kRoleProject);
}

}  // namespace

PVector<SearchRow> searchRows(PimStore& store, const PString& query, const uint8_t first, const size_t limit,
                              const bool onlyFirst) {
  const PVector<PimStore::SearchHit> hits = store.search(query);
  uint8_t order[] = {kRoleNote, kRoleTask, kRoleEvent, kRoleContact, kRoleProject};
  // `first` to the front, the rest in order; shifted by hand, as std::rotate
  // here gives GCC 15 a false -Wstringop-overflow warning.
  const auto at = static_cast<size_t>(std::find(std::begin(order), std::end(order), first) - std::begin(order));
  const bool found = at < std::size(order);
  for (size_t i = found ? at : 0; i > 0; --i) order[i] = order[i - 1];
  if (found) order[0] = first;
  const size_t groups = onlyFirst && found ? 1 : std::size(order);
  PVector<SearchRow> rows;
  size_t items = 0;
  for (size_t group = 0; group < groups; ++group) {
    const uint8_t role = order[group];
    bool headed = false;
    for (const PimStore::SearchHit& hit : hits) {
      if (items >= limit) break;
      const ItemSummary* summary = store.summary(hit.item);
      if (!summary || summary->is(ItemSummary::kTrashed) || groupRole(summary->roles) != role) continue;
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
