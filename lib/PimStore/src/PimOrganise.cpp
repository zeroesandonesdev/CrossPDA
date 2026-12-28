// Notebooks, links, subtasks and tags (spec pim-organisation, pim-links;
// design D5, D6).
#include <algorithm>
#include <cstdint>

#include "PimStore.h"

namespace pim {

namespace {

constexpr int64_t kGap = 1024;  // room to place an entry between two others

// Places `moving` just before `before` in `order` (sorted, without `moving`),
// or last if `before` is all zeros. `set(id, position)` writes a position;
// when there is no room, every entry is spaced out again first.
template <typename Get, typename Set>
bool placeBefore(const PVector<RecordId>& order, const RecordId& moving, const RecordId& before, Get get, Set set) {
  auto at = isZeroId(before) ? order.end() : std::find(order.begin(), order.end(), before);
  if (!isZeroId(before) && at == order.end()) return false;
  const size_t k = static_cast<size_t>(at - order.begin());
  int64_t low = k == 0 ? 0 : get(order[k - 1]);
  int64_t high = k == order.size() ? (low < INT64_MAX - 2 * kGap ? low + 2 * kGap : low) : get(order[k]);
  // Unsigned difference: damaged positions may be far apart or out of order.
  auto room = [&] { return high > low && static_cast<uint64_t>(high) - static_cast<uint64_t>(low) >= 2; };
  if (!room()) {
    for (size_t i = 0; i < order.size(); ++i) {
      if (!set(order[i], static_cast<int64_t>(i + 1) * kGap)) return false;
    }
    low = static_cast<int64_t>(k) * kGap;
    high = low + (k == order.size() ? 2 * kGap : kGap);
  }
  return set(moving, low + static_cast<int64_t>((static_cast<uint64_t>(high) - static_cast<uint64_t>(low)) / 2));
}

void removeId(PVector<RecordId>& list, const RecordId& id) {
  list.erase(std::remove(list.begin(), list.end(), id), list.end());
}

bool knownLinkType(uint8_t type) { return type >= 1 && type <= 6; }

constexpr uint8_t kMemberRoles = kRoleNote | kRoleTask | kRoleEvent | kRoleContact;

bool canBeMember(const ItemSummary& s) { return (s.roles & kMemberRoles) != 0 && (s.roles & kNoNotebookRoles) == 0; }

}  // namespace

// --- Notebooks ---

const Notebook* PimStore::notebook(const RecordId& id) const {
  auto it = notebooks.find(id);
  return it == notebooks.end() ? nullptr : &it->second;
}

RecordId PimStore::notebookOf(const ItemSummary& item) const { return notebookOf(item, defaultNotebook()); }

RecordId PimStore::notebookOf(const ItemSummary& item, const RecordId& fallback) const {
  if ((item.roles & kNoNotebookRoles) != 0) return RecordId{};
  return notebooks.count(item.notebook) != 0 ? item.notebook : fallback;
}

bool PimStore::ensureDefaultNotebook(const PString& inboxName) {
  if (notebook(defaultNotebook()) != nullptr) return true;
  if (!writable()) return false;
  // A cut while a new store was set up can leave a notebook but no default.
  const PVector<RecordId> top = childNotebooks(RecordId{});
  RecordId chosen = top.empty() ? RecordId{} : top.front();
  if (top.empty() && !createNotebook(inboxName, RecordId{}, chosen)) return false;
  return setDefaultNotebook(chosen);
}

bool PimStore::writeNotebook(const Notebook& nb) {
  Entry entry;
  if (!encodeNotebook(nb, entry) || !appendRecord(entry)) return false;
  notebooks[nb.id] = nb;
  return true;
}

PVector<RecordId> PimStore::childNotebooks(const RecordId& parent) const {
  PVector<const Notebook*> children;
  for (const auto& entry : notebooks) {
    const Notebook& nb = entry.second;
    // A notebook whose parent is missing shows at the top level.
    const RecordId shownParent = notebooks.count(nb.parent) != 0 ? nb.parent : RecordId{};
    if (shownParent == parent) children.push_back(&nb);
  }
  std::sort(children.begin(), children.end(), [](const Notebook* a, const Notebook* b) {
    if (a->position != b->position) return a->position < b->position;
    return a->name != b->name ? a->name < b->name : a->id < b->id;
  });
  PVector<RecordId> out;
  for (const Notebook* nb : children) out.push_back(nb->id);
  return out;
}

PVector<RecordId> PimStore::notebookPath(const RecordId& id) const {
  PVector<RecordId> path;
  const Notebook* nb = notebook(id);
  // Stops at a repeat, so a loop from synced moves can't run forever.
  while (nb != nullptr && std::find(path.begin(), path.end(), nb->id) == path.end()) {
    path.push_back(nb->id);
    nb = notebook(nb->parent);
  }
  std::reverse(path.begin(), path.end());
  return path;
}

bool PimStore::createNotebook(const PString& name, const RecordId& parent, RecordId& outId) {
  if (!writable() || (!isZeroId(parent) && notebook(parent) == nullptr)) return false;
  Notebook nb;
  nb.id = newRecordId(random);
  nb.name = name;
  nb.parent = parent;
  const PVector<RecordId> siblings = childNotebooks(parent);
  const bool ok = placeBefore(
      siblings, nb.id, RecordId{}, [&](const RecordId& id) { return notebook(id)->position; },
      [&](const RecordId& id, int64_t position) {
        if (id != nb.id) return false;  // placing last never respaces
        nb.position = position;
        return writeNotebook(nb);
      });
  if (ok) {
    outId = nb.id;
    if (notebookNamed) notebookNamed(PString(), name);
  }
  return ok;
}

bool PimStore::renameNotebook(const RecordId& id, const PString& name) {
  const Notebook* nb = notebook(id);
  if (nb == nullptr) return false;
  Notebook renamed = *nb;
  const PString before = nb->name;  // writeNotebook() replaces *nb
  renamed.name = name;
  if (!writeNotebook(renamed)) return false;
  if (notebookNamed) notebookNamed(before, name);
  return true;
}

bool PimStore::moveNotebook(const RecordId& id, const RecordId& parent, const RecordId& before) {
  if (notebook(id) == nullptr || id == parent || id == before) return false;
  if (!isZeroId(parent)) {
    if (notebook(parent) == nullptr) return false;
    const PVector<RecordId> above = notebookPath(parent);
    if (std::find(above.begin(), above.end(), id) != above.end()) return false;  // would be its own ancestor
  }
  PVector<RecordId> siblings = childNotebooks(parent);
  removeId(siblings, id);
  return placeBefore(
      siblings, id, before, [&](const RecordId& other) { return notebook(other)->position; },
      [&](const RecordId& other, int64_t position) {
        Notebook nb = *notebook(other);
        nb.position = position;
        if (other == id) nb.parent = parent;
        return writeNotebook(nb);
      });
}

bool PimStore::deleteNotebook(const RecordId& id) {
  if (notebook(id) == nullptr || id == defaultNotebook()) return false;
  if (!childNotebooks(id).empty() || !itemsInNotebook(id, 0xFF, true, Hidden::Include).empty()) return false;
  if (!deleteRecord(kTypeNotebook, id)) return false;
  notebooks.erase(id);
  return true;
}

PVector<RecordId> PimStore::itemsInNotebook(const RecordId& id, uint8_t roleMask, bool onlyThis,
                                            const Hidden hidden) const {
  PVector<RecordId> wanted;
  wanted.push_back(id);
  for (size_t i = 0; !onlyThis && i < wanted.size(); ++i) {
    for (const RecordId& child : childNotebooks(wanted[i])) {
      // Synced moves can join notebooks in a loop; visit each once.
      if (std::find(wanted.begin(), wanted.end(), child) == wanted.end()) wanted.push_back(child);
    }
  }
  const RecordId fallback = defaultNotebook();
  PVector<RecordId> out;
  forEachItem(
      [&](const ItemSummary& s) {
        if ((s.roles & roleMask) == 0 || (s.roles & kNoNotebookRoles) != 0) return;
        if (std::find(wanted.begin(), wanted.end(), notebookOf(s, fallback)) != wanted.end()) out.push_back(s.id);
      },
      hidden);
  return out;
}

// --- Links ---

void PimStore::rememberLink(const Link& link) {
  forgetLink(link.id);
  links[link.id] = link;
  linksFrom[link.from].push_back(link.id);
  linksTo[link.to].push_back(link.id);
}

void PimStore::forgetLink(const RecordId& id) {
  auto it = links.find(id);
  if (it == links.end()) return;
  for (auto* index : {&linksFrom, &linksTo}) {
    const RecordId& end = index == &linksFrom ? it->second.from : it->second.to;
    auto list = index->find(end);
    if (list == index->end()) continue;
    removeId(list->second, id);
    if (list->second.empty()) index->erase(list);
  }
  links.erase(it);
}

bool PimStore::writeLink(const Link& link) {
  Entry entry;
  if (!encodeLink(link, entry) || !appendRecord(entry)) return false;
  rememberLink(link);
  return true;
}

bool PimStore::deleteLink(const RecordId& id, const RecordId* deletedWith) {
  if (!deleteRecord(kTypeLink, id, deletedWith)) return false;
  forgetLink(id);
  return true;
}

bool PimStore::visible(const RecordId& id, const Hidden hidden) const {
  const ItemSummary* s = summary(id);
  if (s != nullptr) return listed(*s, hidden);
  return tags.count(id) != 0;
}

const Link* PimStore::linkBetween(const RecordId& from, const RecordId& to, LinkType type) const {
  auto list = linksFrom.find(from);
  if (list == linksFrom.end()) return nullptr;
  for (const RecordId& id : list->second) {
    const Link& link = links.at(id);
    if (link.to == to && link.type == static_cast<uint8_t>(type)) return &link;
  }
  return nullptr;
}

bool PimStore::attach(const RecordId& to, const RecordId& attached) {
  if (to == attached || !visible(to, Hidden::Include) || !visible(attached, Hidden::Include) ||
      summary(to) == nullptr || summary(attached) == nullptr) {
    return false;
  }
  // Never two attached links for one pair, in either direction.
  if (linkBetween(to, attached, LinkType::Attached) != nullptr ||
      linkBetween(attached, to, LinkType::Attached) != nullptr) {
    return true;
  }
  Link link;
  link.id = newRecordId(random);
  link.from = to;
  link.to = attached;
  link.type = static_cast<uint8_t>(LinkType::Attached);
  return writeLink(link);
}

bool PimStore::removeLink(const RecordId& link) { return links.count(link) != 0 && deleteLink(link); }

PVector<PimStore::LinkView> PimStore::linksOf(const RecordId& id) const {
  PVector<LinkView> out;
  for (const bool outgoing : {true, false}) {
    const auto& index = outgoing ? linksFrom : linksTo;
    auto list = index.find(id);
    if (list == index.end()) continue;
    for (const RecordId& linkId : list->second) {
      const Link& link = links.at(linkId);
      const RecordId& other = outgoing ? link.to : link.from;
      if (!knownLinkType(link.type) || !visible(other)) continue;
      out.push_back(LinkView{linkId, other, static_cast<LinkType>(link.type), outgoing, link.originalDate});
    }
  }
  return out;
}

bool PimStore::hasAttached(const RecordId& id) const {
  for (const bool outgoing : {true, false}) {
    const auto& index = outgoing ? linksFrom : linksTo;
    auto list = index.find(id);
    if (list == index.end()) continue;
    for (const RecordId& linkId : list->second) {
      const Link& link = links.at(linkId);
      if (link.type == static_cast<uint8_t>(LinkType::Attached) && visible(outgoing ? link.to : link.from)) return true;
    }
  }
  return false;
}

// --- Subtasks ---

const Link* PimStore::parentLink(const RecordId& child) const {
  auto list = linksFrom.find(child);
  if (list == linksFrom.end()) return nullptr;
  const Link* chosen = nullptr;
  for (const RecordId& id : list->second) {
    const Link& link = links.at(id);
    if (link.type == static_cast<uint8_t>(LinkType::SubtaskOf) && (chosen == nullptr || link.id < chosen->id)) {
      chosen = &link;
    }
  }
  return chosen;
}

RecordId PimStore::parentOf(const RecordId& child) const {
  const Link* link = parentLink(child);
  // A trashed parent's subtasks show as top-level until it is restored.
  return link != nullptr && visible(link->to) ? link->to : RecordId{};
}

PVector<RecordId> PimStore::subtasks(const RecordId& parent, const Hidden hidden) const {
  PVector<const Link*> children;
  auto list = linksTo.find(parent);
  if (list != linksTo.end()) {
    for (const RecordId& id : list->second) {
      const Link& link = links.at(id);
      // Only the child's chosen parent link counts, and only items are tasks.
      if (link.type == static_cast<uint8_t>(LinkType::SubtaskOf) && summary(link.from) != nullptr &&
          visible(link.from, hidden) && parentLink(link.from) == &link) {
        children.push_back(&link);
      }
    }
  }
  std::sort(children.begin(), children.end(), [](const Link* a, const Link* b) {
    return a->position != b->position ? a->position < b->position : a->from < b->from;
  });
  PVector<RecordId> out;
  for (const Link* link : children) out.push_back(link->from);
  return out;
}

PimStore::Progress PimStore::progress(const RecordId& parent) const {
  Progress p;
  for (const RecordId& child : subtasks(parent)) {
    ++p.subtasks;
    if (summary(child)->is(ItemSummary::kDone)) ++p.done;
  }
  return p;
}

bool PimStore::addSubtask(const RecordId& parent, const RecordId& child, const RecordId& before) {
  const ItemSummary* p = summary(parent);
  const ItemSummary* c = summary(child);
  if (p == nullptr || c == nullptr || parent == child || !p->has(kRoleTask) || !c->has(kRoleTask) ||
      p->is(ItemSummary::kTrashed) || c->is(ItemSummary::kTrashed)) {
    return false;
  }
  // Refuse a cycle: `child` must not be above `parent`.
  RecordId up = parent;
  for (size_t steps = 0; steps <= links.size(); ++steps) {
    const Link* link = parentLink(up);
    if (link == nullptr) break;
    if (link->to == child) return false;
    up = link->to;
  }
  const Link* existing = parentLink(child);
  Link moved;
  if (existing != nullptr) {
    moved = *existing;  // keep the link's ID: a subtask has one parent
  } else {
    moved.id = newRecordId(random);
    moved.from = child;
    moved.type = static_cast<uint8_t>(LinkType::SubtaskOf);
  }
  moved.to = parent;
  PVector<RecordId> order = subtasks(parent, Hidden::Include);  // hidden subtasks keep their places
  removeId(order, child);
  return placeBefore(
      order, child, before, [&](const RecordId& other) { return parentLink(other)->position; },
      [&](const RecordId& other, int64_t position) {
        Link link = other == child ? moved : *parentLink(other);
        link.position = position;
        return writeLink(link);
      });
}

bool PimStore::removeFromParent(const RecordId& child) {
  const Link* link = parentLink(child);
  return link != nullptr && deleteLink(link->id);
}

// --- Projects and attachments ---

bool PimStore::addToProject(const RecordId& member, const RecordId& project) {
  const ItemSummary* m = summary(member);
  const ItemSummary* p = summary(project);
  if (m == nullptr || p == nullptr || !canBeMember(*m) || !p->has(kRoleProject) || !visible(member, Hidden::Include) ||
      !visible(project, Hidden::Include)) {
    return false;
  }
  if (linkBetween(member, project, LinkType::InProject) != nullptr) return true;
  Link link;
  link.id = newRecordId(random);
  link.from = member;
  link.to = project;
  link.type = static_cast<uint8_t>(LinkType::InProject);
  return writeLink(link);
}

bool PimStore::removeFromProject(const RecordId& member, const RecordId& project) {
  PVector<RecordId> found;
  auto list = linksFrom.find(member);
  if (list != linksFrom.end()) {
    for (const RecordId& id : list->second) {
      const Link& link = links.at(id);
      if (link.to == project && link.type == static_cast<uint8_t>(LinkType::InProject)) found.push_back(id);
    }
  }
  for (const RecordId& id : found) {
    if (!deleteLink(id)) return false;
  }
  return !found.empty();
}

const Link* PimStore::attachmentLink(const RecordId& file) const {
  auto list = linksFrom.find(file);
  if (list == linksFrom.end()) return nullptr;
  const Link* chosen = nullptr;
  for (const RecordId& id : list->second) {
    const Link& link = links.at(id);
    if (link.type == static_cast<uint8_t>(LinkType::AttachmentOf) && (chosen == nullptr || link.id < chosen->id)) {
      chosen = &link;
    }
  }
  return chosen;
}

bool PimStore::attachFile(const RecordId& file, const RecordId& note) {
  const ItemSummary* f = summary(file);
  const ItemSummary* n = summary(note);
  if (f == nullptr || n == nullptr || file == note || !f->has(kRoleFile) || f->has(kRoleNote) || !n->has(kRoleNote) ||
      !visible(file, Hidden::Include) || !visible(note, Hidden::Include)) {
    return false;
  }
  const Link* existing = attachmentLink(file);
  if (existing != nullptr) return existing->to == note;  // a file has one note
  Link link;
  link.id = newRecordId(random);
  link.from = file;
  link.to = note;
  link.type = static_cast<uint8_t>(LinkType::AttachmentOf);
  return writeLink(link);
}

PVector<RecordId> PimStore::projectsOf(const RecordId& member) const {
  PVector<RecordId> out;
  for (const LinkView& view : linksOf(member)) {
    const ItemSummary* p = summary(view.other);
    if (view.type == LinkType::InProject && view.outgoing && p != nullptr && p->has(kRoleProject) &&
        std::find(out.begin(), out.end(), view.other) == out.end()) {
      out.push_back(view.other);
    }
  }
  return out;
}

PVector<RecordId> PimStore::membersOf(const RecordId& project) const {
  PVector<RecordId> out;
  for (const LinkView& view : linksOf(project)) {
    const ItemSummary* m = summary(view.other);
    if (view.type == LinkType::InProject && !view.outgoing && m != nullptr && canBeMember(*m) &&
        std::find(out.begin(), out.end(), view.other) == out.end()) {
      out.push_back(view.other);
    }
  }
  return out;
}

PVector<RecordId> PimStore::attachmentsOf(const RecordId& note) const {
  PVector<RecordId> out;
  for (const LinkView& view : linksOf(note)) {
    const ItemSummary* f = summary(view.other);
    const Link* chosen = view.type == LinkType::AttachmentOf && !view.outgoing ? attachmentLink(view.other) : nullptr;
    if (chosen != nullptr && chosen->id == view.link && f != nullptr && f->has(kRoleFile)) out.push_back(view.other);
  }
  return out;
}

// --- Tags ---

const Tag* PimStore::tag(const RecordId& id) const {
  auto it = tags.find(id);
  return it == tags.end() ? nullptr : &it->second;
}

RecordId PimStore::findTag(const PString& name) const {
  RecordId found{};
  for (const auto& entry : tags) {
    if (sameNameIgnoringCase(entry.second.name, name) && (isZeroId(found) || entry.first < found)) found = entry.first;
  }
  return found;
}

bool PimStore::tagItem(const RecordId& item, const PString& name) {
  if (!visible(item, Hidden::Include) || summary(item) == nullptr || name.empty()) return false;
  RecordId tagId = findTag(name);
  if (isZeroId(tagId)) {
    Tag created;
    created.id = newRecordId(random);
    created.name = name;
    Entry entry;
    if (!encodeTag(created, entry) || !appendRecord(entry)) return false;
    tagId = created.id;
    tags[tagId] = std::move(created);
  }
  if (linkBetween(item, tagId, LinkType::HasTag) != nullptr) return true;
  Link link;
  link.id = newRecordId(random);
  link.from = item;
  link.to = tagId;
  link.type = static_cast<uint8_t>(LinkType::HasTag);
  return writeLink(link);
}

bool PimStore::untagItem(const RecordId& item, const RecordId& tagId) {
  const Link* link = linkBetween(item, tagId, LinkType::HasTag);
  return link != nullptr && deleteLink(link->id);
}

PVector<RecordId> PimStore::tagsOf(const RecordId& item) const {
  PVector<RecordId> out;
  for (const LinkView& view : linksOf(item)) {
    if (view.type == LinkType::HasTag && view.outgoing && tag(view.other) != nullptr) out.push_back(view.other);
  }
  return out;
}

PVector<RecordId> PimStore::allTags() const {
  PVector<RecordId> out;
  out.reserve(tags.size());
  for (const auto& entry : tags) out.push_back(entry.first);
  return out;
}

PVector<RecordId> PimStore::itemsWithTag(const RecordId& tagId) const {
  PVector<RecordId> out;
  for (const LinkView& view : linksOf(tagId)) {
    if (view.type == LinkType::HasTag && !view.outgoing && summary(view.other) != nullptr) out.push_back(view.other);
  }
  return out;
}

}  // namespace pim
