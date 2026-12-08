#pragma once

// Task categories (spec pim-item-screens "Task categories", design D28):
// store tags, at most one per task.
#include <PimStore.h>

namespace pim::ui {

// What the Tasks list shows: every task, one category, or tasks without one.
struct CategoryFilter {
  enum class Kind : uint8_t { All, Category, None };
  Kind kind = Kind::All;
  RecordId tag{};  // for Category
};

// The most categories a menu lists; more (from an import) are left out.
constexpr size_t kMaxCategoriesShown = 40;

// Every category, by name ignoring ASCII case (tags from an import
// included). Tags whose names differ only in case count as one, named by
// the tag PimStore::findTag() picks; categoryOf() returns that one too.
PVector<RecordId> categories(const PimStore& store);

// The task's category, all zeros if none. A task tagged more than once
// (by an import) counts the first tag by name.
RecordId categoryOf(const PimStore& store, const RecordId& task);

// Gives the task the category `name`, made if new, in place of any other;
// an empty name removes it. False if the new tag can't be written (the task
// is unchanged) or an old one can't be removed (it then has both, and
// categoryOf() picks one).
bool setCategory(PimStore& store, const RecordId& task, const PString& name);

}  // namespace pim::ui
