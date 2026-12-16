#pragma once

// Categories (spec pim-item-screens "Categories in every app", design D28,
// D40): store tags, at most one per item, shared by notes, tasks, events and
// contacts.
#include <PimStore.h>

namespace pim::ui {

// What a list shows: every item, one category, or items without one.
struct CategoryFilter {
  enum class Kind : uint8_t { All, Category, None };
  Kind kind = Kind::All;
  RecordId tag{};  // for Category
};

// Every category, by name ignoring ASCII case (tags from an import
// included). Tags whose names differ only in case count as one, named by
// the tag PimStore::findTag() picks; categoryOf() returns that one too.
PVector<RecordId> categories(const PimStore& store);

// The categories whose names contain `query` (ASCII case ignored), in the
// order of categories(); all of them for an empty query.
PVector<RecordId> categoriesMatching(const PimStore& store, const PString& query);

// The item's category, all zeros if none. An item tagged more than once
// (by an import) counts the first tag by name.
RecordId categoryOf(const PimStore& store, const RecordId& item);

// The category tag `tag` counts as (findTag() of its name, see
// categories()); all zeros if the tag no longer exists.
RecordId categoryOfTag(const PimStore& store, const RecordId& tag);

// Whether `filter` shows `item` (by the item's own category).
bool matchesCategory(const PimStore& store, const RecordId& item, const CategoryFilter& filter);

// Gives the item the category `name`, made if new, in place of any other;
// an empty name removes it. False if the new tag can't be written (the item
// is unchanged) or an old one can't be removed (it then has both, and
// categoryOf() picks one).
bool setCategory(PimStore& store, const RecordId& item, const PString& name);

// setCategory() for a task and every subtask below it (D40: subtasks take
// their parent's category, and follow it when it changes). False if any
// write failed; the others are still made.
bool setCategoryWithSubtasks(PimStore& store, const RecordId& task, const PString& name);

// One line of a category filter popup (spec "Many categories"): All and
// None on the first page, then the categories; Previous and Next turn the
// popup's pages.
struct FilterLine {
  enum class Kind : uint8_t { All, None, Category, Previous, Next };
  Kind kind = Kind::All;
  size_t index = 0;  // for Category: into categories()
};
// The lines a popup page holds; a 480 x 800 popup shows 11.
constexpr size_t kFilterPageLines = 10;
// The lines of page `page` (0 first) for `count` categories, into `out`;
// returns how many. A page past the last gives the last.
size_t filterPage(size_t count, size_t page, FilterLine (&out)[kFilterPageLines]);
// The number of pages for `count` categories.
size_t filterPageCount(size_t count);

}  // namespace pim::ui
