#include "PimTrash.h"

#include <algorithm>
#include <cstring>

namespace pim::ui {

DeleteEffect deleteEffect(const PimStore& store, const RecordId& id) {
  DeleteEffect effect;
  bool first = true;
  for (const LinkedItem& item : linkedItems(store, id)) {
    ++effect.linked;
    if (first) {
      effect.role = item.role;
      first = false;
    } else if (effect.role != item.role) {
      effect.role = 0;
    }
  }
  return effect;
}

void shortTitle(const char* title, char* out, const size_t size, size_t maxBytes) {
  if (size == 0) return;
  maxBytes = std::min(maxBytes, size - 1);
  const size_t length = strlen(title);
  if (length <= maxBytes) {
    memcpy(out, title, length + 1);
    return;
  }
  size_t cut = maxBytes >= 3 ? maxBytes - 3 : 0;  // room for "..."
  while (cut > 0 && (static_cast<uint8_t>(title[cut]) & 0xC0) == 0x80) --cut;
  memcpy(out, title, cut);
  memcpy(out + cut, "...", std::min<size_t>(3, maxBytes - cut));
  out[cut + std::min<size_t>(3, maxBytes - cut)] = '\0';
}

PVector<RecordId> trashNewestFirst(const PimStore& store) {
  PVector<RecordId> ids = store.trash();
  const auto when = [&store](const RecordId& id) {
    const ItemSummary* s = store.summary(id);
    return s ? s->trashedAt : 0;
  };
  std::sort(ids.begin(), ids.end(), [&](const RecordId& a, const RecordId& b) {
    const int64_t ta = when(a);
    const int64_t tb = when(b);
    return ta != tb ? ta > tb : a < b;
  });
  return ids;
}

}  // namespace pim::ui
