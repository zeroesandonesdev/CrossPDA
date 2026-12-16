#include "PimCategories.h"

#include <algorithm>
#include <cctype>

namespace pim::ui {

namespace {

bool nameBefore(const PimStore& store, const RecordId& a, const RecordId& b) {
  const PString& x = store.tag(a)->name;
  const PString& y = store.tag(b)->name;
  const size_t n = std::min(x.size(), y.size());
  for (size_t i = 0; i < n; ++i) {
    const int cx = std::tolower(static_cast<unsigned char>(x[i]));
    const int cy = std::tolower(static_cast<unsigned char>(y[i]));
    if (cx != cy) return cx < cy;
  }
  return x.size() != y.size() ? x.size() < y.size() : a < b;
}

// Tags whose names differ only in case (from sync or an import) are one
// category: the one findTag() picks.
RecordId canonical(const PimStore& store, const RecordId& tag) { return store.findTag(store.tag(tag)->name); }

bool containsIgnoringCase(const PString& text, const PString& part) {
  if (part.empty()) return true;
  if (part.size() > text.size()) return false;
  for (size_t at = 0; at + part.size() <= text.size(); ++at) {
    size_t i = 0;
    while (i < part.size() && std::tolower(static_cast<unsigned char>(text[at + i])) ==
                                  std::tolower(static_cast<unsigned char>(part[i]))) {
      ++i;
    }
    if (i == part.size()) return true;
  }
  return false;
}

// Categories on page 0 (after All and None) and on later pages (after
// Previous), when a Next line is needed too.
constexpr size_t kFirstPageMore = kFilterPageLines - 3;
constexpr size_t kLaterPageMore = kFilterPageLines - 2;

// The first category on `page`, and how many it shows.
void pageSpan(const size_t count, const size_t page, size_t& first, size_t& shown) {
  first = 0;
  for (size_t p = 0;; ++p) {
    const size_t room = p == 0 ? kFilterPageLines - 2 : kFilterPageLines - 1;  // without Next
    const size_t left = count - first;
    if (left <= room || p == page) {
      shown = left <= room ? left : (p == 0 ? kFirstPageMore : kLaterPageMore);
      return;
    }
    first += p == 0 ? kFirstPageMore : kLaterPageMore;
  }
}

}  // namespace

PVector<RecordId> categories(const PimStore& store) {
  PVector<RecordId> tags = store.allTags();
  tags.erase(std::remove_if(tags.begin(), tags.end(),
                            [&store](const RecordId& tag) { return canonical(store, tag) != tag; }),
             tags.end());
  std::sort(tags.begin(), tags.end(), [&store](const RecordId& a, const RecordId& b) { return nameBefore(store, a, b); });
  return tags;
}

PVector<RecordId> categoriesMatching(const PimStore& store, const PString& query) {
  PVector<RecordId> tags = categories(store);
  tags.erase(std::remove_if(tags.begin(), tags.end(),
                            [&](const RecordId& tag) { return !containsIgnoringCase(store.tag(tag)->name, query); }),
             tags.end());
  return tags;
}

RecordId categoryOf(const PimStore& store, const RecordId& item) {
  RecordId first{};
  for (const RecordId& tag : store.tagsOf(item)) {
    if (isZeroId(first) || nameBefore(store, tag, first)) first = tag;
  }
  return isZeroId(first) ? first : canonical(store, first);
}

RecordId categoryOfTag(const PimStore& store, const RecordId& tag) {
  return store.tag(tag) == nullptr ? RecordId{} : canonical(store, tag);
}

bool matchesCategory(const PimStore& store, const RecordId& item, const CategoryFilter& filter) {
  switch (filter.kind) {
    case CategoryFilter::Kind::Category:
      return categoryOf(store, item) == filter.tag;
    case CategoryFilter::Kind::None:
      return store.tagsOf(item).empty();
    case CategoryFilter::Kind::All:
      break;
  }
  return true;
}

bool setCategory(PimStore& store, const RecordId& item, const PString& name) {
  RecordId keep{};
  if (!name.empty()) {
    if (!store.tagItem(item, name)) return false;
    keep = store.findTag(name);
  }
  bool ok = true;
  for (const RecordId& tag : store.tagsOf(item)) {
    if (tag != keep && !store.untagItem(item, tag)) ok = false;
  }
  return ok;
}

bool setCategoryWithSubtasks(PimStore& store, const RecordId& task, const PString& name) {
  // Breadth first with no recursion; synced copies can make a loop of
  // parents, so no task is visited twice.
  PVector<RecordId> queue;
  queue.push_back(task);
  bool ok = true;
  for (size_t i = 0; i < queue.size(); ++i) {
    if (!setCategory(store, queue[i], name)) ok = false;
    for (const RecordId& child : store.subtasks(queue[i], PimStore::Hidden::Include)) {
      if (std::find(queue.begin(), queue.end(), child) == queue.end()) queue.push_back(child);
    }
  }
  return ok;
}

size_t filterPageCount(const size_t count) {
  size_t pages = 1;
  size_t first = 0;
  size_t shown = 0;
  for (;;) {
    pageSpan(count, pages - 1, first, shown);
    if (first + shown >= count) return pages;
    ++pages;
  }
}

size_t filterPage(const size_t count, size_t page, FilterLine (&out)[kFilterPageLines]) {
  page = std::min(page, filterPageCount(count) - 1);
  size_t first = 0;
  size_t shown = 0;
  pageSpan(count, page, first, shown);
  size_t lines = 0;
  if (page == 0) {
    out[lines++] = {FilterLine::Kind::All, 0};
    out[lines++] = {FilterLine::Kind::None, 0};
  } else {
    out[lines++] = {FilterLine::Kind::Previous, 0};
  }
  for (size_t i = first; i < first + shown; ++i) out[lines++] = {FilterLine::Kind::Category, i};
  if (first + shown < count) out[lines++] = {FilterLine::Kind::Next, 0};
  return lines;
}

}  // namespace pim::ui
