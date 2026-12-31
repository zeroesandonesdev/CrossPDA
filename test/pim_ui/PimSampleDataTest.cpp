#include <PimSampleData.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

constexpr uint32_t kToday = 20270101;

uint32_t countRole(PimStore& store, uint8_t role) { return static_cast<uint32_t>(store.itemsWithRole(role).size()); }

}  // namespace

TEST(PimSampleData, JoplinSizedMix) {
  Device device;
  Device::Session session(device);
  SampleSpec spec;
  spec.items = 360;
  spec.notebooks = 112;
  spec.textBytes = 1250 * 1024;
  spec.today = kToday;
  uint32_t lastProgress = 0;
  const SampleCounts counts = createSampleData(session.store, spec, [&](uint32_t done) { lastProgress = done; });
  EXPECT_EQ(360u, counts.items);
  EXPECT_EQ(112u, counts.notebooks);
  EXPECT_EQ(0u, counts.failed);
  EXPECT_EQ(352u, lastProgress);
  // Within a tenth of the asked-for text.
  EXPECT_NEAR(1250.0 * 1024, static_cast<double>(counts.textBytes), 125.0 * 1024);
  EXPECT_EQ(144u, countRole(session.store, kRoleNote));
  EXPECT_EQ(90u, countRole(session.store, kRoleTask));
  EXPECT_EQ(72u, countRole(session.store, kRoleEvent));
  EXPECT_EQ(54u, countRole(session.store, kRoleContact));

  // Reopened, all of it is there.
  Device::Session again(device);
  EXPECT_EQ(360u, countRole(again.store, kRoleNote | kRoleTask | kRoleEvent | kRoleContact));
}

TEST(PimSampleData, ClearKeepsTheUsersItems) {
  Device device;
  Device::Session session(device);
  Item mine = withRoles("Mine", kRoleNote);
  ASSERT_TRUE(session.store.createItem(mine));
  Item myTask = withRoles("My task", kRoleTask);  // in no notebook, like the sample's tasks
  ASSERT_TRUE(session.store.createItem(myTask));

  SampleSpec spec;
  spec.items = 50;
  spec.notebooks = 6;
  spec.today = kToday;
  ASSERT_EQ(50u, createSampleData(session.store, spec, nullptr).items);
  // tasks-without-notebooks D6: the sample's tasks are in no notebook.
  session.store.forEachItem([&](const pim::ItemSummary& item) {
    if (item.has(kRoleTask)) EXPECT_TRUE(pim::isZeroId(item.notebook));
  });
  // The user files a note of their own in a sample notebook.
  const RecordId sampleRoot = session.store.childNotebooks(RecordId{}).back();
  const RecordId deep = session.store.childNotebooks(session.store.childNotebooks(sampleRoot).front()).front();
  Item filed = withRoles("Filed", kRoleNote);
  filed.notebook = deep;
  ASSERT_TRUE(session.store.createItem(filed));

  const SampleClearCounts cleared = clearSampleData(session.store, nullptr);
  EXPECT_EQ(50u, cleared.items);
  EXPECT_EQ(1u, cleared.kept);  // the user's task is kept but not counted: it is in no sample notebook
  EXPECT_EQ(0u, cleared.failed);
  // The kept note's notebook and those above it stay.
  EXPECT_EQ(4u, cleared.notebooks);
  EXPECT_NE(nullptr, session.store.summary(mine.id));
  EXPECT_NE(nullptr, session.store.summary(filed.id));
  EXPECT_NE(nullptr, session.store.summary(myTask.id));
  EXPECT_NE(nullptr, session.store.notebook(deep));
  EXPECT_EQ(3u, countRole(session.store, kRoleNote | kRoleTask | kRoleEvent | kRoleContact));
}

TEST(PimSampleData, SameEachTime) {
  Device a;
  Device b;
  Device::Session first(a);
  Device::Session second(b);
  SampleSpec spec;
  spec.items = 40;
  spec.today = kToday;
  createSampleData(first.store, spec, nullptr);
  createSampleData(second.store, spec, nullptr);
  pim::PVector<pim::PString> one;
  pim::PVector<pim::PString> two;
  first.store.forEachItem([&](const ItemSummary& s) { one.push_back(s.title); });
  second.store.forEachItem([&](const ItemSummary& s) { two.push_back(s.title); });
  std::sort(one.begin(), one.end());
  std::sort(two.begin(), two.end());
  EXPECT_EQ(one, two);
}

TEST(PimSampleData, NotebooksCapped) {
  Device device;
  Device::Session session(device);
  SampleSpec spec;
  spec.items = 5;
  spec.notebooks = 0xFFFFFFFFu;
  spec.today = kToday;
  const SampleCounts counts = createSampleData(session.store, spec, nullptr);
  EXPECT_EQ(5u, counts.items);
  EXPECT_EQ(5u, counts.notebooks);  // no more notebooks than items
}
