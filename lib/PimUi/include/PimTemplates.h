#pragma once
// New from a template (spec pim-item-screens "New from a template", design
// D35): the items of the templates notebook act as templates.

#include <PimStore.h>

#include <cstddef>
#include <cstdint>

namespace pim::ui {

// The templates with `role` in `notebook` (0: none chosen): not trashed,
// not subtasks, by title (ASCII case ignored), at most `limit`.
PVector<RecordId> templatesFor(const PimStore& store, const RecordId& notebook, uint8_t role, size_t limit);

// Where a copy goes. An event copy needs `date` (and `start`, unless the
// template is all day); its length is kept.
struct TemplateUse {
  RecordId notebook{};
  RecordId parent{};  // a task to add the copy to as its last subtask, or zero
  uint32_t date = 0;
  uint16_t start = 0;
};

// A new item from `templateId`: its title, body, roles, priority and tags,
// new copies of its subtasks (up to kMaxTemplateItems items in all) and
// links to the same attached items. Dates are not copied: an event gets
// `use.date`, a task none. False if nothing was created; a later failure
// (a subtask, tag or link) leaves the copy made so far.
constexpr size_t kMaxTemplateItems = 100;
bool newFromTemplate(PimStore& store, const RecordId& templateId, const TemplateUse& use, RecordId& out);

}  // namespace pim::ui
