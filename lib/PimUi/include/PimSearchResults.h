#pragma once
// Global search results (spec pim-navigation "Global search", design D34):
// the store's hits grouped by main role under a heading for each role.

#include <PimStore.h>

#include <cstddef>
#include <cstdint>

namespace pim::ui {

struct SearchRow {
  bool heading = false;  // a role's heading, or an item
  uint8_t role = 0;      // the heading's role, or the item's main role (kRoleProject for a project)
  RecordId id{};         // items only
  PString title;         // items only
};

// The hits of `query` grouped by main role: Notes, Tasks, Events, Contacts,
// Projects (pim-projects D11), with the `first` role's group (0: none) moved
// to the top; with `onlyFirst`, only that group (the Projects list's Search).
// Inside a group the store's order is kept: title matches first, then the
// newest change. Trashed items are left out; at most `limit` items. Each
// item is listed once.
PVector<SearchRow> searchRows(PimStore& store, const PString& query, uint8_t first, size_t limit,
                              bool onlyFirst = false);

}  // namespace pim::ui
