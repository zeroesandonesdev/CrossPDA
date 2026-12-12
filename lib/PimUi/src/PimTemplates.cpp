#include "PimTemplates.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <cctype>

#include "PimEventEdit.h"

namespace pim::ui {

namespace {

bool titleBefore(const PString& a, const PString& b) {
  const size_t n = std::min(a.size(), b.size());
  for (size_t i = 0; i < n; ++i) {
    const int ca = std::tolower(static_cast<unsigned char>(a[i]));
    const int cb = std::tolower(static_cast<unsigned char>(b[i]));
    if (ca != cb) return ca < cb;
  }
  return a.size() < b.size();
}

// Makes one copy of `source` in `use.notebook`, with its tags and attached
// links (not its subtasks). The Items live only in this frame.
bool copyOne(PimStore& store, const RecordId& source, const TemplateUse& use, RecordId& out) {
  Item from;
  if (!store.getItem(source, from) || from.trashedAt) return false;
  Item copy;
  copy.title = from.title;
  copy.body = from.body;
  copy.roles = from.roles;
  copy.priority = from.priority;
  copy.isPrivate = from.isPrivate;  // a private template's copies stay private (owner, 2026-12-11)
  copy.notebook = use.notebook;
  if (from.has(kRoleEvent)) {
    if (use.date == 0) return false;
    copy.allDay = from.allDay;
    copy.startDate = from.startDate;
    copy.endDate = from.endDate;
    copy.startTime = from.startTime;
    copy.endTime = from.endTime;
    setEventDate(copy, use.date);                      // keeps the days it spans
    if (!copy.allDay) setEventStart(copy, use.start);  // keeps a one-day event's length
  }
  if (!store.createItem(copy, &from)) return false;
  out = copy.id;
  for (const RecordId& tag : store.tagsOf(source)) {
    const Tag* named = store.tag(tag);
    if (named) store.tagItem(out, named->name);
  }
  for (const PimStore::LinkView& link : store.linksOf(source)) {
    if (link.type != LinkType::Attached) continue;
    if (link.outgoing) {
      store.attach(out, link.other);
    } else {
      store.attach(link.other, out);
    }
  }
  return true;
}

}  // namespace

PVector<RecordId> templatesFor(const PimStore& store, const RecordId& notebook, const uint8_t role,
                               const size_t limit) {
  PVector<RecordId> found;
  if (isZeroId(notebook)) return found;
  PVector<const ItemSummary*> rows;
  store.forEachItem([&](const ItemSummary& s) {
    if (s.notebook != notebook || !(s.roles & role)) return;  // forEachItem skips trashed items
    if (!isZeroId(store.parentOf(s.id))) return;              // a subtask comes with its template
    rows.push_back(&s);
  });
  std::sort(rows.begin(), rows.end(),
            [](const ItemSummary* a, const ItemSummary* b) { return titleBefore(a->title, b->title); });
  for (size_t i = 0; i < rows.size() && i < limit; ++i) found.push_back(rows[i]->id);
  return found;
}

bool newFromTemplate(PimStore& store, const RecordId& templateId, const TemplateUse& use, RecordId& out) {
  if (!copyOne(store, templateId, use, out)) return false;
  // The subtask tree breadth first, without recursion: a deep chain costs
  // no stack. Each step pairs a template item with its copy.
  struct Step {
    RecordId source;
    RecordId copy;
  };
  PVector<Step> queue;
  queue.push_back(Step{templateId, out});
  size_t made = 1;
  for (size_t next = 0; next < queue.size() && made < kMaxTemplateItems; ++next) {
    const Step step = queue[next];  // a copy: push_back may move the queue
    for (const RecordId& child : store.subtasks(step.source, PimStore::Hidden::Include)) {
      if (made >= kMaxTemplateItems) break;
      RecordId copied;
      if (!copyOne(store, child, use, copied)) continue;
      ++made;
      store.addSubtask(step.copy, copied, RecordId{});
      queue.push_back(Step{child, copied});
    }
  }
  // Only now: under the template itself, the walk would find the copy.
  if (!isZeroId(use.parent)) store.addSubtask(use.parent, out, RecordId{});
  return true;
}

}  // namespace pim::ui
