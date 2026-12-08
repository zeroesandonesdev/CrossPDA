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

}  // namespace

PVector<RecordId> categories(const PimStore& store) {
  PVector<RecordId> tags = store.allTags();
  tags.erase(std::remove_if(tags.begin(), tags.end(),
                            [&store](const RecordId& tag) { return canonical(store, tag) != tag; }),
             tags.end());
  std::sort(tags.begin(), tags.end(), [&store](const RecordId& a, const RecordId& b) { return nameBefore(store, a, b); });
  return tags;
}

RecordId categoryOf(const PimStore& store, const RecordId& task) {
  RecordId first{};
  for (const RecordId& tag : store.tagsOf(task)) {
    if (isZeroId(first) || nameBefore(store, tag, first)) first = tag;
  }
  return isZeroId(first) ? first : canonical(store, first);
}

bool setCategory(PimStore& store, const RecordId& task, const PString& name) {
  RecordId keep{};
  if (!name.empty()) {
    if (!store.tagItem(task, name)) return false;
    keep = store.findTag(name);
  }
  bool ok = true;
  for (const RecordId& tag : store.tagsOf(task)) {
    if (tag != keep && !store.untagItem(task, tag)) ok = false;
  }
  return ok;
}

}  // namespace pim::ui
