#include <PimContacts.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

RecordId add(PimStore& store, const char* first, const char* last, const char* company = "") {
  Item c;
  c.roles = kRoleContact;
  c.firstName = first;
  c.lastName = last;
  c.company = company;
  EXPECT_TRUE(contactTitle(c, c.title));
  EXPECT_TRUE(store.createItem(c));
  return c.id;
}

std::vector<std::string> names(const PimStore& store, const PVector<RecordId>& ids) {
  std::vector<std::string> out;
  for (const RecordId& id : ids) {
    PString name;
    contactListName(*store.summary(id), name);
    out.emplace_back(name.c_str());
  }
  return out;
}

}  // namespace

// Core D4: the title is the display name.
TEST(PimContacts, DisplayName) {
  Item c;
  PString title;
  EXPECT_FALSE(contactTitle(c, title));
  c.company = "Widget Supplies";
  ASSERT_TRUE(contactTitle(c, title));
  EXPECT_EQ(title, "Widget Supplies");
  c.lastName = "Smith";
  ASSERT_TRUE(contactTitle(c, title));
  EXPECT_EQ(title, "Smith");
  c.firstName = "Bob";
  ASSERT_TRUE(contactTitle(c, title));
  EXPECT_EQ(title, "Bob Smith");
}

// Spec "Contacts list": by last name, then first name, any case.
TEST(PimContacts, SortedByLastThenFirstName) {
  store_test::Device d;
  store_test::Device::Session s(d);
  add(s.store, "Tom", "baker");
  add(s.store, "Bob", "Smith", "Smith & Co");
  add(s.store, "", "", "Widget Supplies");
  add(s.store, "Jane", "Adams", "Acme Ltd");
  add(s.store, "Anna", "Smith");
  add(s.store, "Cher", "");
  const PVector<RecordId> ids = sortedContacts(s.store, RecordId{});
  EXPECT_EQ(names(s.store, ids), (std::vector<std::string>{"Adams, Jane", "baker, Tom", "Cher", "Smith, Anna",
                                                           "Smith, Bob", "Widget Supplies"}));
}

// Spec "Letter jump": S goes to the first last name starting with S.
TEST(PimContacts, LetterJump) {
  store_test::Device d;
  store_test::Device::Session s(d);
  add(s.store, "Jane", "Adams");
  add(s.store, "Bob", "Smith");
  add(s.store, "Ann", "Young");
  add(s.store, "", "", "3M");
  const PVector<RecordId> ids = sortedContacts(s.store, RecordId{});
  PVector<char> letters;
  for (const RecordId& id : ids) letters.push_back(contactLetter(*s.store.summary(id)));
  EXPECT_EQ(std::string(letters.begin(), letters.end()), "#ASY");
  EXPECT_EQ(firstInPair(letters, 9), 2u);   // S-T: Smith
  EXPECT_EQ(firstInPair(letters, 2), 4u);   // E-F: none
  EXPECT_EQ(firstInPair(letters, 12), 3u);  // Y-Z
}
