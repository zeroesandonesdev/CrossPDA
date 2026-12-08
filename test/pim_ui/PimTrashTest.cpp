#include <PimTrash.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

// Spec pim-item-screens "Deleting a shared note": removed from 2 tasks, the tasks kept.
TEST(PimTrash, DeletingASharedNote) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note = store_test::withRoles("Fencing ideas", kRoleNote);
  Item fence = store_test::withRoles("Fix fence", kRoleTask | kRoleEvent);
  fence.startDate = 20270102;  // an event needs a date and a time (or all day)
  fence.allDay = true;
  Item gate = store_test::withRoles("Paint gate", kRoleTask);
  ASSERT_TRUE(s.store.createItem(note));
  ASSERT_TRUE(s.store.createItem(fence));
  ASSERT_TRUE(s.store.createItem(gate));
  ASSERT_TRUE(s.store.attach(fence.id, note.id));
  ASSERT_TRUE(s.store.attach(gate.id, note.id));

  DeleteEffect effect = deleteEffect(s.store, note.id);
  EXPECT_EQ(effect.linked, 2u);
  EXPECT_EQ(effect.role, kRoleTask);

  Item other = store_test::withRoles("Contact", kRoleContact);
  ASSERT_TRUE(s.store.createItem(other));
  ASSERT_TRUE(s.store.attach(note.id, other.id));
  effect = deleteEffect(s.store, note.id);
  EXPECT_EQ(effect.linked, 3u);
  EXPECT_EQ(effect.role, 0);  // tasks and a contact

  ASSERT_TRUE(s.store.trashItem(other.id));  // a trashed item is not counted
  EXPECT_EQ(deleteEffect(s.store, note.id).linked, 2u);
  EXPECT_EQ(deleteEffect(s.store, fence.id).role, kRoleNote);
}

TEST(PimTrash, MainRole) {
  EXPECT_EQ(mainRole(kRoleNote | kRoleTask), kRoleTask);
  EXPECT_EQ(mainRole(kRoleNote | kRoleEvent), kRoleEvent);
  EXPECT_EQ(mainRole(kRoleNote), kRoleNote);
  EXPECT_EQ(mainRole(0), 0);
}

// Spec pim-item-screens "Trash screen": newest first; "Restoring" keeps the notebook and links.
TEST(PimTrash, NewestFirstAndRestoring) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item a = store_test::withRoles("A", kRoleNote);
  Item b = store_test::withRoles("B", kRoleNote);
  Item task = store_test::withRoles("Task", kRoleTask);
  ASSERT_TRUE(s.store.createItem(a));
  ASSERT_TRUE(s.store.createItem(b));
  ASSERT_TRUE(s.store.createItem(task));
  ASSERT_TRUE(s.store.attach(task.id, a.id));
  ASSERT_TRUE(s.store.trashItem(a.id));
  device.clock.now += store_test::kDay;
  ASSERT_TRUE(s.store.trashItem(b.id));

  const PVector<RecordId> trash = trashNewestFirst(s.store);
  ASSERT_EQ(trash.size(), 2u);
  EXPECT_EQ(trash[0], b.id);
  EXPECT_EQ(trash[1], a.id);

  ASSERT_TRUE(s.store.restoreItem(a.id));
  EXPECT_EQ(trashNewestFirst(s.store).size(), 1u);
  EXPECT_EQ(s.store.summary(a.id)->notebook, s.store.defaultNotebook());
  EXPECT_EQ(deleteEffect(s.store, a.id).linked, 1u);  // the link is back
}

TEST(PimTrash, LongTitlesAreShortened) {
  char out[64];
  shortTitle("Short", out, sizeof(out), 40);
  EXPECT_STREQ(out, "Short");
  shortTitle("A title that is far too long for a confirmation box", out, sizeof(out), 20);
  EXPECT_STREQ(out, "A title that is f...");
  shortTitle("\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", out, sizeof(out), 8);  // never cut inside a character
  EXPECT_STREQ(out, "\xC3\xA9\xC3\xA9...");
}

TEST(PimTrash, TiesAndUnknownTimes) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item a = store_test::withRoles("A", kRoleNote);
  Item b = store_test::withRoles("B", kRoleNote);
  Item c = store_test::withRoles("C", kRoleNote);
  ASSERT_TRUE(s.store.createItem(a));
  ASSERT_TRUE(s.store.createItem(b));
  ASSERT_TRUE(s.store.createItem(c));
  device.clock.now = 0;  // time unknown
  ASSERT_TRUE(s.store.trashItem(c.id));
  device.clock.now = 1798804800000;
  ASSERT_TRUE(s.store.trashItem(a.id));
  ASSERT_TRUE(s.store.trashItem(b.id));  // same time as a
  const PVector<RecordId> trash = trashNewestFirst(s.store);
  ASSERT_EQ(trash.size(), 3u);
  EXPECT_EQ(trash[2], c.id);  // unknown time last
  EXPECT_TRUE(trash[0] < trash[1]);  // a tie goes by ID
}
