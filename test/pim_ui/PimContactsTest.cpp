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

// Spec "Contacts list": the view shows every field with a value.
TEST(PimContacts, ViewLines) {
  Item c;
  c.title = "Bob Smith";
  c.company = "Acme Ltd";
  c.jobTitle = "Engineer";
  c.phones.push_back(LabelledText{static_cast<uint8_t>(PhoneLabel::Mobile), "07700 900123"});
  c.phones.push_back(LabelledText{static_cast<uint8_t>(PhoneLabel::Work), ""});  // empty: left out
  c.emails.push_back(LabelledText{static_cast<uint8_t>(EmailLabel::Home), "bob@example.org"});
  c.street = "1 High Street\nFlat 2";
  c.city = "Leeds";
  c.postcode = "LS1 1AA";
  c.birthday = 19800314;
  c.anniversary = 1201;  // no year
  c.custom[2] = "Rovers FC";
  PString subtitle;
  contactSubtitle(c, subtitle);
  EXPECT_EQ(subtitle, "Acme Ltd \xC2\xB7 Engineer");
  PVector<ContactLine> lines;
  contactLines(c, DateOrder::DayMonthYear, kEnglishDateNames, lines);
  std::vector<std::string> texts;
  for (const ContactLine& line : lines) texts.emplace_back(line.text.c_str(), line.text.size());
  EXPECT_EQ(texts, (std::vector<std::string>{"07700 900123", "bob@example.org", "1 High Street", "Flat 2", "Leeds",
                                             "LS1 1AA", "14 Mar 1980", "1 Dec", "Rovers FC"}));
  ASSERT_EQ(lines.size(), 9u);
  EXPECT_EQ(lines[0].label, static_cast<uint8_t>(PhoneLabel::Mobile));
  EXPECT_EQ(lines[1].index, 0);  // the first email
  EXPECT_FALSE(lines[2].continued);
  EXPECT_TRUE(lines[3].continued);
  EXPECT_TRUE(lines[5].continued);
  EXPECT_EQ(lines[6].field, ContactField::Birthday);
  EXPECT_EQ(lines[7].field, ContactField::Anniversary);
  EXPECT_EQ(lines[8].field, ContactField::Custom);
  EXPECT_EQ(lines[8].label, 2);

  // A company-only contact: its company is the title, so not repeated.
  Item company;
  company.title = "Widget Supplies";
  company.company = "Widget Supplies";
  contactSubtitle(company, subtitle);
  EXPECT_TRUE(subtitle.empty());
}

TEST(PimContacts, Pages) {
  uint16_t starts[8];
  const int16_t lines[] = {40, 40, 40, 40, 120};
  ASSERT_EQ(pageStarts(lines, 5, 100, 130, starts), 3);  // 2 lines; 3 lines; then the block
  EXPECT_EQ(std::vector<uint16_t>(starts, starts + 3), (std::vector<uint16_t>{0, 2, 4}));
  EXPECT_EQ(pageStarts(lines, 0, 100, 130, starts), 1);
  const int16_t tall[] = {40, 400, 40};  // taller than a page: a page of its own
  ASSERT_EQ(pageStarts(tall, 3, 100, 130, starts), 3);
  EXPECT_EQ(std::vector<uint16_t>(starts, starts + 3), (std::vector<uint16_t>{0, 1, 2}));
}

TEST(PimContacts, TypedBirthday) {
  uint32_t date = 0;
  const uint32_t today = 20261210;
  ASSERT_TRUE(parseContactDate("14 3", 4, DateOrder::DayMonthYear, today, date));
  EXPECT_EQ(date, 314u);  // no year
  ASSERT_TRUE(parseContactDate("29/2", 4, DateOrder::DayMonthYear, today, date));
  EXPECT_EQ(date, 229u);
  ASSERT_TRUE(parseContactDate("14/3/80", 7, DateOrder::DayMonthYear, today, date));
  EXPECT_EQ(date, 19800314u);
  ASSERT_TRUE(parseContactDate("1/5/19", 6, DateOrder::DayMonthYear, today, date));
  EXPECT_EQ(date, 20190501u);
  ASSERT_TRUE(parseContactDate("3/14/1980", 9, DateOrder::MonthDayYear, today, date));
  EXPECT_EQ(date, 19800314u);
  ASSERT_TRUE(parseContactDate("80-3-14", 7, DateOrder::YearMonthDay, today, date));
  EXPECT_EQ(date, 19800314u);
  ASSERT_TRUE(parseContactDate("14/3/1980", 9, DateOrder::DayMonthYear, 0, date));  // no clock
  EXPECT_EQ(date, 19800314u);
  ASSERT_TRUE(parseContactDate("14 3", 4, DateOrder::DayMonthYear, 0, date));
  EXPECT_EQ(date, 314u);
  EXPECT_FALSE(parseContactDate("14/3/80", 7, DateOrder::DayMonthYear, 0, date));      // which century?
  ASSERT_TRUE(parseContactDate("25/12/26", 8, DateOrder::DayMonthYear, today, date));  // later this year
  EXPECT_EQ(date, 20261225u);
  EXPECT_FALSE(parseContactDate("31 2", 4, DateOrder::DayMonthYear, today, date));
  EXPECT_FALSE(parseContactDate("Bob", 3, DateOrder::DayMonthYear, today, date));
}
