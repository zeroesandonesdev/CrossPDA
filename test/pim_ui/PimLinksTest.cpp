#include <PimLinks.h>
#include <PimTrash.h>
#include <gtest/gtest.h>

#include <vector>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

// Spec pim-item-screens "Seen from the note" and "Attaching an existing note".
TEST(PimLinks, LinkedItemsShowFromBothEnds) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item ideas = store_test::withRoles("Fencing ideas", kRoleNote);
  Item measure = store_test::withRoles("Fence measurements", kRoleNote);
  Item fence = store_test::withRoles("Fix fence", kRoleTask);
  Item step = store_test::withRoles("Buy posts", kRoleTask);
  ASSERT_TRUE(s.store.createItem(ideas));
  ASSERT_TRUE(s.store.createItem(measure));
  ASSERT_TRUE(s.store.createItem(fence));
  ASSERT_TRUE(s.store.createItem(step));
  ASSERT_TRUE(s.store.attach(fence.id, measure.id));
  ASSERT_TRUE(s.store.attach(fence.id, ideas.id));
  ASSERT_TRUE(s.store.addSubtask(fence.id, step.id, RecordId{}));

  const PVector<LinkedItem> fromTask = linkedItems(s.store, fence.id);
  ASSERT_EQ(fromTask.size(), 2u);         // the subtask is not a linked item
  EXPECT_EQ(fromTask[0].id, measure.id);  // by title
  EXPECT_EQ(fromTask[1].id, ideas.id);
  EXPECT_EQ(fromTask[0].role, kRoleNote);

  const PVector<LinkedItem> fromNote = linkedItems(s.store, ideas.id);
  ASSERT_EQ(fromNote.size(), 1u);
  EXPECT_EQ(fromNote[0].id, fence.id);
  EXPECT_EQ(fromNote[0].role, kRoleTask);

  ASSERT_TRUE(s.store.trashItem(measure.id));
  EXPECT_EQ(linkedItems(s.store, fence.id).size(), 1u);
}

TEST(PimLinks, TasksComeBeforeNotes) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note = store_test::withRoles("A note", kRoleNote);
  Item task = store_test::withRoles("Z task", kRoleTask);
  Item centre = store_test::withRoles("Centre", kRoleNote);
  ASSERT_TRUE(s.store.createItem(note));
  ASSERT_TRUE(s.store.createItem(task));
  ASSERT_TRUE(s.store.createItem(centre));
  ASSERT_TRUE(s.store.attach(centre.id, note.id));
  ASSERT_TRUE(s.store.attach(task.id, centre.id));
  const PVector<LinkedItem> items = linkedItems(s.store, centre.id);
  ASSERT_EQ(items.size(), 2u);
  EXPECT_EQ(items[0].id, task.id);
  EXPECT_EQ(items[0].role, kRoleTask);
  EXPECT_EQ(items[1].id, note.id);
}

TEST(PimLinks, AttachableNotesAreRecentAndNotYetLinked) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item fence = store_test::withRoles("Fix fence", kRoleTask);
  Item old = store_test::withRoles("Old", kRoleNote);
  ASSERT_TRUE(s.store.createItem(fence));
  ASSERT_TRUE(s.store.createItem(old));
  device.clock.now += store_test::kDay;
  Item linked = store_test::withRoles("Linked", kRoleNote);
  Item task = store_test::withRoles("Other task", kRoleTask);
  ASSERT_TRUE(s.store.createItem(linked));
  ASSERT_TRUE(s.store.createItem(task));
  device.clock.now += store_test::kDay;
  Item recent = store_test::withRoles("Recent", kRoleNote);
  Item gone = store_test::withRoles("Gone", kRoleNote);
  ASSERT_TRUE(s.store.createItem(recent));
  ASSERT_TRUE(s.store.createItem(gone));
  ASSERT_TRUE(s.store.trashItem(gone.id));
  ASSERT_TRUE(s.store.attach(fence.id, linked.id));

  PVector<RecordId> notes = linkableItems(s.store, fence.id, kRoleNote, 10);
  ASSERT_EQ(notes.size(), 2u);
  EXPECT_EQ(notes[0], recent.id);
  EXPECT_EQ(notes[1], old.id);
  notes = linkableItems(s.store, fence.id, kRoleNote, 1);
  ASSERT_EQ(notes.size(), 1u);
  EXPECT_EQ(notes[0], recent.id);
}

// Share, Add to: only the item shared from is left out; its linked items are offered.
TEST(PimLinks, AddToKeepsLinkedItems) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item fence = store_test::withRoles("Fix fence", kRoleNote);
  Item linked = store_test::withRoles("Linked", kRoleNote);
  ASSERT_TRUE(s.store.createItem(fence));
  ASSERT_TRUE(s.store.createItem(linked));
  ASSERT_TRUE(s.store.attach(fence.id, linked.id));
  const PVector<RecordId> notes = linkableItems(s.store, fence.id, kRoleNote, 10, false);
  ASSERT_EQ(notes.size(), 1u);
  EXPECT_EQ(notes[0], linked.id);
  const PVector<RecordId> hits = linkableMatches(s.store, fence.id, PString("Linked"), kRoleNote, 10, false);
  ASSERT_EQ(hits.size(), 1u);
  EXPECT_EQ(hits[0], linked.id);
}

// A link each way between the same pair (as sync can leave) is one linked item, in the view and on Delete.
TEST(PimLinks, TwoWayLinksCountOnce) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note = store_test::withRoles("Note", kRoleNote);
  Item task = store_test::withRoles("Task", kRoleTask);
  ASSERT_TRUE(s.store.createItem(note));
  ASSERT_TRUE(s.store.createItem(task));
  ASSERT_TRUE(s.store.attach(task.id, note.id));
  ASSERT_TRUE(s.store.attach(note.id, task.id));
  EXPECT_EQ(linkedItems(s.store, task.id).size(), 1u);
  EXPECT_EQ(deleteEffect(s.store, task.id).linked, 1u);
}

// Link existing: any role, recent first; done tasks left out.
TEST(PimLinks, LinkableItemsOfAnyRole) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item bob = store_test::withRoles("Bob Smith", kRoleContact);
  Item done = store_test::withRoles("Done task", kRoleTask);
  done.done = true;
  Item open = store_test::withRoles("Open task", kRoleTask);
  ASSERT_TRUE(s.store.createItem(bob));
  ASSERT_TRUE(s.store.createItem(done));
  device.clock.now += store_test::kDay;
  Item doneNote = store_test::withRoles("Done note", kRoleTask | kRoleNote);
  doneNote.done = true;
  // As older firmware left it (tasks-without-notebooks D2).
  store_test::writeAsReceived(s.store, device.random, device.clock.now, doneNote);
  device.clock.now += store_test::kDay;
  ASSERT_TRUE(s.store.createItem(open));
  const PVector<RecordId> any = linkableItems(s.store, bob.id, 0, 10);
  ASSERT_EQ(any.size(), 2u);  // a done task that is also a note stays
  EXPECT_EQ(any[0], open.id);
  EXPECT_EQ(any[1], doneNote.id);
  ASSERT_EQ(linkableItems(s.store, bob.id, kRoleNote, 10).size(), 1u);
  EXPECT_EQ(linkableItems(s.store, bob.id, kRoleTask, 10).size(), 1u);  // only the open task
}

// Spec "Removing a link": both items are kept, and links both ways go.
TEST(PimLinks, RemovingALinkKeepsBothItems) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item fence = store_test::withRoles("Fix fence", kRoleTask);
  Item bob = store_test::withRoles("Bob", kRoleContact);
  Item posts = store_test::withRoles("Fence plan", kRoleNote);
  ASSERT_TRUE(s.store.createItem(fence));
  ASSERT_TRUE(s.store.createItem(bob));
  ASSERT_TRUE(s.store.createItem(posts));
  ASSERT_TRUE(s.store.attach(fence.id, bob.id));
  ASSERT_TRUE(s.store.attach(bob.id, fence.id));  // the other way too, as sync can make
  ASSERT_TRUE(s.store.attach(fence.id, posts.id));

  EXPECT_TRUE(unlinkItems(s.store, fence.id, bob.id));
  const PVector<LinkedItem> left = linkedItems(s.store, fence.id);
  ASSERT_EQ(left.size(), 1u);
  EXPECT_EQ(left[0].id, posts.id);
  EXPECT_NE(s.store.summary(bob.id), nullptr);  // the contact still exists
  EXPECT_TRUE(linkedItems(s.store, bob.id).empty());
  EXPECT_FALSE(unlinkItems(s.store, fence.id, bob.id));  // nothing left to remove
  EXPECT_FALSE(unlinkItems(s.store, bob.id, posts.id));  // never linked
  // Seen from the other end.
  EXPECT_TRUE(unlinkItems(s.store, posts.id, fence.id));
  EXPECT_TRUE(linkedItems(s.store, fence.id).empty());
}
