#include <PimLinks.h>
#include <PimSearchResults.h>
#include <PimTrash.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

// "Notes: A, B | Tasks: C" style summary of the rows.
std::string shape(const PVector<SearchRow>& rows) {
  std::string out;
  for (const SearchRow& row : rows) {
    if (row.heading) {
      if (!out.empty()) out += " | ";
      out += std::to_string(row.role) + ":";
    } else {
      out += " " + std::string(row.title.c_str());
    }
  }
  return out;
}

}  // namespace

// Spec pim-navigation "Results across apps".
TEST(PimSearchResults, GroupedByRoleWithTitleMatchesFirst) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note = store_test::withRoles("Drive", kRoleNote);
  note.body = "Order gravel for the path";
  Item task = store_test::withRoles("Gravel delivery", kRoleTask);
  Item titled = store_test::withRoles("Gravel samples", kRoleNote);
  ASSERT_TRUE(s.store.createItem(note));
  device.clock.now += store_test::kDay;
  ASSERT_TRUE(s.store.createItem(task));
  ASSERT_TRUE(s.store.createItem(titled));
  const PVector<SearchRow> rows = searchRows(s.store, PString("gravel"), 0, 50);
  EXPECT_EQ(shape(rows), "1: Gravel samples Drive | 2: Gravel delivery");
}

// Spec pim-navigation "Words in any order".
TEST(PimSearchResults, WordsInAnyOrder) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note = store_test::withRoles("Garden", kRoleNote);
  note.body = "posts for the fence";
  ASSERT_TRUE(s.store.createItem(note));
  EXPECT_EQ(shape(searchRows(s.store, PString("fence posts"), 0, 50)), "1: Garden");
}

// From a list, that app's group comes first (owner); trash is left out; the limit holds.
TEST(PimSearchResults, FirstRoleTrashAndLimit) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note = store_test::withRoles("Fence note", kRoleNote);
  Item contact = store_test::withRoles("Fence Ltd", kRoleContact);
  Item both = store_test::withRoles("Fence task", kRoleTask | kRoleNote);
  Item gone = store_test::withRoles("Fence gone", kRoleNote);
  ASSERT_TRUE(s.store.createItem(note));
  ASSERT_TRUE(s.store.createItem(contact));
  ASSERT_TRUE(s.store.createItem(both));
  ASSERT_TRUE(s.store.createItem(gone));
  ASSERT_TRUE(s.store.trashItem(gone.id));
  EXPECT_EQ(shape(searchRows(s.store, PString("fence"), kRoleContact, 50)),
            "8: Fence Ltd | 1: Fence note | 2: Fence task");
  EXPECT_EQ(shape(searchRows(s.store, PString("fence"), kRoleContact, 1)), "8: Fence Ltd");
}

// Link search: not itself, not already linked, not trashed; done tasks kept.
TEST(PimSearchResults, LinkableMatches) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item self = store_test::withRoles("Fence plan", kRoleNote);
  Item linked = store_test::withRoles("Fence posts", kRoleTask);
  Item done = store_test::withRoles("Fence paint", kRoleTask);
  done.done = true;
  Item gone = store_test::withRoles("Fence gone", kRoleNote);
  ASSERT_TRUE(s.store.createItem(self));
  ASSERT_TRUE(s.store.createItem(linked));
  ASSERT_TRUE(s.store.createItem(done));
  ASSERT_TRUE(s.store.createItem(gone));
  ASSERT_TRUE(s.store.trashItem(gone.id));
  ASSERT_TRUE(s.store.attach(self.id, linked.id));
  const PVector<RecordId> found = linkableMatches(s.store, self.id, PString("fence"), 0, 10);
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(found[0], done.id);

  // A role filter applies before the limit, so a tab is never filled by another role's hits.
  Item contact = store_test::withRoles("Fence Ltd", kRoleContact);
  ASSERT_TRUE(s.store.createItem(contact));
  const PVector<RecordId> contacts = linkableMatches(s.store, self.id, PString("fence"), kRoleContact, 1);
  ASSERT_EQ(contacts.size(), 1u);
  EXPECT_EQ(contacts[0], contact.id);
  EXPECT_TRUE(linkableMatches(s.store, self.id, PString("fence"), kRoleEvent, 10).empty());
}
