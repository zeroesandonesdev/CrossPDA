#include <PimTemplates.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

RecordId makeNotebook(PimStore& store, const char* name) {
  RecordId id;
  EXPECT_TRUE(store.createNotebook(PString(name), RecordId{}, id));
  return id;
}

}  // namespace

// Spec pim-item-screens "Training session plan".
TEST(PimTemplates, TaskWithSubtasks) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId templates = makeNotebook(s.store, "Templates");
  const RecordId work = makeNotebook(s.store, "Work");
  Item plan = store_test::withRoles("Training session plan", kRoleTask);
  plan.notebook = templates;
  plan.priority = 2;
  plan.dueDate = 20261201;
  plan.body = "Bring cones";
  Item pitch = store_test::withRoles("Book pitch", kRoleTask);
  pitch.notebook = templates;
  Item drills = store_test::withRoles("Plan drills", kRoleTask);
  drills.notebook = templates;
  Item contact = store_test::withRoles("Coach", kRoleContact);
  ASSERT_TRUE(s.store.createItem(plan));
  ASSERT_TRUE(s.store.createItem(pitch));
  ASSERT_TRUE(s.store.createItem(drills));
  ASSERT_TRUE(s.store.createItem(contact));
  ASSERT_TRUE(s.store.addSubtask(plan.id, pitch.id, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(plan.id, drills.id, RecordId{}));
  ASSERT_TRUE(s.store.tagItem(plan.id, PString("Football")));
  ASSERT_TRUE(s.store.attach(plan.id, contact.id));

  const PVector<RecordId> offered = templatesFor(s.store, templates, kRoleTask, 40);
  ASSERT_EQ(offered.size(), 1u);  // subtasks come with their template
  EXPECT_EQ(offered[0], plan.id);

  TemplateUse use;
  use.notebook = work;
  RecordId made;
  ASSERT_TRUE(newFromTemplate(s.store, plan.id, use, made));
  Item copy;
  ASSERT_TRUE(s.store.getItem(made, copy));
  EXPECT_EQ(copy.title, PString("Training session plan"));
  EXPECT_EQ(copy.body, PString("Bring cones"));
  EXPECT_EQ(copy.notebook, work);
  EXPECT_EQ(copy.priority, 2);
  EXPECT_FALSE(copy.dueDate.has_value());  // dates are not copied
  const PVector<RecordId> children = s.store.subtasks(made);
  ASSERT_EQ(children.size(), 2u);
  EXPECT_NE(children[0], pitch.id);
  EXPECT_EQ(s.store.summary(children[0])->title, PString("Book pitch"));
  EXPECT_EQ(s.store.summary(children[1])->title, PString("Plan drills"));
  EXPECT_EQ(s.store.summary(children[0])->notebook, work);
  EXPECT_EQ(s.store.tagsOf(made).size(), 1u);
  bool linked = false;
  for (const PimStore::LinkView& link : s.store.linksOf(made)) linked |= link.other == contact.id;
  EXPECT_TRUE(linked);
  // The template is unchanged.
  EXPECT_EQ(s.store.subtasks(plan.id).size(), 2u);
  EXPECT_EQ(s.store.summary(plan.id)->notebook, templates);
  EXPECT_EQ(s.store.summary(plan.id)->dueDate, 20261201u);
}

// An event gets the chosen date and start and keeps its length; a subtask copy goes under `parent`.
TEST(PimTemplates, EventDateAndParent) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId templates = makeNotebook(s.store, "Templates");
  Item meeting = store_test::withRoles("Review", kRoleEvent);
  meeting.notebook = templates;
  meeting.startDate = 20260105;
  meeting.startTime = 9 * 60;
  meeting.endTime = 10 * 60 + 30;
  Item step = store_test::withRoles("Step", kRoleTask);
  step.notebook = templates;
  Item parent = store_test::withRoles("Project", kRoleTask);
  ASSERT_TRUE(s.store.createItem(meeting));
  ASSERT_TRUE(s.store.createItem(step));
  ASSERT_TRUE(s.store.createItem(parent));
  EXPECT_EQ(templatesFor(s.store, templates, kRoleEvent, 40).size(), 1u);
  EXPECT_TRUE(templatesFor(s.store, RecordId{}, kRoleEvent, 40).empty());

  TemplateUse use;
  use.notebook = parent.notebook;
  RecordId made;
  EXPECT_FALSE(newFromTemplate(s.store, meeting.id, use, made));  // an event needs a date
  use.date = 20261214;
  use.start = 14 * 60;
  ASSERT_TRUE(newFromTemplate(s.store, meeting.id, use, made));
  Item copy;
  ASSERT_TRUE(s.store.getItem(made, copy));
  EXPECT_EQ(copy.startDate, 20261214u);
  EXPECT_EQ(copy.startTime, 14 * 60);
  EXPECT_EQ(copy.endTime, 15 * 60 + 30);

  TemplateUse under;
  under.parent = parent.id;
  ASSERT_TRUE(newFromTemplate(s.store, step.id, under, made));
  EXPECT_EQ(s.store.parentOf(made), parent.id);
}

// Deeper subtasks are copied too, each under its own copied parent.
TEST(PimTemplates, NestedSubtasks) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId templates = makeNotebook(s.store, "Templates");
  Item top = store_test::withRoles("Move house", kRoleTask);
  Item mid = store_test::withRoles("Pack", kRoleTask);
  Item low = store_test::withRoles("Kitchen", kRoleTask);
  for (Item* item : {&top, &mid, &low}) {
    item->notebook = templates;
    ASSERT_TRUE(s.store.createItem(*item));
  }
  ASSERT_TRUE(s.store.addSubtask(top.id, mid.id, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(mid.id, low.id, RecordId{}));
  RecordId made;
  ASSERT_TRUE(newFromTemplate(s.store, top.id, TemplateUse{}, made));
  const PVector<RecordId> level1 = s.store.subtasks(made);
  ASSERT_EQ(level1.size(), 1u);
  const PVector<RecordId> level2 = s.store.subtasks(level1[0]);
  ASSERT_EQ(level2.size(), 1u);
  EXPECT_NE(level2[0], low.id);
  EXPECT_EQ(s.store.summary(level2[0])->title, PString("Kitchen"));
  EXPECT_EQ(s.store.subtasks(mid.id).size(), 1u);  // the template keeps its own
}

// New in the template's own view adds the copy under the template; the copy must not copy itself.
TEST(PimTemplates, CopyUnderItsTemplate) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId templates = makeNotebook(s.store, "Templates");
  Item plan = store_test::withRoles("tsp", kRoleTask);
  Item a = store_test::withRoles("A", kRoleTask);
  Item b = store_test::withRoles("B", kRoleTask);
  for (Item* item : {&plan, &a, &b}) {
    item->notebook = templates;
    ASSERT_TRUE(s.store.createItem(*item));
  }
  ASSERT_TRUE(s.store.addSubtask(plan.id, a.id, RecordId{}));
  ASSERT_TRUE(s.store.addSubtask(plan.id, b.id, RecordId{}));
  TemplateUse use;
  use.notebook = templates;
  use.parent = plan.id;
  RecordId made;
  ASSERT_TRUE(newFromTemplate(s.store, plan.id, use, made));
  EXPECT_EQ(s.store.subtasks(made).size(), 2u);
  const PVector<RecordId> under = s.store.subtasks(plan.id);
  ASSERT_EQ(under.size(), 3u);
  EXPECT_EQ(under[2], made);
}

// The save hook sees a copy's template as its earlier version, so a template's
// words aren't counted again on each use; a private template's copy stays private.
TEST(PimTemplates, CopiesTeachOnlyNewWordsAndStayPrivate) {
  store_test::Device device;
  store_test::Device::Session s(device);
  const RecordId templates = makeNotebook(s.store, "Templates");
  Item plan = store_test::withRoles("Weekly review", kRoleTask);
  plan.notebook = templates;
  plan.isPrivate = true;
  ASSERT_TRUE(s.store.createItem(plan));
  std::string before = "unset";
  s.store.setSaveHooks([&before](const Item* was, const Item&) { before = was ? was->title.c_str() : "-"; },
                       [](const PString&, const PString&) {});
  TemplateUse use;
  use.notebook = templates;
  RecordId made;
  ASSERT_TRUE(newFromTemplate(s.store, plan.id, use, made));
  EXPECT_EQ(before, "Weekly review");
  Item copy;
  ASSERT_TRUE(s.store.getItem(made, copy));
  EXPECT_TRUE(copy.isPrivate);
}
