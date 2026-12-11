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

namespace {

// The items `id` is already attached to, either way.
PVector<RecordId> attachedTo(const PimStore& store, const RecordId& id) {
  PVector<RecordId> linked;
  for (const PimStore::LinkView& link : store.linksOf(id)) {
    if (link.type == LinkType::Attached) linked.push_back(link.other);
  }
  return linked;
}

// Not trashed, not `id` itself, with a role and not already linked.
bool canLink(const ItemSummary& summary, const RecordId& id, const PVector<RecordId>& linked) {
  return !summary.is(ItemSummary::kTrashed) && summary.id != id && summary.roles != 0 &&
         std::find(linked.begin(), linked.end(), summary.id) == linked.end();
}

}  // namespace

PVector<RecordId> linkableMatches(PimStore& store, const RecordId& id, const PString& query, const uint8_t roles,
                                  const size_t limit) {
  const PVector<RecordId> linked = attachedTo(store, id);
  PVector<RecordId> items;
  for (const PimStore::SearchHit& hit : store.search(query)) {
    if (items.size() >= limit) break;
    const ItemSummary* summary = store.summary(hit.item);
    if (summary && (roles == 0 || (summary->roles & roles)) && canLink(*summary, id, linked)) {
      items.push_back(hit.item);
    }
  }
  return items;
}

PVector<RecordId> linkableItems(const PimStore& store, const RecordId& id, const uint8_t roles, const size_t limit) {
  const PVector<RecordId> linked = attachedTo(store, id);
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
    if (limit == 0 || !canLink(summary, id, linked)) return;
    if (roles != 0 && !(summary.roles & roles)) return;
    // A done task is left out, unless it is wanted for another role (a note that was a task).
    const uint8_t wanted = roles != 0 ? roles : 0xFF;
    if ((summary.roles & kRoleTask) && summary.is(ItemSummary::kDone) && !(summary.roles & wanted & ~kRoleTask)) {
      return;
    }
    const Candidate candidate{summary.id, summary.changed};
    if (newest.size() == limit && !newer(candidate, newest.back())) return;
    newest.insert(std::upper_bound(newest.begin(), newest.end(), candidate, newer), candidate);
    if (newest.size() > limit) newest.pop_back();
  });
  PVector<RecordId> items;
  items.reserve(newest.size());
  for (const Candidate& candidate : newest) items.push_back(candidate.id);
  return items;
}

size_t linkActions(const uint8_t view, const uint8_t roles, const bool repeats, LinkAction (&out)[kMaxLinkActions]) {
  size_t count = 0;
  const auto add = [&](const LinkAction action) {
    if (count < kMaxLinkActions) out[count++] = action;
  };
  switch (view) {
    case kRoleNote:
      if (!(roles & kRoleTask) && !repeats) add(LinkAction::MakeTask);
      if (!(roles & kRoleEvent) && !repeats) add(LinkAction::Schedule);
      add(LinkAction::AttachToTask);
      add(LinkAction::AttachToEvent);
      add(LinkAction::LinkContact);
      break;
    case kRoleTask:
      if (!(roles & kRoleEvent) && !repeats) add(LinkAction::Schedule);
      add(LinkAction::AddSubtask);
      add(LinkAction::AttachNote);
      add(LinkAction::AddContact);
      add(LinkAction::NewNoteForIt);
      break;
    case kRoleEvent:
      if (!(roles & kRoleTask) && !repeats) add(LinkAction::MakeTask);
      add(LinkAction::AttachNote);
      add(LinkAction::AddContact);
      add(LinkAction::NewNoteForIt);
      break;
    case kRoleContact:
      add(LinkAction::NewNoteAbout);
      add(LinkAction::NewTaskFor);
      add(LinkAction::NewMeetingWith);
      add(LinkAction::LinkExisting);
      break;
    default:
      break;
  }
  return count;
}

}  // namespace pim::ui
