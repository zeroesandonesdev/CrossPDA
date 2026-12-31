// Notebooks, links, subtasks and tags: specs pim-organisation and pim-links.
#include <gtest/gtest.h>

#include "PimRecords.h"
#include "StoreFixture.h"

using pim::LinkType;

namespace {

RecordId makeNotebook(PimStore& store, const char* name, const RecordId& parent = RecordId{}) {
  RecordId id;
  EXPECT_TRUE(store.createNotebook(name, parent, id));
  return id;
}

RecordId makeItem(PimStore& store, const char* title, uint8_t roles, const RecordId& notebook = RecordId{}) {
  Item item = withRoles(title, roles);
  item.notebook = notebook;
  EXPECT_TRUE(store.createItem(item));
  return item.id;
}

pim::PVector<RecordId> ids(std::initializer_list<RecordId> list) { return pim::PVector<RecordId>(list); }

}  // namespace

TEST(Notebooks, NewStoreHasAnInbox) {
  Device d;
  Device::Session s(d);
  const pim::Notebook* inbox = s.store.notebook(s.store.defaultNotebook());
  ASSERT_NE(inbox, nullptr);
  EXPECT_EQ(inbox->name, "Inbox");
  Device::Session again(d);
  EXPECT_EQ(again.store.childNotebooks(RecordId{}).size(), 1u);
}

// A cut after the Inbox was written but before it became the default.
TEST(Notebooks, MissingDefaultIsRepaired) {
  Device d;
  RecordId kept;
  {
    PimStore store(d.card, d.clock, d.random);
    store.open();
    ASSERT_TRUE(store.createNotebook("Inbox", RecordId{}, kept));
    EXPECT_FALSE(store.setDefaultNotebook(RecordId{}));  // must exist
  }
  Device::Session s(d);
  EXPECT_EQ(s.store.defaultNotebook(), kept);
  EXPECT_EQ(s.store.childNotebooks(RecordId{}).size(), 1u);
  EXPECT_FALSE(s.store.deleteNotebook(kept));
}

TEST(Notebooks, NotebookLoopFromSyncDoesNotHang) {
  Device d;
  RecordId a, b, item;
  {
    Device::Session s(d);
    a = makeNotebook(s.store, "A");
    b = makeNotebook(s.store, "B", a);
    item = makeItem(s.store, "In B", pim::kRoleNote, b);
  }
  // Another copy moved A under B: write that version of A directly.
  {
    pim::VersionClock versions(d.clock);
    pim::Log log(d.card, versions, d.random);
    log.open();
    pim::Notebook looped;
    looped.id = a;
    looped.name = "A";
    looped.parent = b;
    looped.position = 1024;
    pim::Entry entry;
    ASSERT_TRUE(pim::encodeNotebook(looped, entry));
    ASSERT_TRUE(log.append(entry));
  }
  Device::Session s(d);
  EXPECT_EQ(s.store.itemsInNotebook(a), ids({item}));
  EXPECT_LE(s.store.notebookPath(b).size(), 3u);
}

TEST(Notebooks, FourLevelPath) {
  Device d;
  RecordId vps;
  RecordId life, tech, servers;
  {
    Device::Session s(d);
    life = makeNotebook(s.store, "02 LIFE");
    tech = makeNotebook(s.store, "Technology", life);
    servers = makeNotebook(s.store, "Servers & VPS", tech);
    vps = makeNotebook(s.store, "VPS", servers);
  }
  Device::Session s(d);
  EXPECT_EQ(s.store.notebookPath(vps), ids({life, tech, servers, vps}));
}

TEST(Notebooks, CyclesAreRejected) {
  Device d;
  Device::Session s(d);
  RecordId tech = makeNotebook(s.store, "Technology");
  RecordId computers = makeNotebook(s.store, "Computers", tech);
  RecordId server = makeNotebook(s.store, "Server", computers);
  EXPECT_FALSE(s.store.moveNotebook(tech, computers, RecordId{}));
  EXPECT_FALSE(s.store.moveNotebook(tech, server, RecordId{}));
  EXPECT_FALSE(s.store.moveNotebook(tech, tech, RecordId{}));
  EXPECT_EQ(s.store.notebookPath(server), ids({tech, computers, server}));
}

TEST(Notebooks, SiblingsKeepTheirOrder) {
  Device d;
  Device::Session s(d);
  RecordId a = makeNotebook(s.store, "A");
  RecordId b = makeNotebook(s.store, "B");
  RecordId c = makeNotebook(s.store, "C");
  ASSERT_TRUE(s.store.moveNotebook(c, RecordId{}, a));
  RecordId inbox = s.store.defaultNotebook();
  EXPECT_EQ(s.store.childNotebooks(RecordId{}), ids({inbox, c, a, b}));
  for (int i = 0; i < 30; ++i) ASSERT_TRUE(s.store.moveNotebook(i % 2 ? a : b, RecordId{}, i % 2 ? b : a));
  Device::Session again(d);
  EXPECT_EQ(again.store.childNotebooks(RecordId{}), ids({inbox, c, a, b}));
}

TEST(Notebooks, MovingAnItemKeepsItsLinks) {
  Device d;
  Device::Session s(d);
  RecordId life = makeNotebook(s.store, "02 LIFE");
  RecordId home = makeNotebook(s.store, "Home", life);
  RecordId task = makeItem(s.store, "Fix fence", pim::kRoleTask);
  RecordId note = makeItem(s.store, "Fencing ideas", pim::kRoleNote);
  ASSERT_TRUE(s.store.attach(task, note));
  Item edit = fetch(s.store, note);
  edit.notebook = home;
  ASSERT_TRUE(s.store.saveItem(edit));
  EXPECT_EQ(s.store.itemsInNotebook(home), ids({note}));
  EXPECT_TRUE(s.store.itemsInNotebook(s.store.defaultNotebook(), pim::kRoleNote).empty());
  ASSERT_EQ(s.store.linksOf(note).size(), 1u);
  EXPECT_EQ(s.store.linksOf(note)[0].other, task);
}

TEST(Notebooks, ParentIncludesChildrenAndFiltersByRole) {
  Device d;
  Device::Session s(d);
  RecordId tech = makeNotebook(s.store, "Technology");
  RecordId computers = makeNotebook(s.store, "Computers", tech);
  RecordId server = makeNotebook(s.store, "Server", computers);
  RecordId note = makeItem(s.store, "Note", pim::kRoleNote, tech);
  RecordId contact = makeItem(s.store, "Contact", pim::kRoleContact, server);
  makeItem(s.store, "Task", pim::kRoleTask, server);  // in no notebook (tasks-without-notebooks D1)
  pim::PVector<RecordId> all = s.store.itemsInNotebook(tech);
  EXPECT_EQ(all.size(), 2u);
  EXPECT_TRUE(contains(all, note));
  EXPECT_TRUE(contains(all, contact));
  EXPECT_EQ(s.store.itemsInNotebook(tech, pim::kRoleContact), ids({contact}));
  EXPECT_TRUE(s.store.itemsInNotebook(tech, pim::kRoleTask).empty());
  EXPECT_EQ(s.store.itemsInNotebook(tech, 0xFF, true), ids({note}));
}

TEST(Notebooks, QuickCaptureGoesToTheDefault) {
  Device d;
  Device::Session s(d);
  RecordId inbox = makeNotebook(s.store, "01 INBOX");
  ASSERT_TRUE(s.store.setDefaultNotebook(inbox));
  RecordId item = makeItem(s.store, "Call Bob", pim::kRoleNote);
  EXPECT_EQ(s.store.summary(item)->notebook, inbox);
  // A new task is in no notebook (tasks-without-notebooks D1).
  RecordId task = makeItem(s.store, "Pay tax", pim::kRoleTask, inbox);
  EXPECT_TRUE(pim::isZeroId(s.store.summary(task)->notebook));
  EXPECT_TRUE(pim::isZeroId(s.store.notebookOf(*s.store.summary(task))));
}

// tasks-without-notebooks D1, every role mix against the shared rules.
TEST(Notebooks, WhichItemsAreInANotebook) {
  for (unsigned roles = 0; roles < 64; ++roles) {
    const uint8_t r = static_cast<uint8_t>(roles);
    const bool task = (r & pim::kRoleTask) != 0;
    const bool expected = (r & pim::kNoNotebookRoles) == 0 &&
                          ((r & (pim::kRoleNote | pim::kRoleContact)) != 0 || (!task && (r & pim::kRoleEvent) != 0));
    EXPECT_EQ(pim::inNotebook(r), expected) << roles;
    Item item = withRoles("x", r);
    EXPECT_EQ(pim::validateItem(item) == pim::ItemError::TaskMixed,
              task && (r & (pim::kRoleNote | pim::kRoleContact)) != 0)
        << roles;
  }
  EXPECT_FALSE(pim::inNotebook(64));
  EXPECT_TRUE(pim::inNotebook(64 | pim::kRoleNote));
}

// A notebook holding only tasks saved by older firmware can be deleted.
TEST(Notebooks, OldTasksBlockNoNotebook) {
  Device d;
  Device::Session s(d);
  RecordId old = makeNotebook(s.store, "Old jobs");
  Item task = withRoles("Paint shed", pim::kRoleTask);
  task.notebook = old;
  writeAsReceived(s.store, d.random, d.clock.now, task);
  EXPECT_EQ(s.store.summary(task.id)->notebook, old);  // held as received
  EXPECT_TRUE(s.store.itemsInNotebook(old, 0xFF, true, PimStore::Hidden::Include).empty());
  EXPECT_TRUE(s.store.deleteNotebook(old));
  EXPECT_NE(s.store.summary(task.id), nullptr);
}

TEST(Notebooks, OnlyEmptyNonDefaultNotebooksCanBeDeleted) {
  Device d;
  Device::Session s(d);
  RecordId kids = makeNotebook(s.store, "Kids");
  RecordId note = makeItem(s.store, "School run", pim::kRoleNote, kids);
  EXPECT_FALSE(s.store.deleteNotebook(kids));
  EXPECT_NE(s.store.notebook(kids), nullptr);
  EXPECT_NE(s.store.summary(note), nullptr);

  RecordId parent = makeNotebook(s.store, "Parent");
  makeNotebook(s.store, "Child", parent);
  EXPECT_FALSE(s.store.deleteNotebook(parent));
  EXPECT_FALSE(s.store.deleteNotebook(s.store.defaultNotebook()));

  // A trashed item doesn't keep the notebook; restored, it shows in the default.
  ASSERT_TRUE(s.store.trashItem(note));
  ASSERT_TRUE(s.store.deleteNotebook(kids));
  ASSERT_TRUE(s.store.restoreItem(note));
  EXPECT_TRUE(contains(s.store.itemsInNotebook(s.store.defaultNotebook()), note));
  Device::Session again(d);
  EXPECT_EQ(again.store.notebook(kids), nullptr);
}

TEST(Links, AttachedNoteSeenFromBothSides) {
  Device d;
  RecordId task, note;
  {
    Device::Session s(d);
    task = makeItem(s.store, "Fix fence", pim::kRoleTask);
    note = makeItem(s.store, "Fencing ideas", pim::kRoleNote);
    ASSERT_TRUE(s.store.attach(task, note));
    EXPECT_FALSE(s.store.attach(task, task));
  }
  Device::Session s(d);
  pim::PVector<PimStore::LinkView> fromNote = s.store.linksOf(note);
  ASSERT_EQ(fromNote.size(), 1u);
  EXPECT_EQ(fromNote[0].other, task);
  EXPECT_EQ(fromNote[0].type, LinkType::Attached);
  EXPECT_FALSE(fromNote[0].outgoing);
  pim::PVector<PimStore::LinkView> fromTask = s.store.linksOf(task);
  ASSERT_EQ(fromTask.size(), 1u);
  EXPECT_TRUE(fromTask[0].outgoing);
}

TEST(Links, OneNoteTwoTasksAndNoDuplicates) {
  Device d;
  Device::Session s(d);
  RecordId fix = makeItem(s.store, "Fix fence", pim::kRoleTask);
  RecordId order = makeItem(s.store, "Order posts", pim::kRoleTask);
  RecordId note = makeItem(s.store, "Fencing ideas", pim::kRoleNote);
  ASSERT_TRUE(s.store.attach(fix, note));
  ASSERT_TRUE(s.store.attach(order, note));
  ASSERT_TRUE(s.store.attach(fix, note));  // again: still one link
  ASSERT_TRUE(s.store.attach(note, fix));  // the other way round: still one
  EXPECT_EQ(s.store.linksOf(fix).size(), 1u);
  EXPECT_EQ(s.store.linksOf(note).size(), 2u);

  Item edit = fetch(s.store, note);
  edit.body = "Oak posts";
  ASSERT_TRUE(s.store.saveItem(edit));
  for (const RecordId& task : {fix, order}) {
    EXPECT_EQ(fetch(s.store, s.store.linksOf(task)[0].other).body, "Oak posts");
  }
}

TEST(Links, ScheduledTaskKeepsItsNote) {
  Device d;
  Device::Session s(d);
  RecordId task = makeItem(s.store, "Fix fence", pim::kRoleTask);
  RecordId note = makeItem(s.store, "Fencing ideas", pim::kRoleNote);
  ASSERT_TRUE(s.store.attach(task, note));
  Item edit = fetch(s.store, task);
  pim::addRole(edit, pim::kRoleEvent);
  edit.startDate = 20270102;
  edit.startTime = 600;
  ASSERT_TRUE(s.store.saveItem(edit));
  EXPECT_TRUE(contains(s.store.eventsOn(20270102), task));
  ASSERT_EQ(s.store.linksOf(task).size(), 1u);
  EXPECT_EQ(s.store.linksOf(task)[0].other, note);
}

TEST(Subtasks, OrderedStepsAndProgress) {
  Device d;
  RecordId fix, measure, buy, ask;
  {
    Device::Session s(d);
    fix = makeItem(s.store, "Fix fence", pim::kRoleTask);
    measure = makeItem(s.store, "Measure gap", pim::kRoleTask);
    buy = makeItem(s.store, "Buy posts", pim::kRoleTask);
    ask = makeItem(s.store, "Ask Bob", pim::kRoleTask);
    for (const RecordId& child : {measure, buy, ask}) ASSERT_TRUE(s.store.addSubtask(fix, child, RecordId{}));
    Item done = fetch(s.store, measure);
    pim::setDone(done, true, d.clock.now);
    ASSERT_TRUE(s.store.saveItem(done));
  }
  Device::Session s(d);
  EXPECT_EQ(s.store.subtasks(fix), ids({measure, buy, ask}));
  EXPECT_EQ(s.store.parentOf(buy), fix);
  PimStore::Progress p = s.store.progress(fix);
  EXPECT_EQ(p.subtasks, 3u);
  EXPECT_EQ(p.done, 1u);
  EXPECT_FALSE(s.store.summary(fix)->is(pim::ItemSummary::kDone));

  // Reorder, then move one to another parent.
  ASSERT_TRUE(s.store.addSubtask(fix, ask, measure));
  EXPECT_EQ(s.store.subtasks(fix), ids({ask, measure, buy}));
  RecordId other = makeItem(s.store, "Other", pim::kRoleTask);
  ASSERT_TRUE(s.store.addSubtask(other, buy, RecordId{}));
  EXPECT_EQ(s.store.subtasks(fix), ids({ask, measure}));
  EXPECT_EQ(s.store.parentOf(buy), other);
  ASSERT_TRUE(s.store.removeFromParent(buy));
  EXPECT_EQ(s.store.parentOf(buy), RecordId{});
}

TEST(Subtasks, CycleRejectedAndNestingAllowed) {
  Device d;
  Device::Session s(d);
  RecordId fix = makeItem(s.store, "Fix fence", pim::kRoleTask);
  RecordId buy = makeItem(s.store, "Buy posts", pim::kRoleTask);
  RecordId shop = makeItem(s.store, "Find a shop", pim::kRoleTask);
  RecordId note = makeItem(s.store, "A note", pim::kRoleNote);
  ASSERT_TRUE(s.store.addSubtask(fix, buy, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(buy, shop, RecordId{}));  // nested
  EXPECT_FALSE(s.store.addSubtask(buy, fix, RecordId{}));
  EXPECT_FALSE(s.store.addSubtask(shop, fix, RecordId{}));
  EXPECT_FALSE(s.store.addSubtask(fix, note, RecordId{}));  // not a task
  EXPECT_EQ(s.store.parentOf(fix), RecordId{});
}

TEST(Subtasks, RepeatedReordersRespaceTheSubtasks) {
  Device d;
  RecordId parent, a, b, c;
  {
    Device::Session s(d);
    parent = makeItem(s.store, "Parent", pim::kRoleTask);
    a = makeItem(s.store, "A", pim::kRoleTask);
    b = makeItem(s.store, "B", pim::kRoleTask);
    c = makeItem(s.store, "C", pim::kRoleTask);
    for (const RecordId& child : {a, b, c}) ASSERT_TRUE(s.store.addSubtask(parent, child, RecordId{}));
    for (int i = 0; i < 30; ++i) ASSERT_TRUE(s.store.addSubtask(parent, i % 2 ? a : b, i % 2 ? b : a));
  }
  Device::Session s(d);
  EXPECT_EQ(s.store.subtasks(parent), ids({a, b, c}));
}

TEST(Tags, TaggingAndCaseInsensitiveNames) {
  Device d;
  RecordId fix;
  {
    Device::Session s(d);
    fix = makeItem(s.store, "Fix fence", pim::kRoleTask);
    ASSERT_TRUE(s.store.tagItem(fix, "Urgent"));
    ASSERT_TRUE(s.store.tagItem(fix, "Weekend"));
    ASSERT_TRUE(s.store.tagItem(fix, "urgent"));  // the existing tag
  }
  Device::Session s(d);
  const RecordId urgent = s.store.findTag("URGENT");
  ASSERT_FALSE(pim::isZeroId(urgent));
  EXPECT_EQ(s.store.tag(urgent)->name, "Urgent");
  EXPECT_EQ(s.store.tagsOf(fix).size(), 2u);
  EXPECT_EQ(s.store.itemsWithTag(urgent), ids({fix}));
  RecordId other = makeItem(s.store, "Bins", pim::kRoleTask);
  ASSERT_TRUE(s.store.tagItem(other, "urgent"));
  EXPECT_EQ(s.store.itemsWithTag(urgent).size(), 2u);
  ASSERT_TRUE(s.store.untagItem(fix, urgent));
  EXPECT_EQ(s.store.itemsWithTag(urgent), ids({other}));
}

TEST(Cascades, DeletingAnAttachedNote) {
  Device d;
  RecordId task, note;
  {
    Device::Session s(d);
    task = makeItem(s.store, "Fix fence", pim::kRoleTask);
    note = makeItem(s.store, "Fencing ideas", pim::kRoleNote);
    ASSERT_TRUE(s.store.attach(task, note));
    ASSERT_TRUE(s.store.tagItem(note, "Ideas"));
    ASSERT_TRUE(s.store.deleteItem(note));
    EXPECT_NE(s.store.summary(task), nullptr);
    EXPECT_TRUE(s.store.linksOf(task).empty());
  }
  Device::Session s(d);
  EXPECT_NE(s.store.summary(task), nullptr);
  EXPECT_TRUE(s.store.linksOf(task).empty());
  EXPECT_TRUE(s.store.itemsWithTag(s.store.findTag("Ideas")).empty());
}

TEST(Cascades, DeletingAParentTask) {
  Device d;
  Device::Session s(d);
  RecordId fix = makeItem(s.store, "Fix fence", pim::kRoleTask);
  RecordId buy = makeItem(s.store, "Buy posts", pim::kRoleTask);
  ASSERT_TRUE(s.store.addSubtask(fix, buy, RecordId{}));
  ASSERT_TRUE(s.store.deleteItem(fix));
  ASSERT_NE(s.store.summary(buy), nullptr);
  EXPECT_TRUE(s.store.summary(buy)->has(pim::kRoleTask));
  EXPECT_EQ(s.store.parentOf(buy), RecordId{});
  Device::Session again(d);
  EXPECT_EQ(again.store.parentOf(buy), RecordId{});
}

// Spec pim-store, "Undo a mis-tap" (task 5.6).
TEST(TrashLinks, UndoAMisTap) {
  Device d;
  Device::Session s(d);
  RecordId task = makeItem(s.store, "Fix fence", pim::kRoleTask);
  RecordId note = makeItem(s.store, "Fencing ideas", pim::kRoleNote);
  ASSERT_TRUE(s.store.attach(task, note));
  ASSERT_TRUE(s.store.trashItem(note));
  EXPECT_TRUE(s.store.linksOf(task).empty());
  ASSERT_TRUE(s.store.restoreItem(note));
  EXPECT_TRUE(contains(s.store.itemsInNotebook(s.store.defaultNotebook()), note));
  ASSERT_EQ(s.store.linksOf(task).size(), 1u);
  EXPECT_EQ(s.store.linksOf(task)[0].other, note);
}

// Spec pim-store, "Trashed parent" (task 5.6).
TEST(TrashLinks, TrashedParent) {
  Device d;
  Device::Session s(d);
  RecordId fix = makeItem(s.store, "Fix fence", pim::kRoleTask);
  RecordId buy = makeItem(s.store, "Buy posts", pim::kRoleTask);
  ASSERT_TRUE(s.store.addSubtask(fix, buy, RecordId{}));
  ASSERT_TRUE(s.store.trashItem(fix));
  EXPECT_EQ(s.store.parentOf(buy), RecordId{});
  ASSERT_TRUE(s.store.restoreItem(fix));
  EXPECT_EQ(s.store.parentOf(buy), fix);
  ASSERT_TRUE(s.store.trashItem(fix));
  ASSERT_TRUE(s.store.deleteItem(fix));  // permanently, from the trash
  EXPECT_EQ(s.store.parentOf(buy), RecordId{});
}

TEST(RecordCodec, UnknownFieldsAndLinkTypesSurvive) {
  pim::Link link;
  link.id[0] = 1;
  link.from[0] = 2;
  link.to[0] = 3;
  link.type = 9;  // a type from a newer version
  link.unknown.push_back({40, {5}});
  pim::Entry entry;
  ASSERT_TRUE(pim::encodeLink(link, entry));
  std::vector<uint8_t> bytes;
  ASSERT_TRUE(pim::encodeEntry(entry, bytes));
  pim::EntryHeader header;
  ASSERT_EQ(pim::checkEntry(bytes.data(), bytes.size(), header), pim::DecodeResult::Ok);
  pim::Link out;
  EXPECT_EQ(pim::decodeLink(bytes.data(), header, out), 0u);
  EXPECT_EQ(out.type, 9);
  EXPECT_EQ(out.to, link.to);
  ASSERT_EQ(out.unknown.size(), 1u);
  EXPECT_EQ(out.unknown[0].tag, 40);
}

// The organiser learns words from saves through these hooks (pim-apps-ui D12).
TEST(Notebooks, SaveHooksSeeEachVersion) {
  Device d;
  Device::Session s(d);
  std::vector<std::pair<std::string, std::string>> items;
  std::vector<std::pair<std::string, std::string>> names;
  s.store.setSaveHooks(
      [&items](const pim::Item* before, const pim::Item& after) {
        items.emplace_back(before ? before->title.c_str() : "-", after.title.c_str());
      },
      [&names](const pim::PString& before, const pim::PString& after) {
        names.emplace_back(before.c_str(), after.c_str());
      });
  Item item = withRoles("Fence", pim::kRoleNote);
  ASSERT_TRUE(s.store.createItem(item));
  item.title = "Gate";
  ASSERT_TRUE(s.store.saveItem(item));
  const RecordId nb = makeNotebook(s.store, "Garden");
  ASSERT_TRUE(s.store.renameNotebook(nb, "Yard"));
  using Pairs = std::vector<std::pair<std::string, std::string>>;
  EXPECT_EQ(items, (Pairs{{"-", "Fence"}, {"Fence", "Gate"}}));
  EXPECT_EQ(names, (Pairs{{"", "Garden"}, {"Garden", "Yard"}}));
}
