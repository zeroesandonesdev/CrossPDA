#include <gtest/gtest.h>

#include <cstdint>

#include "StoreFixture.h"

using namespace pim;

namespace {

template <typename List>
bool hasItem(const List& list, const RecordId& id) {
  for (const auto& entry : list) {
    if (entry == id) return true;
  }
  return false;
}

Item privateItem(const char* title, uint8_t roles) {
  Item item = store_test::withRoles(title, roles);
  item.isPrivate = true;
  return item;
}

}  // namespace

// Spec pim-item-screens "Private records are hidden until the PIN is
// entered": the store's queries leave private items out while hidden.
TEST(PimPrivate, StoreQueriesHidePrivateItemsUntilShown) {
  store_test::Device device;
  store_test::Device::Session s(device);
  PimStore& store = s.store;
  EXPECT_FALSE(store.privateShown());  // hidden when the store opens

  Item open = store_test::withRoles("Dentist open", kRoleEvent | kRoleTask);
  open.startDate = 20270106;
  open.allDay = true;
  open.dueDate = 20270106;
  ASSERT_TRUE(store.createItem(open));
  Item secret = store_test::withRoles("Dentist secret", kRoleEvent | kRoleTask);
  secret.startDate = 20270106;
  secret.allDay = true;
  secret.dueDate = 20270106;
  secret.isPrivate = true;
  ASSERT_TRUE(store.createItem(secret));
  Item weekly = store_test::withRoles("Weekly secret", kRoleEvent);
  weekly.startDate = 20270101;
  weekly.allDay = true;
  weekly.repeatRule = "FREQ=WEEKLY";
  weekly.isPrivate = true;
  ASSERT_TRUE(store.createItem(weekly));
  ASSERT_TRUE(store.attach(open.id, secret.id));
  ASSERT_TRUE(store.tagItem(secret.id, PString("work")));

  const auto occurrenceIds = [&](PimStore::Hidden hidden) {
    PVector<RecordId> ids;
    for (const auto& o : store.eventOccurrences(20270101, 20270131, hidden)) ids.push_back(o.item);
    return ids;
  };
  const auto hitIds = [&]() {
    PVector<RecordId> ids;
    for (const auto& hit : store.search(PString("dentist"))) ids.push_back(hit.item);
    return ids;
  };
  const auto linkIds = [&](const RecordId& id) {
    PVector<RecordId> ids;
    for (const auto& view : store.linksOf(id)) ids.push_back(view.other);
    return ids;
  };
  const auto timedIds = [&]() {
    PVector<RecordId> ids;
    for (const auto& t : store.itemsByTime(PimStore::kCreatedTime, 0, INT64_MAX, false)) ids.push_back(t.item);
    return ids;
  };

  // Hidden: every query leaves them out, except alarms' occurrences.
  EXPECT_TRUE(hasItem(store.itemsWithRole(kRoleEvent), open.id));
  EXPECT_FALSE(hasItem(store.itemsWithRole(kRoleEvent), secret.id));
  EXPECT_FALSE(hasItem(occurrenceIds(PimStore::Hidden::Skip), secret.id));
  EXPECT_FALSE(hasItem(occurrenceIds(PimStore::Hidden::Skip), weekly.id));
  EXPECT_TRUE(hasItem(occurrenceIds(PimStore::Hidden::Include), weekly.id));
  EXPECT_FALSE(hasItem(store.tasksDueOn(20270106), secret.id));
  EXPECT_EQ(hitIds().size(), 1u);
  EXPECT_FALSE(hasItem(linkIds(open.id), secret.id));
  EXPECT_FALSE(store.hasAttached(open.id));
  EXPECT_TRUE(store.itemsWithTag(store.findTag(PString("work"))).empty());
  EXPECT_FALSE(hasItem(timedIds(), secret.id));
  EXPECT_FALSE(hasItem(store.itemsInNotebook(store.defaultNotebook()), secret.id));
  EXPECT_NE(store.summary(secret.id), nullptr);  // still found by id

  // Shown: back in every query, and caches see a new content version.
  const uint32_t before = store.contentVersion();
  store.setPrivateShown(true);
  EXPECT_NE(store.contentVersion(), before);
  EXPECT_TRUE(hasItem(store.itemsWithRole(kRoleEvent), secret.id));
  EXPECT_TRUE(hasItem(occurrenceIds(PimStore::Hidden::Skip), weekly.id));
  EXPECT_TRUE(hasItem(store.tasksDueOn(20270106), secret.id));
  EXPECT_EQ(hitIds().size(), 2u);
  EXPECT_TRUE(hasItem(linkIds(open.id), secret.id));
  EXPECT_TRUE(store.hasAttached(open.id));
  EXPECT_EQ(store.itemsWithTag(store.findTag(PString("work"))).size(), 1u);
  EXPECT_TRUE(hasItem(timedIds(), secret.id));

  // Trashed private items hide from the trash too while hidden.
  ASSERT_TRUE(store.trashItem(secret.id));
  EXPECT_TRUE(hasItem(store.trash(), secret.id));
  store.setPrivateShown(false);
  EXPECT_FALSE(hasItem(store.trash(), secret.id));
  EXPECT_TRUE(hasItem(store.trash(PimStore::Hidden::Include), secret.id));
  // Empty trash empties hidden private items too.
  EXPECT_EQ(store.emptyTrash(), 1u);
  EXPECT_EQ(store.summary(secret.id), nullptr);
}

// A changed occurrence of a private series hides with the series, whatever
// its own flag says.
TEST(PimPrivate, ChangedOccurrencesFollowTheirSeries) {
  store_test::Device device;
  store_test::Device::Session s(device);
  PimStore& store = s.store;
  Item series = store_test::withRoles("Therapy", kRoleEvent);
  series.startDate = 20270104;
  series.startTime = 10 * 60;
  series.endTime = 11 * 60;
  series.repeatRule = "FREQ=WEEKLY";
  ASSERT_TRUE(store.createItem(series));
  Item changed;
  ASSERT_TRUE(store.occurrenceTemplate(series.id, 20270111, changed));
  changed.startTime = 15 * 60;
  changed.endTime = 16 * 60;
  ASSERT_TRUE(store.changeOccurrence(series.id, 20270111, changed));
  ASSERT_FALSE(changed.isPrivate);

  // The series made private: its changed occurrence goes too.
  Item saved;
  ASSERT_TRUE(store.getItem(series.id, saved));
  saved.isPrivate = true;
  ASSERT_TRUE(store.saveItem(saved));
  const ItemSummary* occurrence = store.summary(changed.id);
  ASSERT_NE(occurrence, nullptr);
  EXPECT_TRUE(store.privateItem(*occurrence));
  EXPECT_TRUE(store.hiddenPrivate(*occurrence));
  EXPECT_TRUE(store.eventOccurrences(20270111, 20270111).empty());
  EXPECT_FALSE(hasItem(store.itemsWithRole(kRoleEvent), changed.id));
  EXPECT_EQ(store.eventOccurrences(20270111, 20270111, PimStore::Hidden::Include).size(), 1u);
  store.setPrivateShown(true);
  EXPECT_FALSE(store.hiddenPrivate(*occurrence));
  EXPECT_EQ(store.eventOccurrences(20270111, 20270111).size(), 1u);

  // Made public again: back while hidden.
  store.setPrivateShown(false);
  saved.isPrivate = false;
  ASSERT_TRUE(store.saveItem(saved));
  EXPECT_EQ(store.eventOccurrences(20270111, 20270111).size(), 1u);
}

// Writes and maintenance see hidden private items: a notebook holding only
// hidden items isn't empty, and new and moved positions leave room for them.
TEST(PimPrivate, WritesCountHiddenItems) {
  store_test::Device device;
  store_test::Device::Session s(device);
  PimStore& store = s.store;
  RecordId book;
  ASSERT_TRUE(store.createNotebook(PString("Diary"), RecordId{}, book));
  Item secret = privateItem("Secret", kRoleNote);
  secret.notebook = book;
  ASSERT_TRUE(store.createItem(secret));
  EXPECT_TRUE(store.itemsInNotebook(book, 0xFF, true).empty());  // the UI sees none
  EXPECT_FALSE(store.deleteNotebook(book));
  EXPECT_NE(store.notebook(book), nullptr);

  // A new note goes after the hidden one, not onto its place.
  Item open = store_test::withRoles("Open", kRoleNote);
  open.notebook = book;
  ASSERT_TRUE(store.createItem(open));
  EXPECT_GT(store.summary(open.id)->notePosition, store.summary(secret.id)->notePosition);
  // Moving a note to the start keeps the hidden one in its place.
  Item later = store_test::withRoles("Later", kRoleNote);
  later.notebook = book;
  ASSERT_TRUE(store.createItem(later));
  ASSERT_TRUE(store.moveNoteBefore(later.id, open.id));
  store.setPrivateShown(true);
  const PVector<RecordId> order = store.notesInNotebook(book);
  ASSERT_EQ(order.size(), 3u);
  EXPECT_EQ(order[0], secret.id);
  EXPECT_EQ(order[1], later.id);
  EXPECT_EQ(order[2], open.id);
  store.setPrivateShown(false);

  // Subtasks: a new one goes after a hidden one.
  Item parent = store_test::withRoles("Parent", kRoleTask);
  ASSERT_TRUE(store.createItem(parent));
  Item hiddenChild = privateItem("Hidden child", kRoleTask);
  ASSERT_TRUE(store.createItem(hiddenChild));
  ASSERT_TRUE(store.addSubtask(parent.id, hiddenChild.id, RecordId{}));
  Item child = store_test::withRoles("Child", kRoleTask);
  ASSERT_TRUE(store.createItem(child));
  ASSERT_TRUE(store.addSubtask(parent.id, child.id, RecordId{}));
  EXPECT_EQ(store.subtasks(parent.id).size(), 1u);
  const PVector<RecordId> all = store.subtasks(parent.id, PimStore::Hidden::Include);
  ASSERT_EQ(all.size(), 2u);
  EXPECT_EQ(all[0], hiddenChild.id);
  EXPECT_EQ(all[1], child.id);
}
