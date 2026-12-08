#include "PimLinks.h"

#include <algorithm>
#include <cstring>

namespace pim::ui {

namespace {

constexpr uint8_t kRoleOrder[] = {kRoleTask, kRoleEvent, kRoleContact, kRoleNote};

// The order mainRole() uses: task, event, contact, note.
int roleRank(const uint8_t role) {
  for (int rank = 0; rank < 4; ++rank) {
    if (kRoleOrder[rank] == role) return rank;
  }
  return 4;
}

}  // namespace

uint8_t mainRole(const uint8_t roles) {
  for (const uint8_t role : kRoleOrder) {
    if (roles & role) return role;
  }
  return 0;
}

PVector<LinkedItem> linkedItems(const PimStore& store, const RecordId& id) {
  PVector<LinkedItem> items;
  for (const PimStore::LinkView& link : store.linksOf(id)) {
    if (link.type != LinkType::Attached || link.other == id) continue;
    const ItemSummary* other = store.summary(link.other);
    if (!other || other->is(ItemSummary::kTrashed)) continue;
    // Two links between the same pair (one each way, from sync) show once.
    if (std::any_of(items.begin(), items.end(), [&](const LinkedItem& item) { return item.id == link.other; })) {
      continue;
    }
    items.push_back(LinkedItem{link.other, mainRole(other->roles)});
  }
  std::sort(items.begin(), items.end(), [&store](const LinkedItem& a, const LinkedItem& b) {
    if (a.role != b.role) return roleRank(a.role) < roleRank(b.role);
    const int order = strcmp(store.summary(a.id)->title.c_str(), store.summary(b.id)->title.c_str());
    return order != 0 ? order < 0 : a.id < b.id;
  });
  return items;
}

PVector<RecordId> attachableNotes(const PimStore& store, const RecordId& id, const size_t limit) {
  PVector<RecordId> linked;
  for (const PimStore::LinkView& link : store.linksOf(id)) {
    if (link.type == LinkType::Attached) linked.push_back(link.other);
  }
  // The newest `limit` kept in order as the items go by: one pass, no copy of the store.
  struct Candidate {
    RecordId id;
    int64_t changed;
  };
  PVector<Candidate> newest;
  newest.reserve(limit + 1);
  const auto newer = [](const Candidate& a, const Candidate& b) {
    return a.changed != b.changed ? a.changed > b.changed : a.id < b.id;
  };
  store.forEachItem([&](const ItemSummary& summary) {
    if (limit == 0 || !(summary.roles & kRoleNote) || summary.is(ItemSummary::kTrashed) || summary.id == id) return;
    if (std::find(linked.begin(), linked.end(), summary.id) != linked.end()) return;
    const Candidate candidate{summary.id, summary.changed};
    if (newest.size() == limit && !newer(candidate, newest.back())) return;
    newest.insert(std::upper_bound(newest.begin(), newest.end(), candidate, newer), candidate);
    if (newest.size() > limit) newest.pop_back();
  });
  PVector<RecordId> notes;
  notes.reserve(newest.size());
  for (const Candidate& candidate : newest) notes.push_back(candidate.id);
  return notes;
}

}  // namespace pim::ui
