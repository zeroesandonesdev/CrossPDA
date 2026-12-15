#include <PimContacts.h>
#include <algorithm>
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

// Spec "Choosing a group": the MN group lists only M and N names and
// splits into M and N; "Numbers and symbols": #0 lists "3D Printing Ltd".
// The index letter: a lowercase initial is upper-cased; an accented Latin
// one folds into its letter (owner 2026-12-15); other scripts and an empty
// name go under #.
TEST(PimContacts, IndexLetterOfOddNames) {
  const auto letterOf = [](const char* title) {
    ItemSummary summary;
    summary.title = title;
    return contactLetter(summary);
  };
  EXPECT_EQ(letterOf("lee"), 'L');
  EXPECT_EQ(letterOf("\xC3\x89tienne"), 'E');      // Étienne
  EXPECT_EQ(letterOf("\xC3\xA9tienne"), 'E');      // étienne
  EXPECT_EQ(letterOf("\xC3\x98vre"), 'O');         // Øvre
  EXPECT_EQ(letterOf("\xC3\x87" "elik"), 'C');        // Çelik
  EXPECT_EQ(letterOf("\xC3\x9F"), 'S');            // ß
  EXPECT_EQ(letterOf("\xC5\x81ukasz"), 'L');       // Łukasz
  EXPECT_EQ(letterOf("\xC5\xBDi\xC5\xBE" "ek"), 'Z');  // Žižek
  EXPECT_EQ(letterOf("\xC3\x97"), '#');            // × is not a letter
  EXPECT_EQ(letterOf("\xD0\x90\xD0\xBD\xD1\x8F"), '#');  // Аня (Cyrillic)
  EXPECT_EQ(letterOf("\xE7\x8E\x8B"), '#');       // 王
  EXPECT_EQ(letterOf("\xC3"), '#');                 // a cut-off sequence
  EXPECT_EQ(letterOf(""), '#');
  // Through a saved contact: the last name's initial.
  store_test::Device d;
  store_test::Device::Session s(d);
  add(s.store, "Emile", "\xC3\x89tienne");
  const PVector<RecordId> ids = sortedContacts(s.store, RecordId{});
  ASSERT_EQ(ids.size(), 1u);
  EXPECT_EQ(contactLetter(*s.store.summary(ids[0])), 'E');
}

TEST(PimContacts, ChoosingAGroup) {
  store_test::Device d;
  store_test::Device::Session s(d);
  add(s.store, "Rob", "Ming");
  add(s.store, "Jane", "Mullet");
  add(s.store, "Ben", "Norbet");
  add(s.store, "Ag", "Ning");
  add(s.store, "Bob", "Smith");
  add(s.store, "", "", "3D Printing Ltd");
  const PVector<RecordId> ids = sortedContacts(s.store, RecordId{});
  std::vector<std::string> listed;
  const auto list = [&](const uint8_t group, const char only) {
    listed.clear();
    PString name;
    for (const RecordId& id : ids) {
      const ItemSummary& summary = *s.store.summary(id);
      if (!contactListed(contactLetter(summary), group, only)) continue;
      contactListName(summary, name);
      listed.emplace_back(name.c_str());
    }
  };
  const uint8_t mn = contactGroupOf('M');
  EXPECT_EQ(mn, contactGroupOf('N'));
  char label[4];
  contactGroupLabel(mn, label);
  EXPECT_STREQ(label, "MN");
  list(mn, '\0');
  EXPECT_EQ(listed, (std::vector<std::string>{"Ming, Rob", "Mullet, Jane", "Ning, Ag", "Norbet, Ben"}));
  char letters[3];
  ASSERT_EQ(contactGroupLetters(mn, letters), 2u);
  EXPECT_EQ(letters[0], 'M');
  EXPECT_EQ(letters[1], 'N');
  list(mn, 'N');
  EXPECT_EQ(listed, (std::vector<std::string>{"Ning, Ag", "Norbet, Ben"}));
  // YZ#: Y, Z, digits and symbols (owner 2026-12-15: 13 cells of 48 px).
  contactGroupLabel(kLastGroup, label);
  EXPECT_STREQ(label, "YZ#");
  EXPECT_EQ(contactGroupOf(contactLetter(*s.store.summary(ids[0]))), kLastGroup);
  EXPECT_EQ(contactGroupOf('Y'), kLastGroup);
  EXPECT_EQ(contactGroupOf('Z'), kLastGroup);
  EXPECT_EQ(contactGroupOf('X'), kLastGroup - 1);
  ASSERT_EQ(contactGroupLetters(kLastGroup, letters), 3u);
  EXPECT_EQ(std::string(letters, 3), "YZ#");
  list(kLastGroup, '\0');
  EXPECT_EQ(listed, (std::vector<std::string>{"3D Printing Ltd"}));
  list(kLastGroup, '#');
  EXPECT_EQ(listed, (std::vector<std::string>{"3D Printing Ltd"}));
  list(kLastGroup, 'Y');
  EXPECT_TRUE(listed.empty());
  list(kAllGroups, '\0');
  EXPECT_EQ(listed.size(), 6u);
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

// Spec "Contact view shows labels": the view's lines start with Company and
// Job title, and the postcode has a line of its own after the address.
TEST(PimContacts, LabelledViewLines) {
  Item c;
  c.title = "Bob Smith";
  c.company = "Acme Ltd";
  c.jobTitle = "Engineer";
  c.phones.push_back(LabelledText{static_cast<uint8_t>(PhoneLabel::Work), "0113 496 0000"});
  c.city = "Leeds";
  c.postcode = "LS1 1AA";
  c.country = "UK";
  PVector<ContactLine> lines;
  contactLines(c, DateOrder::DayMonthYear, kEnglishDateNames, lines, true);
  std::vector<ContactField> fields;
  std::vector<std::string> texts;
  for (const ContactLine& line : lines) {
    fields.push_back(line.field);
    texts.emplace_back(line.text.c_str(), line.text.size());
  }
  EXPECT_EQ(texts, (std::vector<std::string>{"Acme Ltd", "Engineer", "0113 496 0000", "Leeds", "UK", "LS1 1AA"}));
  EXPECT_EQ(fields, (std::vector<ContactField>{ContactField::Company, ContactField::JobTitle, ContactField::Phone,
                                               ContactField::Address, ContactField::Address, ContactField::Postcode}));
  // A company-only contact: its company is the title, so no Company line.
  Item company;
  company.title = "Widget Supplies";
  company.company = "Widget Supplies";
  contactLines(company, DateOrder::DayMonthYear, kEnglishDateNames, lines, true);
  EXPECT_TRUE(lines.empty());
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
