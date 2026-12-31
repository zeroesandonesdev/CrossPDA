#include "PimLinks.h"

#include <algorithm>
#include <cstdio>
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

void forEachAttachment(PimStore& store, const RecordId& note, const AttachmentVisit visit, void* context) {
  PString name;
  uint64_t size = 0;
  for (const RecordId& id : store.attachmentsOf(note)) {
    const ItemSummary* file = store.summary(id);
    if (file == nullptr || !store.fileFields(id, name, size)) continue;
    // The title is the name shown, and the hub can rename it.
    visit(context, id, file->title.empty() ? name : file->title, size);
  }
}

void formatFileSize(const uint64_t bytes, char* out, const size_t size) {
  if (bytes < 1024) {
    snprintf(out, size, "%u B", static_cast<unsigned>(bytes));
    return;
  }
  if (bytes < 1024 * 1024 - 512) {  // else it would round to "1024 KB"
    snprintf(out, size, "%u KB", static_cast<unsigned>((bytes + 512) / 1024));
    return;
  }
  // Tenths of a MB, or of a GB from 1024.0 MB.
  uint64_t tenths = (bytes * 10 + 512 * 1024) / (1024 * 1024);
  const bool giga = tenths >= 10240;
  if (giga) tenths = (bytes * 10 + 512ULL * 1024 * 1024) / (1024ULL * 1024 * 1024);
  const auto shown = static_cast<unsigned>(tenths);
  snprintf(out, size, "%u.%u %s", shown / 10, shown % 10, giga ? "GB" : "MB");
}

bool hasAttachedLinks(const PimStore& store, const RecordId& id) {
  for (const PimStore::LinkView& link : store.linksOf(id)) {
    if (link.type == LinkType::Attached) return true;
  }
  return false;
}

namespace {

// The items `id` is already attached to, either way, and the members that
// link in to it when it is a project (pim-projects D11); sorted.
PVector<RecordId> attachedTo(const PimStore& store, const RecordId& id) {
  PVector<RecordId> linked;
  for (const PimStore::LinkView& link : store.linksOf(id)) {
    const bool member = link.type == LinkType::InProject && !link.outgoing;
    if (link.type == LinkType::Attached || member) linked.push_back(link.other);
  }
  std::sort(linked.begin(), linked.end());
  return linked;
}

// Not trashed, not `id` itself, with a role, not a file (pim-projects D7),
// not a project or file when `id` is a project, and not in the sorted `linked`.
bool canLink(const ItemSummary& summary, const RecordId& id, const bool toProject, const PVector<RecordId>& linked) {
  const uint8_t refused = toProject ? kNoNotebookRoles : static_cast<uint8_t>(kRoleFile);
  return !summary.is(ItemSummary::kTrashed) && summary.id != id && summary.roles != 0 && !(summary.roles & refused) &&
         !std::binary_search(linked.begin(), linked.end(), summary.id);
}

bool isProject(const PimStore& store, const RecordId& id) {
  const ItemSummary* s = store.summary(id);
  return s != nullptr && s->has(kRoleProject);
}

}  // namespace

PVector<RecordId> linkableMatches(PimStore& store, const RecordId& id, const PString& query, const uint8_t roles,
                                  const size_t limit, const bool leaveOutLinked) {
  const PVector<RecordId> linked = leaveOutLinked ? attachedTo(store, id) : PVector<RecordId>();
  const bool toProject = isProject(store, id);
  PVector<RecordId> items;
  for (const PimStore::SearchHit& hit : store.search(query)) {
    if (items.size() >= limit) break;
    const ItemSummary* summary = store.summary(hit.item);
    if (summary && (roles == 0 || (summary->roles & roles)) && canLink(*summary, id, toProject, linked)) {
      items.push_back(hit.item);
    }
  }
  return items;
}

PVector<RecordId> linkableItems(const PimStore& store, const RecordId& id, const uint8_t roles, const size_t limit,
                                const bool leaveOutLinked) {
  const PVector<RecordId> linked = leaveOutLinked ? attachedTo(store, id) : PVector<RecordId>();
  const bool toProject = isProject(store, id);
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
    if (limit == 0 || !canLink(summary, id, toProject, linked)) return;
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

bool unlinkItems(PimStore& store, const RecordId& a, const RecordId& b) {
  bool found = false;
  bool ok = true;
  for (const PimStore::LinkView& link : store.linksOf(a)) {
    if (link.type != LinkType::Attached || link.other != b) continue;
    found = true;
    if (!store.removeLink(link.link)) ok = false;
  }
  return found && ok;
}

}  // namespace pim::ui
