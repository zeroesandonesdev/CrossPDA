#include <gtest/gtest.h>

#include <algorithm>
#include <random>
#include <string>
#include <type_traits>

#include "StoreFixture.h"

using pim::Item;
using pim::PimStore;
using pim::PString;
using pim::RecordId;

// One store owns the log file, so copies must not exist.
TEST(PimStore, IsNotCopyable) {
  EXPECT_FALSE(std::is_copy_constructible_v<PimStore>);
  EXPECT_FALSE(std::is_copy_assignable_v<PimStore>);
}

TEST(Items, NewItemRecordsItsTimes) {
  Device d;
  Device::Session s(d);
  Item item = withRoles("Fix fence", pim::kRoleTask);
  ASSERT_TRUE(s.store.createItem(item));
  Item got = fetch(s.store, item.id);
  EXPECT_EQ(got.title, "Fix fence");
  EXPECT_TRUE(got.body.empty());
  EXPECT_EQ(got.created, d.clock.now);
  EXPECT_EQ(got.changed, d.clock.now);
}

TEST(Items, EditingChangesTheChangedTimeOnly) {
  Device d;
  Item item = withRoles("Fix fence", pim::kRoleNote);
  const int64_t yesterday = d.clock.now;
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(item));
  }
  d.clock.now += kDay;
  Device::Session s(d);
  Item edit = fetch(s.store, item.id);
  edit.body = "Posts and rails";
  edit.created = 0;  // ignored: the stored created time is kept
  ASSERT_TRUE(s.store.saveItem(edit));
  Device::Session again(d);
  Item got = fetch(again.store, item.id);
  EXPECT_EQ(got.body, "Posts and rails");
  EXPECT_EQ(got.created, yesterday);
  EXPECT_EQ(got.changed, d.clock.now);
}

TEST(Items, LargeBodyAndLongTitleAreKeptExactly) {
  Device d;
  PString body;
  while (body.size() < 300 * 1024) body += "Zäune und Pfähle — ";
  PString title(255, 'x');
  title.replace(0, 3, "\xC3\xA9t");  // UTF-8
  Item item = withRoles("", pim::kRoleNote);
  item.title = title;
  item.body = body;
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(item));
  }
  Device::Session s(d);
  Item got = fetch(s.store, item.id);
  EXPECT_EQ(got.body, body);
  EXPECT_EQ(got.title, title);
}

TEST(Items, BodiesOverTheBudgetAreReadFromTheCard) {
  Device d;
  Item small = withRoles("Small", pim::kRoleNote);
  small.body = "tiny";
  Item big = withRoles("Big", pim::kRoleNote);
  big.body = PString(2000, 'b');
  {
    Device::Session s(d, 100);
    ASSERT_TRUE(s.store.createItem(small));
    ASSERT_TRUE(s.store.createItem(big));
    EXPECT_FALSE(s.store.bodyIsCached(big.id));
    EXPECT_EQ(fetch(s.store, big.id).body, big.body);
  }
  Device::Session s(d, 100);
  EXPECT_EQ(s.store.cachedBodyBytes(), 4u);
  EXPECT_TRUE(s.store.bodyIsCached(small.id));
  EXPECT_FALSE(s.store.bodyIsCached(big.id));
  EXPECT_EQ(s.store.summary(big.id)->bodyLength, 2000u);
  PString body;
  ASSERT_TRUE(s.store.getBody(big.id, body));
  EXPECT_EQ(body, big.body);
  ASSERT_TRUE(s.store.getBody(small.id, body));
  EXPECT_EQ(body, "tiny");
}

TEST(Items, ClearingTheBodySavesItEmpty) {
  Device d;
  Device::Session s(d, 100);
  Item big = withRoles("Big", pim::kRoleNote);
  big.body = PString(2000, 'b');
  ASSERT_TRUE(s.store.createItem(big));
  Item edit = fetch(s.store, big.id);
  edit.body.clear();
  ASSERT_TRUE(s.store.saveItem(edit));
  Device::Session again(d, 100);
  EXPECT_TRUE(fetch(again.store, big.id).body.empty());
  EXPECT_EQ(again.store.summary(big.id)->bodyLength, 0u);
}

// tasks-without-notebooks D2: a task is never a note or a contact.
TEST(Roles, ANoteCannotBecomeATask) {
  Device d;
  Device::Session s(d);
  Item note = withRoles("Fencing ideas", pim::kRoleNote);
  note.body = "Use oak";
  ASSERT_TRUE(s.store.createItem(note));
  pim::addRole(note, pim::kRoleTask);
  EXPECT_FALSE(s.store.saveItem(note));
  EXPECT_EQ(s.store.lastError(), pim::ItemError::TaskMixed);
  Item got = fetch(s.store, note.id);
  EXPECT_EQ(got.roles, pim::kRoleNote);
  EXPECT_EQ(got.body, "Use oak");
  Item contact = withRoles("Dave", pim::kRoleTask | pim::kRoleContact);
  EXPECT_FALSE(s.store.createItem(contact));
  EXPECT_EQ(s.store.lastError(), pim::ItemError::TaskMixed);
  EXPECT_EQ(s.store.itemsWithRole(0xFF).size(), 1u);
}

// A task given a time stays one item (tasks-without-notebooks D3).
TEST(Roles, ATaskWithATimeIsOneItem) {
  Device d;
  Device::Session s(d);
  Item task = withRoles("Fix fence", pim::kRoleTask);
  ASSERT_TRUE(s.store.createItem(task));
  pim::addRole(task, pim::kRoleEvent);
  task.startDate = 20270102;
  task.startTime = 600;
  ASSERT_TRUE(s.store.saveItem(task));
  EXPECT_EQ(fetch(s.store, task.id).roles, pim::kRoleTask | pim::kRoleEvent);
  EXPECT_TRUE(pim::isZeroId(fetch(s.store, task.id).notebook));
  pim::removeRole(task, pim::kRoleEvent);
  ASSERT_TRUE(s.store.saveItem(task));
  EXPECT_EQ(fetch(s.store, task.id).roles, pim::kRoleTask);
  EXPECT_EQ(s.store.itemsWithRole(0xFF).size(), 1u);
}

TEST(Roles, SchedulingATaskKeepsItOneItem) {
  Device d;
  Device::Session s(d);
  Item task = withRoles("Fix fence", pim::kRoleTask);
  ASSERT_TRUE(s.store.createItem(task));
  pim::addRole(task, pim::kRoleEvent);
  task.startDate = 20270102;
  task.startTime = 600;
  ASSERT_TRUE(s.store.saveItem(task));
  EXPECT_TRUE(contains(s.store.itemsWithRole(pim::kRoleTask), task.id));
  EXPECT_TRUE(contains(s.store.itemsWithRole(pim::kRoleEvent), task.id));
  EXPECT_EQ(s.store.itemsWithRole(0xFF).size(), 1u);
}

TEST(Roles, RemovingARoleDiscardsOnlyItsFields) {
  Device d;
  Device::Session s(d);
  Item item = withRoles("Fix fence", pim::kRoleTask | pim::kRoleEvent);
  item.body = "Body";
  item.priority = 3;
  item.startDate = 20270102;
  item.startTime = 600;
  item.location = "Field";
  item.unknown.push_back({800, {1, 2}});  // an event field from a newer version
  ASSERT_TRUE(s.store.createItem(item));

  pim::removeRole(item, pim::kRoleEvent);
  ASSERT_TRUE(s.store.saveItem(item));
  Item got = fetch(s.store, item.id);
  EXPECT_TRUE(got.has(pim::kRoleTask));
  EXPECT_FALSE(got.has(pim::kRoleEvent));
  EXPECT_EQ(got.body, "Body");
  EXPECT_EQ(got.priority, 3);
  EXPECT_TRUE(got.unknown.empty());

  pim::addRole(got, pim::kRoleEvent);
  EXPECT_FALSE(got.startTime.has_value());
  EXPECT_EQ(got.startDate, 0u);
  EXPECT_TRUE(got.location.empty());
}

TEST(Notes, MovingANoteUp) {
  Device d;
  Device::Session s(d);
  Item a = withRoles("A", pim::kRoleNote), b = withRoles("B", pim::kRoleNote), c = withRoles("C", pim::kRoleNote);
  ASSERT_TRUE(s.store.createItem(a));
  ASSERT_TRUE(s.store.createItem(b));
  ASSERT_TRUE(s.store.createItem(c));
  ASSERT_TRUE(s.store.moveNoteBefore(c.id, a.id));
  pim::PVector<RecordId> expected;
  expected.push_back(c.id);
  expected.push_back(a.id);
  expected.push_back(b.id);
  EXPECT_EQ(s.store.notesInNotebook(s.store.defaultNotebook()), expected);
  Device::Session again(d);
  EXPECT_EQ(again.store.notesInNotebook(again.store.defaultNotebook()), expected);
}

TEST(Notes, RepeatedMovesRespaceTheNotebook) {
  Device d;
  Device::Session s(d);
  Item a = withRoles("A", pim::kRoleNote), b = withRoles("B", pim::kRoleNote);
  ASSERT_TRUE(s.store.createItem(a));
  ASSERT_TRUE(s.store.createItem(b));
  for (int i = 0; i < 40; ++i) {
    // Each move puts one before the other, halving the space below it, so the
    // notebook has to be spaced out again along the way.
    ASSERT_TRUE(s.store.moveNoteBefore(i % 2 ? a.id : b.id, i % 2 ? b.id : a.id));
  }
  pim::PVector<RecordId> order = s.store.notesInNotebook(s.store.defaultNotebook());
  ASSERT_EQ(order.size(), 2u);
  EXPECT_EQ(order[0], a.id);  // the last move (i = 39) put A first
  EXPECT_GT(s.store.summary(a.id)->notePosition, 0);
}

TEST(Tasks, CompletingATask) {
  Device d;
  Device::Session s(d);
  Item task = withRoles("Fix fence", pim::kRoleTask);
  task.priority = 2;
  task.dueDate = 20270108;
  ASSERT_TRUE(s.store.createItem(task));
  pim::setDone(task, true, d.clock.now);
  ASSERT_TRUE(s.store.saveItem(task));
  Item got = fetch(s.store, task.id);
  EXPECT_TRUE(got.done);
  EXPECT_EQ(got.completedAt, d.clock.now);
  EXPECT_EQ(got.priority, 2);
  EXPECT_EQ(got.dueDate, 20270108u);
  pim::setDone(got, false, d.clock.now);
  EXPECT_FALSE(got.completedAt.has_value());
}

TEST(Tasks, FloatingTaskCarriesForward) {
  Device d;
  Device::Session s(d);
  Item floating = withRoles("Call plumber", pim::kRoleTask);
  floating.floating = true;
  floating.dueDate = 20270104;  // Monday
  Item fixed = withRoles("Bins", pim::kRoleTask);
  fixed.dueDate = 20270104;
  ASSERT_TRUE(s.store.createItem(floating));
  ASSERT_TRUE(s.store.createItem(fixed));
  pim::PVector<RecordId> wednesday = s.store.tasksDueOn(20270106);
  EXPECT_TRUE(contains(wednesday, floating.id));
  EXPECT_FALSE(contains(wednesday, fixed.id));
  EXPECT_EQ(fetch(s.store, floating.id).dueDate, 20270104u);
  EXPECT_FALSE(contains(s.store.tasksDueOn(20270103), floating.id));
  pim::setDone(floating, true, d.clock.now);
  ASSERT_TRUE(s.store.saveItem(floating));
  EXPECT_FALSE(contains(s.store.tasksDueOn(20270106), floating.id));
}

TEST(Tasks, DefaultPriorityAndRangeChecked) {
  Device d;
  Device::Session s(d);
  Item task = withRoles("Fix fence", pim::kRoleTask);
  ASSERT_TRUE(s.store.createItem(task));
  EXPECT_EQ(fetch(s.store, task.id).priority, 1);
  task.priority = 6;
  EXPECT_FALSE(s.store.saveItem(task));
  EXPECT_EQ(s.store.lastError(), pim::ItemError::BadPriority);
}

TEST(Events, MultiDayAllDayEvent) {
  Device d;
  Device::Session s(d);
  Item event = withRoles("Holiday", pim::kRoleEvent);
  event.allDay = true;
  event.startDate = 20270801;
  event.endDate = 20270808;
  ASSERT_TRUE(s.store.createItem(event));
  Device::Session again(d);
  Item got = fetch(again.store, event.id);
  EXPECT_TRUE(got.allDay);
  EXPECT_EQ(got.startDate, 20270801u);
  EXPECT_EQ(got.endDate, 20270808u);
  for (uint32_t day = 20270801; day <= 20270808; ++day) EXPECT_TRUE(contains(again.store.eventsOn(day), event.id));
  EXPECT_FALSE(contains(again.store.eventsOn(20270731), event.id));
  EXPECT_FALSE(contains(again.store.eventsOn(20270809), event.id));
}

TEST(Events, EndBeforeStartIsRejected) {
  Device d;
  Device::Session s(d);
  Item event = withRoles("Training", pim::kRoleEvent);
  event.startDate = 20270105;
  event.startTime = 18 * 60;
  event.endTime = 19 * 60;
  ASSERT_TRUE(s.store.createItem(event));
  Item bad = event;
  bad.endTime = 17 * 60;
  EXPECT_FALSE(s.store.saveItem(bad));
  EXPECT_EQ(s.store.lastError(), pim::ItemError::EndBeforeStart);
  bad = event;
  bad.endDate = 20270104;
  EXPECT_FALSE(s.store.saveItem(bad));
  EXPECT_EQ(fetch(s.store, event.id).endTime, 19 * 60);
  // A later day may end at an earlier time of day.
  Item overnight = event;
  overnight.endDate = 20270106;
  overnight.endTime = 60;
  EXPECT_TRUE(s.store.saveItem(overnight));
}

TEST(Events, LocationZoneAndAlarmsAreKept) {
  Device d;
  Item event = withRoles("Training", pim::kRoleEvent);
  event.startDate = 20270105;
  event.startTime = 600;
  event.location = "Club";
  event.alarms.push_back(10);
  event.alarms.push_back(1440);
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(event));
  }
  Device::Session s(d);
  Item got = fetch(s.store, event.id);
  EXPECT_EQ(got.location, "Club");
  EXPECT_TRUE(got.timeZone.empty());
  EXPECT_EQ(got.startTime, 600);
  ASSERT_EQ(got.alarms.size(), 2u);
  EXPECT_EQ(got.alarms[0], 10u);
  EXPECT_EQ(got.alarms[1], 1440u);
}

TEST(Contacts, LabelledPhonesBirthdayAndPrivate) {
  Device d;
  Item contact = withRoles("Bob", pim::kRoleContact);
  contact.firstName = "Bob";
  contact.phones.push_back({static_cast<uint8_t>(pim::PhoneLabel::Mobile), "07700 900123"});
  contact.phones.push_back({static_cast<uint8_t>(pim::PhoneLabel::Work), "020 7946 0000"});
  contact.birthday = 314;  // 14 March, no year
  contact.isPrivate = true;
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(contact));
  }
  Device::Session s(d);
  Item got = fetch(s.store, contact.id);
  ASSERT_EQ(got.phones.size(), 2u);
  EXPECT_EQ(got.phones[0].label, static_cast<uint8_t>(pim::PhoneLabel::Mobile));
  EXPECT_EQ(got.phones[0].text, "07700 900123");
  EXPECT_EQ(got.phones[1].label, static_cast<uint8_t>(pim::PhoneLabel::Work));
  EXPECT_EQ(got.birthday, 314u);
  EXPECT_TRUE(got.isPrivate);
  // Private: listed only once private records are shown.
  EXPECT_FALSE(contains(s.store.itemsWithRole(pim::kRoleContact), contact.id));
  s.store.setPrivateShown(true);
  EXPECT_TRUE(contains(s.store.itemsWithRole(pim::kRoleContact), contact.id));

  Item bad = got;
  bad.birthday = 230;  // 30 February
  EXPECT_FALSE(s.store.saveItem(bad));
}

// Design D4: the list sorts on the summary, so it marks the last name.
TEST(Contacts, SummaryMarksTheLastName) {
  Device d;
  Device::Session s(d);
  Item bob = withRoles("Bob Smith", pim::kRoleContact);
  bob.firstName = "Bob";
  bob.lastName = "Smith";
  ASSERT_TRUE(s.store.createItem(bob));
  EXPECT_EQ(s.store.summary(bob.id)->lastNameAt, 4u);
  Item only = withRoles("Smith", pim::kRoleContact);  // no first name
  only.lastName = "Smith";
  ASSERT_TRUE(s.store.createItem(only));
  EXPECT_EQ(s.store.summary(only.id)->lastNameAt, 0u);
  Item renamed = withRoles("Robert Smithson", pim::kRoleContact);  // title not ending in the last name
  renamed.lastName = "Smith";
  ASSERT_TRUE(s.store.createItem(renamed));
  EXPECT_EQ(s.store.summary(renamed.id)->lastNameAt, 0u);
}

TEST(Contacts, RenamingACustomLabelKeepsValues) {
  Device d;
  Item contact = withRoles("Bob", pim::kRoleContact);
  contact.custom[0] = "Wednesday group";
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(contact));
    EXPECT_TRUE(s.store.customLabel(0).empty());  // the screens show their default
    ASSERT_TRUE(s.store.setCustomLabel(0, "Club"));
  }
  Device::Session s(d);
  EXPECT_EQ(s.store.customLabel(0), "Club");
  EXPECT_TRUE(s.store.customLabel(1).empty());
  EXPECT_EQ(fetch(s.store, contact.id).custom[0], "Wednesday group");
}

TEST(Source, SharedEmailAndEditingKeepsIt) {
  Device d;
  Device::Session s(d);
  Item note = withRoles("Fence quote", pim::kRoleNote);
  note.sourceKind = static_cast<uint8_t>(pim::SourceKind::Email);
  note.sourceFrom = "Bob Smith";
  note.sourceDate = 1796256000000;  // 3 December 2026
  note.sourceReference = "<abc@example.com>";
  ASSERT_TRUE(s.store.createItem(note));
  note.body = "Edited";
  ASSERT_TRUE(s.store.saveItem(note));
  Item got = fetch(s.store, note.id);
  EXPECT_EQ(got.sourceKind, static_cast<uint8_t>(pim::SourceKind::Email));
  EXPECT_EQ(got.sourceFrom, "Bob Smith");
  EXPECT_EQ(got.sourceDate, 1796256000000);
  EXPECT_EQ(got.sourceReference, "<abc@example.com>");
}

TEST(Store, UnknownFieldsAreWrittenBack) {
  Device d;
  Item item = withRoles("Old title", pim::kRoleNote);
  item.unknown.push_back({60, {9, 8, 7}});
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(item));
  }
  {
    Device::Session s(d);
    Item edit = fetch(s.store, item.id);
    edit.title = "New title";
    ASSERT_TRUE(s.store.saveItem(edit));
  }
  Device::Session s(d);
  Item got = fetch(s.store, item.id);
  EXPECT_EQ(got.title, "New title");
  ASSERT_EQ(got.unknown.size(), 1u);
  EXPECT_EQ(got.unknown[0].tag, 60);
  EXPECT_EQ(got.unknown[0].value, (pim::PVector<uint8_t>{9, 8, 7}));
}

TEST(Store, DeletedItemLeavesAMarker) {
  Device d;
  Item item = withRoles("Old", pim::kRoleTask);
  uint64_t versionBefore = 0;
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(item));
    versionBefore = s.store.storeLog().find(item.id)->version;
    ASSERT_TRUE(s.store.deleteItem(item.id));
    EXPECT_TRUE(s.store.itemsWithRole(0xFF).empty());
  }
  Device::Session s(d);
  EXPECT_EQ(s.store.summary(item.id), nullptr);
  EXPECT_TRUE(s.store.itemsWithRole(0xFF).empty());
  EXPECT_TRUE(s.store.trash().empty());
  const pim::LogSlot* marker = s.store.storeLog().find(item.id);
  ASSERT_NE(marker, nullptr);
  EXPECT_EQ(marker->flags, pim::kFlagDeleted);
  EXPECT_EQ(marker->type, pim::kTypeItem);
  EXPECT_GT(marker->version, versionBefore);
}

TEST(Trash, TrashedItemsAreHiddenAndRestored) {
  Device d;
  Device::Session s(d);
  Item task = withRoles("Fix fence", pim::kRoleTask);
  task.dueDate = 20270104;
  ASSERT_TRUE(s.store.createItem(task));
  ASSERT_TRUE(s.store.trashItem(task.id));
  EXPECT_TRUE(s.store.itemsWithRole(0xFF).empty());
  EXPECT_TRUE(s.store.tasksDueOn(20270104).empty());
  EXPECT_TRUE(s.store.notesInNotebook(s.store.defaultNotebook()).empty());
  EXPECT_TRUE(contains(s.store.trash(), task.id));
  {
    Device::Session again(d);
    EXPECT_TRUE(contains(again.store.trash(), task.id));
    ASSERT_TRUE(again.store.restoreItem(task.id));
  }
  Device::Session again(d);
  EXPECT_TRUE(again.store.trash().empty());
  EXPECT_TRUE(contains(again.store.tasksDueOn(20270104), task.id));
}

TEST(Trash, EmptiedAfterThirtyDays) {
  Device d;
  Item old = withRoles("Trashed 1 March", pim::kRoleNote);
  Item recent = withRoles("Trashed later", pim::kRoleNote);
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(old));
    ASSERT_TRUE(s.store.createItem(recent));
    ASSERT_TRUE(s.store.trashItem(old.id));
    d.clock.now += kDay;
    ASSERT_TRUE(s.store.trashItem(recent.id));
  }
  d.clock.now += 29 * kDay;  // 30 days after the first, 29 after the second
  Device::Session s(d);
  EXPECT_EQ(s.opened.purged, 1u);
  EXPECT_EQ(s.store.summary(old.id), nullptr);
  EXPECT_EQ(s.store.storeLog().find(old.id)->flags, pim::kFlagDeleted);
  EXPECT_TRUE(contains(s.store.trash(), recent.id));
  EXPECT_EQ(s.store.emptyTrash(), 1u);
  EXPECT_TRUE(s.store.trash().empty());
}

TEST(Trash, UnknownTimeNeverPurges) {
  Device d;
  Item item = withRoles("Trashed", pim::kRoleNote);
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(item));
    ASSERT_TRUE(s.store.trashItem(item.id));
  }
  d.clock.now = 0;
  Device::Session s(d);
  EXPECT_EQ(s.opened.purged, 0u);
  EXPECT_TRUE(contains(s.store.trash(), item.id));
}

TEST(Settings, KeptInTheStoreFolder) {
  Device d;
  RecordId filed;
  {
    Device::Session s(d);
    pim::PVector<pim::RawField> home;
    home.push_back({1, {2}});  // home screen = Launcher, for example
    ASSERT_TRUE(s.store.writeSettings(7, home));
    RecordId notebook;
    ASSERT_TRUE(s.store.createNotebook("Filed", RecordId{}, notebook));
    ASSERT_TRUE(s.store.setDefaultNotebook(notebook));
    filed = notebook;
  }
  d.card.remove("/.crosspoint/settings.json");  // the reader cache going away changes nothing
  Device::Session s(d);
  pim::PVector<pim::RawField> home;
  ASSERT_TRUE(s.store.readSettings(7, home));
  ASSERT_EQ(home.size(), 1u);
  EXPECT_EQ(home[0].value, (pim::PVector<uint8_t>{2}));
  EXPECT_EQ(s.store.defaultNotebook(), filed);
  for (const auto& name : d.card.fileNames()) EXPECT_EQ(name.rfind("/CrossPDA/", 0), 0u) << name;

  // New items go to the default notebook.
  Item note = withRoles("Filed", pim::kRoleNote);
  ASSERT_TRUE(s.store.createItem(note));
  EXPECT_EQ(note.notebook, filed);
}

TEST(Store, NewerFormatRefusesSaves) {
  Device d;
  Item item = withRoles("Kept", pim::kRoleNote);
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(item));
  }
  // Raise the header's format field (tag 1, u16) to 2: it is the first field
  // after the 40-byte entry header and its 6-byte field header.
  std::vector<uint8_t>& bytes = d.card.mutableContents("/CrossPDA/records-1.log");
  bytes[46] = 2;
  const uint32_t headerSize = bytes[2] | bytes[3] << 8 | bytes[4] << 16 | bytes[5] << 24;
  const uint32_t crc = pim::crc32(bytes.data(), headerSize - 4);
  for (int i = 0; i < 4; ++i) bytes[headerSize - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));

  Device::Session s(d);
  EXPECT_EQ(s.opened.log.status, pim::Log::OpenStatus::ReadOnlyNewer);
  EXPECT_EQ(fetch(s.store, item.id).title, "Kept");
  Item edit = fetch(s.store, item.id);
  edit.title = "Changed";
  EXPECT_FALSE(s.store.saveItem(edit));
  Item fresh = withRoles("New", pim::kRoleNote);
  EXPECT_FALSE(s.store.createItem(fresh));
  EXPECT_FALSE(s.store.setCustomLabel(0, "Club"));
}

TEST(Store, CompactsOnOpenWhenWorthwhile) {
  Device d;
  Item item = withRoles("Big", pim::kRoleNote);
  item.body = PString(400 * 1024, 'x');
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(item));
    for (int i = 0; i < 3; ++i) {
      item.body[0] = static_cast<char>('a' + i);
      ASSERT_TRUE(s.store.saveItem(item));
    }
    EXPECT_TRUE(s.store.storeLog().shouldCompact());
  }
  Device::Session s(d);
  EXPECT_TRUE(s.opened.compacted);
  EXPECT_EQ(s.store.storeLog().generation(), 2u);
  EXPECT_EQ(fetch(s.store, item.id).body, item.body);
  Device::Session again(d);
  EXPECT_FALSE(again.opened.compacted);
  EXPECT_EQ(fetch(again.store, item.id).body, item.body);
}

TEST(ItemCodec, WrongSizedKnownFieldsAreCounted) {
  pim::Entry entry;
  entry.type = pim::kTypeItem;
  entry.id[0] = 1;
  entry.fields.push_back({1, {'T'}});
  entry.fields.push_back({3, {1, 2}});  // created must be 8 bytes
  std::vector<uint8_t> bytes;
  ASSERT_TRUE(pim::encodeEntry(entry, bytes));
  pim::EntryHeader header;
  ASSERT_EQ(pim::checkEntry(bytes.data(), bytes.size(), header), pim::DecodeResult::Ok);
  Item item;
  EXPECT_EQ(pim::decodeItem(bytes.data(), header, true, item), 1u);
  EXPECT_EQ(item.title, "T");
  EXPECT_EQ(item.created, 0);
}

TEST(ItemCodec, DatesAreChecked) {
  EXPECT_TRUE(pim::isValidDate(20280229));
  EXPECT_FALSE(pim::isValidDate(20270229));
  EXPECT_FALSE(pim::isValidDate(20271301));
  EXPECT_FALSE(pim::isValidDate(314));
  EXPECT_TRUE(pim::isValidDate(314, true));
  EXPECT_TRUE(pim::isValidDate(229, true));
}

TEST(Trash, ItemTrashedWithoutAClockWaitsThirtyDaysFromWhenTimeIsKnown) {
  Device d;
  Item item = withRoles("Trashed offline", pim::kRoleNote);
  const int64_t real = d.clock.now;
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(item));
    d.clock.now = 0;
    ASSERT_TRUE(s.store.trashItem(item.id));
  }
  d.clock.now = real + 100 * kDay;
  {
    Device::Session s(d);
    EXPECT_EQ(s.opened.purged, 0u);
    EXPECT_EQ(s.store.summary(item.id)->trashedAt, d.clock.now);
  }
  d.clock.now += 30 * kDay;
  Device::Session s(d);
  EXPECT_EQ(s.opened.purged, 1u);
}

TEST(Trash, OldRecordWithABadValueCanStillBeTrashed) {
  Device d;
  Item task = withRoles("Old", pim::kRoleTask);
  task.dueDate = 20270104;
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.createItem(task));
  }
  // An excluded date that is not a real date, as an older or buggy writer
  // might have stored.
  Item bad = task;
  bad.repeatRule = "FREQ=DAILY";
  bad.excludedDates.push_back(20271340);
  pim::Entry entry;
  ASSERT_TRUE(pim::encodeItem(bad, entry));
  {
    pim::VersionClock versions(d.clock);
    pim::Log log(d.card, versions, d.random);
    log.open();
    ASSERT_TRUE(log.append(entry));
  }
  Device::Session s(d);
  Item edit = fetch(s.store, task.id);
  EXPECT_FALSE(s.store.saveItem(edit));
  EXPECT_TRUE(s.store.trashItem(task.id));
  EXPECT_TRUE(s.store.restoreItem(task.id));
}

TEST(ItemCodec, PriorityOutOfRangeReadsAsOne) {
  Item task = withRoles("Task", pim::kRoleTask);
  task.id[0] = 1;
  task.priority = 9;
  pim::Entry entry;
  ASSERT_TRUE(pim::encodeItem(task, entry));
  std::vector<uint8_t> bytes;
  ASSERT_TRUE(pim::encodeEntry(entry, bytes));
  pim::EntryHeader header;
  ASSERT_EQ(pim::checkEntry(bytes.data(), bytes.size(), header), pim::DecodeResult::Ok);
  Item out;
  pim::decodeItem(bytes.data(), header, true, out);
  EXPECT_EQ(out.priority, 1);
}

TEST(Roles, SavedItemMatchesWhatIsStored) {
  Device d;
  Device::Session s(d);
  Item event = withRoles("Holiday", pim::kRoleEvent);
  event.allDay = true;
  event.startDate = 20270801;
  event.startTime = 600;     // dropped: all-day events have no times
  event.dueDate = 20270801;  // dropped: no task role
  event.repeatRule = "FREQ=YEARLY";
  ASSERT_TRUE(s.store.createItem(event));
  EXPECT_FALSE(event.startTime.has_value());
  EXPECT_FALSE(event.dueDate.has_value());
  EXPECT_EQ(s.store.summary(event.id)->startTime, pim::ItemSummary::kNoTime);
  EXPECT_EQ(s.store.summary(event.id)->dueDate, 0u);

  // Adding a role starts its fields empty, even if the caller left values.
  Item edit = fetch(s.store, event.id);
  edit.priority = 4;
  pim::addRole(edit, pim::kRoleTask);
  EXPECT_EQ(edit.priority, 1);
}

TEST(Roles, RepeatNeedsAStart) {
  Device d;
  Device::Session s(d);
  Item task = withRoles("Water plants", pim::kRoleTask);
  task.repeatRule = "FREQ=WEEKLY";
  EXPECT_FALSE(s.store.createItem(task));
  EXPECT_EQ(s.store.lastError(), pim::ItemError::RepeatWithoutStart);
  task.dueDate = 20270104;
  EXPECT_TRUE(s.store.createItem(task));
}
