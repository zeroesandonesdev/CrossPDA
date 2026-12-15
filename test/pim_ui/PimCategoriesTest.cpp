#include <PimCategories.h>
#include <PimList.h>
#include <gtest/gtest.h>

#include <vector>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

RecordId task(PimStore& store, const char* title) {
  Item item = store_test::withRoles(title, kRoleTask);
  EXPECT_TRUE(store.createItem(item));
  return item.id;
}

PString name(const char* text) { return PString(text); }

}  // namespace

// Spec pim-item-screens "Filtering by category".
TEST(PimCategories, FilteringByCategory) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId fence = task(s.store, "Fix fence");
  const RecordId passport = task(s.store, "Renew passport");
  const RecordId loose = task(s.store, "Loose end");
  const RecordId posts = task(s.store, "Buy posts");  // no category of its own
  ASSERT_TRUE(s.store.addSubtask(fence, posts, RecordId{}));
  ASSERT_TRUE(setCategory(s.store, fence, name("House")));
  ASSERT_TRUE(setCategory(s.store, passport, name("Admin")));

  CategoryFilter house;
  house.kind = CategoryFilter::Kind::Category;
  house.tag = s.store.findTag(name("house"));  // names ignore case
  PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::Priority, 20270101, house);
  ASSERT_EQ(rows.size(), 2u);  // the subtask comes with its parent
  EXPECT_EQ(rows[0].id, fence);
  EXPECT_EQ(rows[1].id, posts);

  CategoryFilter none;
  none.kind = CategoryFilter::Kind::None;
  rows = taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::Priority, 20270101, none);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_EQ(rows[0].id, loose);

  EXPECT_EQ(taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::Priority, 20270101).size(), 4u);
}

// Spec pim-item-screens "New category"; one category per task.
TEST(PimCategories, OneCategoryPerTask) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId pitch = task(s.store, "Book pitch");
  const RecordId other = task(s.store, "Other");
  ASSERT_TRUE(setCategory(s.store, other, name("admin")));
  ASSERT_TRUE(setCategory(s.store, pitch, name("Football")));
  const RecordId football = s.store.findTag(name("Football"));
  EXPECT_EQ(categoryOf(s.store, pitch), football);

  PVector<RecordId> all = categories(s.store);
  ASSERT_EQ(all.size(), 2u);
  EXPECT_EQ(s.store.tag(all[0])->name, name("admin"));  // by name, ignoring case
  EXPECT_EQ(all[1], football);

  ASSERT_TRUE(setCategory(s.store, pitch, name("Admin")));  // replaces, and reuses "admin"
  EXPECT_EQ(s.store.tagsOf(pitch).size(), 1u);
  EXPECT_EQ(categoryOf(s.store, pitch), all[0]);
  EXPECT_EQ(categories(s.store).size(), 2u);  // Football stays offered

  ASSERT_TRUE(setCategory(s.store, pitch, PString()));
  EXPECT_TRUE(s.store.tagsOf(pitch).empty());
  EXPECT_TRUE(isZeroId(categoryOf(s.store, pitch)));
}

// A task tagged twice by an import counts its first tag by name.
TEST(PimCategories, SeveralTagsCountTheFirstByName) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId t = task(s.store, "Imported");
  ASSERT_TRUE(s.store.tagItem(t, name("zeta")));
  ASSERT_TRUE(s.store.tagItem(t, name("Alpha")));
  EXPECT_EQ(categoryOf(s.store, t), s.store.findTag(name("alpha")));
  ASSERT_TRUE(setCategory(s.store, t, name("Zeta")));
  EXPECT_EQ(s.store.tagsOf(t).size(), 1u);
}

// With Open, an open subtask under a done one moves to the top level and
// still shows under its topmost parent's category.
TEST(PimCategories, OpenSubtaskOfADoneStepKeepsTheCategory) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId fence = task(s.store, "Fix fence");
  Item posts = store_test::withRoles("Buy posts", kRoleTask);
  posts.done = true;
  ASSERT_TRUE(s.store.createItem(posts));
  const RecordId quote = task(s.store, "Get quote");
  ASSERT_TRUE(s.store.addSubtask(fence, posts.id, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(posts.id, quote, RecordId{}));
  ASSERT_TRUE(setCategory(s.store, fence, name("House")));
  CategoryFilter house;
  house.kind = CategoryFilter::Kind::Category;
  house.tag = s.store.findTag(name("House"));
  const PVector<TaskRow> rows = taskRows(s.store, RecordId{}, TaskShow::Open, TaskSort::Priority, 20270101, house);
  ASSERT_EQ(rows.size(), 2u);
  CategoryFilter none;
  none.kind = CategoryFilter::Kind::None;
  EXPECT_TRUE(taskRows(s.store, RecordId{}, TaskShow::Open, TaskSort::Priority, 20270101, none).empty());
}

// "Work" and "work" (from two synced copies) are one category: the tag
// findTag() picks, in the lists, the filter and on New.
TEST(PimCategories, NamesDifferingInCaseAreOneCategory) {
  store_test::Device device;
  RecordId a, b, first;
  {
    store_test::Device::Session s(device);
    a = task(s.store, "A");
    b = task(s.store, "B");
    ASSERT_TRUE(s.store.tagItem(a, name("Work")));
    first = s.store.findTag(name("Work"));
  }
  {  // Another copy made its own "work" and tagged B with it.
    VersionClock versions(device.clock);
    Log log(device.card, versions, device.random);
    log.open();
    Tag other;
    other.id = first;
    other.id[0] ^= 0x80;  // a different ID, higher or lower
    other.name = name("work");
    Link link;
    link.id = first;
    link.id[1] ^= 0x55;
    link.from = b;
    link.to = other.id;
    link.type = static_cast<uint8_t>(LinkType::HasTag);
    Entry entry;
    ASSERT_TRUE(encodeTag(other, entry));
    ASSERT_TRUE(log.append(entry));
    ASSERT_TRUE(encodeLink(link, entry));
    ASSERT_TRUE(log.append(entry));
  }
  store_test::Device::Session s(device);
  const RecordId shown = s.store.findTag(name("WORK"));
  ASSERT_EQ(categories(s.store).size(), 1u);
  EXPECT_EQ(categories(s.store)[0], shown);
  EXPECT_EQ(categoryOf(s.store, a), shown);
  EXPECT_EQ(categoryOf(s.store, b), shown);
  CategoryFilter work;
  work.kind = CategoryFilter::Kind::Category;
  work.tag = shown;
  EXPECT_EQ(taskRows(s.store, RecordId{}, TaskShow::All, TaskSort::Priority, 20270101, work).size(), 2u);
}

// Spec "Categories in every app": notes and contacts filter the same way.
TEST(PimCategories, NotesAndContactsMatchTheFilter) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note = store_test::withRoles("Fencing ideas", kRoleNote);
  Item bob = store_test::withRoles("Bob", kRoleContact);
  Item plain = store_test::withRoles("Shopping", kRoleNote);
  ASSERT_TRUE(s.store.createItem(note));
  ASSERT_TRUE(s.store.createItem(bob));
  ASSERT_TRUE(s.store.createItem(plain));
  ASSERT_TRUE(setCategory(s.store, note.id, name("House")));
  ASSERT_TRUE(setCategory(s.store, bob.id, name("house")));  // the same category

  CategoryFilter house;
  house.kind = CategoryFilter::Kind::Category;
  house.tag = s.store.findTag(name("House"));
  EXPECT_TRUE(matchesCategory(s.store, note.id, house));
  EXPECT_TRUE(matchesCategory(s.store, bob.id, house));
  EXPECT_FALSE(matchesCategory(s.store, plain.id, house));
  CategoryFilter none;
  none.kind = CategoryFilter::Kind::None;
  EXPECT_FALSE(matchesCategory(s.store, note.id, none));
  EXPECT_TRUE(matchesCategory(s.store, plain.id, none));
  EXPECT_TRUE(matchesCategory(s.store, plain.id, CategoryFilter{}));
  EXPECT_EQ(categories(s.store).size(), 1u);
}

// Spec "Subtask takes the category"; D40: a parent's change reaches its subtasks.
TEST(PimCategories, SubtasksFollowTheirParent) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId fence = task(s.store, "Fix fence");
  const RecordId posts = task(s.store, "Buy posts");
  const RecordId nails = task(s.store, "Buy nails");
  const RecordId other = task(s.store, "Other");
  ASSERT_TRUE(s.store.addSubtask(fence, posts, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(posts, nails, RecordId{}));
  ASSERT_TRUE(setCategoryWithSubtasks(s.store, fence, name("House")));
  const RecordId house = s.store.findTag(name("House"));
  EXPECT_EQ(categoryOf(s.store, fence), house);
  EXPECT_EQ(categoryOf(s.store, posts), house);
  EXPECT_EQ(categoryOf(s.store, nails), house);
  EXPECT_TRUE(isZeroId(categoryOf(s.store, other)));
  ASSERT_TRUE(setCategoryWithSubtasks(s.store, fence, PString()));
  EXPECT_TRUE(isZeroId(categoryOf(s.store, nails)));
}

// The Category screen's search row.
TEST(PimCategories, SearchingCategories) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId a = task(s.store, "A");
  const RecordId b = task(s.store, "B");
  const RecordId c = task(s.store, "C");
  ASSERT_TRUE(setCategory(s.store, a, name("Football")));
  ASSERT_TRUE(setCategory(s.store, b, name("Footpath")));
  ASSERT_TRUE(setCategory(s.store, c, name("House")));
  PVector<RecordId> found = categoriesMatching(s.store, name("FOOT"));
  ASSERT_EQ(found.size(), 2u);
  EXPECT_EQ(s.store.tag(found[0])->name, name("Football"));
  EXPECT_EQ(s.store.tag(found[1])->name, name("Footpath"));
  EXPECT_EQ(categoriesMatching(s.store, name("ball")).size(), 1u);
  EXPECT_EQ(categoriesMatching(s.store, PString()).size(), 3u);
  EXPECT_TRUE(categoriesMatching(s.store, name("garden")).empty());
}

namespace {

std::vector<FilterLine> page(const size_t count, const size_t number) {
  FilterLine out[kFilterPageLines];
  return std::vector<FilterLine>(out, out + filterPage(count, number, out));
}

}  // namespace

// Spec "Many categories": All, None and the first categories, Next for the rest.
TEST(PimCategories, ManyCategoriesArePaged) {
  using K = FilterLine::Kind;
  // Few: one page, no Next.
  std::vector<FilterLine> lines = page(3, 0);
  ASSERT_EQ(lines.size(), 5u);
  EXPECT_EQ(lines[0].kind, K::All);
  EXPECT_EQ(lines[1].kind, K::None);
  EXPECT_EQ(lines[4].kind, K::Category);
  EXPECT_EQ(lines[4].index, 2u);
  EXPECT_EQ(filterPageCount(3), 1u);
  EXPECT_EQ(filterPageCount(kFilterPageLines - 2), 1u);  // exactly fills the first page
  EXPECT_EQ(filterPageCount(kFilterPageLines - 1), 2u);  // one more needs Next
  EXPECT_EQ(filterPageCount(0), 1u);
  EXPECT_EQ(page(0, 0).size(), 2u);

  // 30: every category once, in order, across the pages.
  const size_t pages = filterPageCount(30);
  EXPECT_GT(pages, 1u);
  size_t next = 0;
  for (size_t p = 0; p < pages; ++p) {
    lines = page(30, p);
    EXPECT_LE(lines.size(), kFilterPageLines);
    EXPECT_EQ(lines.front().kind, p == 0 ? K::All : K::Previous);
    EXPECT_EQ(lines.back().kind == K::Next, p + 1 < pages);
    for (const FilterLine& line : lines) {
      if (line.kind != K::Category) continue;
      EXPECT_EQ(line.index, next);
      ++next;
    }
  }
  EXPECT_EQ(next, 30u);
  EXPECT_EQ(page(30, 99).front().kind, K::Previous);  // past the end: the last page
}
