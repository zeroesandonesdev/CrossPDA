#include <PimImport.h>
#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>

#include "../pim_store/StoreFixture.h"
#include "TimezoneTable.h"

using namespace pim;
using namespace pim::ui;

namespace {

constexpr const char* kRepeat = "Repeat not imported: %s";

std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

// Fed in small pieces, so lines are split across feed() calls.
void importText(Importer& importer, const char* path, const std::string& text) {
  importer.beginFile(path);
  for (size_t at = 0; at < text.size(); at += 5) importer.feed(text.data() + at, std::min<size_t>(5, text.size() - at));
  importer.endFile();
}

ImportCounts importFixture(PimStore& store, ImportFormat format, const char* name, const LocalTime& local) {
  ImportOptions options;
  options.repeatNotImported = kRepeat;
  Importer importer(store, format, local, options);
  importText(importer, name, readFile(std::string(PIM_IMPORT_FIXTURES) + "/" + name));
  return importer.counts();
}

const char* kJoplinFiles[] = {"Football Coaching/U12/Session plan.md", "Football Coaching/Drills.md",
                              "Home/Shopping.md", "Home/Gas.md"};

ImportCounts importJoplin(PimStore& store, const LocalTime& local) {
  Importer importer(store, ImportFormat::Joplin, local);
  for (const char* file : kJoplinFiles) {
    importText(importer, file, readFile(std::string(PIM_IMPORT_FIXTURES) + "/joplin/" + file));
  }
  return importer.counts();
}

// The one listed item with this title.
Item find(PimStore& store, const char* title) {
  Item out;
  int found = 0;
  store.forEachItem([&](const ItemSummary& s) {
    if (s.title == title) {
      ++found;
      EXPECT_TRUE(store.getItem(s.id, out));
    }
  });
  EXPECT_EQ(found, 1) << title;
  return out;
}

PVector<PString> tagNames(PimStore& store, const RecordId& item) {
  PVector<PString> out;
  for (const RecordId& tag : store.tagsOf(item)) out.push_back(store.tag(tag)->name);
  std::sort(out.begin(), out.end());
  return out;
}

std::string card(int n, const char* phone = "0115 496 0000") {
  char text[200];
  std::snprintf(text, sizeof(text),
                "BEGIN:VCARD\r\nVERSION:3.0\r\nUID:u%d\r\nN:Last%d;First%d\r\nTEL:%s\r\nEND:VCARD\r\n", n, n, n, phone);
  return text;
}

}  // namespace

TEST(PimImport, FormatOfFile) {
  ImportFormat format;
  ASSERT_TRUE(importFormatOf("/Import/Contacts.VCF", format));
  EXPECT_EQ(format, ImportFormat::VCard);
  ASSERT_TRUE(importFormatOf("cal.ics", format));
  EXPECT_EQ(format, ImportFormat::ICalendar);
  ASSERT_TRUE(importFormatOf("A/b.md", format));
  EXPECT_EQ(format, ImportFormat::Joplin);
  EXPECT_FALSE(importFormatOf("cones.png", format));
  EXPECT_FALSE(importFormatOf("README", format));
}

// Spec "Summary": a .vcf file with 120 contacts reports 120 added.
TEST(PimImport, SummaryCountsContacts) {
  store_test::Device d;
  store_test::Device::Session s(d);
  std::string text;
  for (int i = 0; i < 120; ++i) text += card(i);
  FixedOffsetTime local;
  Importer importer(s.store, ImportFormat::VCard, local);
  importText(importer, "/Import/all.vcf", text);
  EXPECT_EQ(importer.counts().added, 120u);
  EXPECT_EQ(importer.counts().skipped, 0u);
  EXPECT_EQ(s.store.itemsWithRole(kRoleContact).size(), 120u);
}

TEST(PimImport, VCardFields) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  const ImportCounts counts = importFixture(s.store, ImportFormat::VCard, "contacts.vcf", local);
  EXPECT_EQ(counts.added, 4u);
  EXPECT_EQ(counts.skipped, 1u);  // a card with nothing to show

  const Item bob = find(s.store, "Bob James Smith");
  EXPECT_TRUE(bob.has(kRoleContact));
  EXPECT_EQ(bob.firstName, PString("Bob James"));
  EXPECT_EQ(bob.lastName, PString("Smith"));
  EXPECT_EQ(bob.company, PString("Acme Ltd"));
  EXPECT_EQ(bob.jobTitle, PString("Coach"));
  ASSERT_EQ(bob.phones.size(), 3u);
  EXPECT_EQ(bob.phones[0].label, static_cast<uint8_t>(PhoneLabel::Mobile));
  EXPECT_EQ(bob.phones[0].text, PString("+44 7700 900123"));
  EXPECT_EQ(bob.phones[1].label, static_cast<uint8_t>(PhoneLabel::Work));
  EXPECT_EQ(bob.phones[2].label, static_cast<uint8_t>(PhoneLabel::Fax));
  ASSERT_EQ(bob.emails.size(), 2u);
  EXPECT_EQ(bob.emails[0].label, static_cast<uint8_t>(EmailLabel::Home));
  EXPECT_EQ(bob.emails[0].text, PString("bob@example.com"));
  EXPECT_EQ(bob.emails[1].label, static_cast<uint8_t>(EmailLabel::Work));
  EXPECT_EQ(bob.street, PString("1 High Street, Flat 2"));
  EXPECT_EQ(bob.city, PString("Loughborough"));
  EXPECT_EQ(bob.region, PString("Leics"));
  EXPECT_EQ(bob.postcode, PString("LE11 1AA"));
  EXPECT_EQ(bob.country, PString("United Kingdom"));
  EXPECT_EQ(bob.birthday, 19800115u);
  EXPECT_EQ(bob.anniversary, 20050611u);
  EXPECT_EQ(bob.body, PString("Likes early sessions, not late.\nCall after 6.\n\n"
                              "Prefix: Dr\nSuffix: Jr\nNickname: Bobby\nDepartment: Sales\n"
                              "Address: 2 Mill Lane, Leicester, LE1 1AA\nURL: https://example.com/bob"));
  EXPECT_EQ(bob.sourceKind, static_cast<uint8_t>(SourceKind::Import));
  EXPECT_EQ(bob.sourceFrom, PString("contacts.vcf"));
  EXPECT_EQ(bob.sourceReference, PString("card-bob"));
  const PVector<PString> tags = tagNames(s.store, bob.id);
  ASSERT_EQ(tags.size(), 2u);
  EXPECT_EQ(tags[0], PString("Football"));
  EXPECT_EQ(tags[1], PString("Parents"));

  // vCard 4: FN only, a birthday without a year, a quoted TYPE, a folded line.
  const Item ann = find(s.store, "Ann Jones");
  EXPECT_EQ(ann.firstName, PString("Ann"));
  EXPECT_EQ(ann.lastName, PString("Jones"));
  EXPECT_EQ(ann.birthday, 302u);
  ASSERT_EQ(ann.phones.size(), 1u);
  EXPECT_EQ(ann.phones[0].label, static_cast<uint8_t>(PhoneLabel::Home));
  EXPECT_EQ(ann.phones[0].text, PString("+44-115-496-0000"));
  EXPECT_EQ(ann.body, PString("A very long note that is folded over two lines."));

  // vCard 2.1: quoted-printable, with a soft line break.
  const Item jorg = find(s.store, "J\xC3\xB6rg M\xC3\xBCller");
  ASSERT_EQ(jorg.phones.size(), 1u);
  EXPECT_EQ(jorg.phones[0].label, static_cast<uint8_t>(PhoneLabel::Mobile));
  EXPECT_EQ(jorg.body, PString("First line\nand the second"));
  EXPECT_EQ(jorg.sourceReference, PString("contacts.vcf#J\xC3\xB6rg M\xC3\xBCller"));

  const Item hall = find(s.store, "Village Hall");
  EXPECT_EQ(hall.company, PString("Village Hall"));
  EXPECT_TRUE(hall.firstName.empty());
}

// Spec "Unsupported field": the nickname is in the body.
TEST(PimImport, UnsupportedFieldGoesInBody) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  Importer importer(s.store, ImportFormat::VCard, local);
  importText(importer, "n.vcf", "BEGIN:VCARD\nVERSION:3.0\nFN:Sam Lee\nNICKNAME:Sammy\nEND:VCARD\n");
  EXPECT_NE(find(s.store, "Sam Lee").body.find("Sammy"), PString::npos);
}

TEST(PimImport, ICalendarEventsAndTasks) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local(60);  // an hour ahead of UTC
  const ImportCounts counts = importFixture(s.store, ImportFormat::ICalendar, "calendar.ics", local);
  EXPECT_EQ(counts.added, 7u);
  EXPECT_EQ(counts.skipped, 2u);  // a changed occurrence, an event without a start

  const Item training = find(s.store, "Training");
  EXPECT_TRUE(training.has(kRoleEvent));
  EXPECT_FALSE(training.allDay);
  EXPECT_EQ(training.startDate, 20261206u);
  EXPECT_EQ(training.startTime, 14 * 60 + 30);
  EXPECT_FALSE(training.endDate.has_value());
  EXPECT_EQ(training.endTime, 16 * 60);
  EXPECT_EQ(training.timeZone, PString("Europe/London"));
  EXPECT_EQ(training.location, PString("Club pitch"));
  EXPECT_EQ(training.body, PString("Bring cones, bibs."));
  EXPECT_EQ(training.repeatRule, PString("FREQ=WEEKLY;UNTIL=20261227"));  // COUNT=4
  ASSERT_EQ(training.excludedDates.size(), 1u);
  EXPECT_EQ(training.excludedDates[0], 20261213u);
  ASSERT_EQ(training.alarms.size(), 1u);  // the one relative to the end is left out
  EXPECT_EQ(training.alarms[0], 30u);
  EXPECT_EQ(training.sourceReference, PString("ev-training"));
  ASSERT_EQ(tagNames(s.store, training.id).size(), 1u);

  const Item quiz = find(s.store, "Quiz night");
  EXPECT_EQ(quiz.timeZone, PString("UTC"));
  EXPECT_EQ(quiz.startTime, 19 * 60);
  EXPECT_EQ(quiz.endTime, 21 * 60 + 30);

  const Item holiday = find(s.store, "Holiday");
  EXPECT_TRUE(holiday.allDay);
  EXPECT_EQ(holiday.startDate, 20261228u);
  EXPECT_EQ(holiday.endDate, 20261230u);  // DTEND is the day after

  EXPECT_EQ(find(s.store, "Mum").repeatRule, PString("FREQ=YEARLY"));

  const Item floating = find(s.store, "Floating");
  EXPECT_TRUE(floating.timeZone.empty());
  EXPECT_EQ(floating.startTime, 9 * 60);
  EXPECT_EQ(floating.sourceReference, PString("calendar.ics#Floating@20261207T090000"));

  const Item kit = find(s.store, "Order kit");
  EXPECT_TRUE(kit.has(kRoleTask));
  EXPECT_EQ(kit.dueDate, 20261210u);
  EXPECT_EQ(kit.priority, 1);
  EXPECT_FALSE(kit.done);
  EXPECT_EQ(kit.body, PString("Location: Online"));

  const Item pitch = find(s.store, "Book pitch");
  EXPECT_EQ(pitch.dueDate, 20261202u);  // 23:00 UTC is the next day an hour ahead
  EXPECT_TRUE(pitch.done);
  EXPECT_EQ(pitch.completedAt, 1796032800000);  // 2026-11-30 10:00 UTC
  EXPECT_EQ(pitch.priority, 5);
}

// Spec "Unsupported repeat": one event on its first date, the rule in the body.
TEST(PimImport, UnsupportedRepeatIsOneEvent) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  importFixture(s.store, ImportFormat::ICalendar, "calendar.ics", local);
  const Item quiz = find(s.store, "Quiz night");
  EXPECT_TRUE(quiz.repeatRule.empty());
  EXPECT_EQ(quiz.startDate, 20261226u);
  EXPECT_EQ(quiz.body, PString("Repeat not imported: FREQ=MONTHLY;BYDAY=-1FR"));
}

// Spec "Owner's export", in small: the notes in the same notebook tree,
// attachment links kept.
TEST(PimImport, JoplinExport) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  const ImportCounts counts = importJoplin(s.store, local);
  EXPECT_EQ(counts.added, 4u);
  EXPECT_EQ(counts.notebooks, 2u);  // "Home" holds only to-dos, which are in no notebook

  const Item plan = find(s.store, "Session plan");
  EXPECT_TRUE(plan.has(kRoleNote));
  EXPECT_FALSE(plan.has(kRoleTask));
  EXPECT_EQ(plan.body, PString("Warm up **10 min**.\n\n![cones.png](../../_resources/cones.png)"));
  EXPECT_EQ(plan.sourceFrom, PString("Joplin"));
  EXPECT_EQ(plan.sourceReference, PString("Football Coaching/U12/Session plan.md"));
  EXPECT_EQ(plan.sourceDate, 1793525400000);  // created 2026-11-01 09:30 UTC
  const PVector<RecordId> path = s.store.notebookPath(plan.notebook);
  ASSERT_EQ(path.size(), 2u);
  EXPECT_EQ(s.store.notebook(path[0])->name, PString("Football Coaching"));
  EXPECT_EQ(s.store.notebook(path[1])->name, PString("U12"));
  const PVector<PString> tags = tagNames(s.store, plan.id);
  ASSERT_EQ(tags.size(), 2u);
  EXPECT_EQ(tags[0], PString("football"));
  EXPECT_EQ(tags[1], PString("u12s"));

  const Item drills = find(s.store, "Drills: passing");
  EXPECT_EQ(drills.body, PString("- Triangle\n- Square"));  // the repeated heading is dropped
  EXPECT_EQ(drills.notebook, path[0]);

  // To-dos are plain tasks in no notebook (tasks-without-notebooks D7);
  // a due at 23:30 makes a task and event at that time.
  const Item shopping = find(s.store, "Shopping");
  EXPECT_EQ(shopping.roles, kRoleTask | kRoleEvent);
  EXPECT_EQ(shopping.dueDate, 20261205u);
  EXPECT_EQ(shopping.startDate, 20261205u);
  EXPECT_EQ(shopping.startTime, uint16_t{23 * 60 + 30});
  EXPECT_EQ(shopping.endTime, uint16_t{23 * 60 + 30});
  EXPECT_FALSE(shopping.allDay);
  EXPECT_FALSE(shopping.done);
  EXPECT_TRUE(isZeroId(shopping.notebook));
  const Item gas = find(s.store, "Paid gas bill");
  EXPECT_EQ(gas.roles, kRoleTask);
  EXPECT_TRUE(gas.done);
  EXPECT_TRUE(isZeroId(gas.notebook));
}

// Spec "Importing twice": nothing is duplicated, changes are updated.
TEST(PimImport, ImportingTwiceUpdates) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  std::string first = card(1) + card(2) + card(3);
  {
    Importer importer(s.store, ImportFormat::VCard, local);
    importText(importer, "c.vcf", first);
  }
  const RecordId bob = find(s.store, "First2 Last2").id;
  // The user moves one and makes it private; a re-import keeps both.
  Item moved = find(s.store, "First3 Last3");
  RecordId other;
  ASSERT_TRUE(s.store.createNotebook("Club", RecordId{}, other));
  moved.notebook = other;
  moved.isPrivate = true;
  ASSERT_TRUE(s.store.saveItem(moved));

  // In a later session, with card 2's phone changed.
  store_test::Device::Session later(d);
  Importer importer(later.store, ImportFormat::VCard, local);
  importText(importer, "c.vcf", card(1) + card(2, "07700 900999") + card(3) + card(4));
  EXPECT_EQ(importer.counts().added, 1u);
  EXPECT_EQ(importer.counts().updated, 1u);
  EXPECT_EQ(importer.counts().unchanged, 2u);
  size_t contacts = 0;
  later.store.forEachItem([&](const ItemSummary& c) { contacts += c.has(kRoleContact) ? 1 : 0; },
                          PimStore::Hidden::Include);
  EXPECT_EQ(contacts, 4u);
  Item changed;
  ASSERT_TRUE(later.store.getItem(bob, changed));
  EXPECT_EQ(changed.phones[0].text, PString("07700 900999"));
  Item kept;
  ASSERT_TRUE(later.store.getItem(moved.id, kept));
  EXPECT_EQ(kept.notebook, other);
  EXPECT_TRUE(kept.isPrivate);
}

TEST(PimImport, ImportingTwiceCalendarAndJoplin) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  importFixture(s.store, ImportFormat::ICalendar, "calendar.ics", local);
  importJoplin(s.store, local);
  const size_t items = s.store.itemCount();
  const size_t notebooks = s.store.childNotebooks(RecordId{}).size();

  const ImportCounts calendar = importFixture(s.store, ImportFormat::ICalendar, "calendar.ics", local);
  EXPECT_EQ(calendar.added, 0u);
  EXPECT_EQ(calendar.updated, 0u);
  EXPECT_EQ(calendar.unchanged, 7u);
  const ImportCounts joplin = importJoplin(s.store, local);
  EXPECT_EQ(joplin.added, 0u);
  EXPECT_EQ(joplin.unchanged, 4u);
  EXPECT_EQ(joplin.notebooks, 0u);
  EXPECT_EQ(s.store.itemCount(), items);
  EXPECT_EQ(s.store.childNotebooks(RecordId{}).size(), notebooks);
}

// An imported item the user trashed comes back as a new one.
TEST(PimImport, TrashedItemIsAddedAgain) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  {
    Importer importer(s.store, ImportFormat::VCard, local);
    importText(importer, "c.vcf", card(1));
  }
  ASSERT_TRUE(s.store.trashItem(find(s.store, "First1 Last1").id));
  Importer importer(s.store, ImportFormat::VCard, local);
  importText(importer, "c.vcf", card(1));
  EXPECT_EQ(importer.counts().added, 1u);
}

namespace {

std::vector<std::string>& zoneRules() {
  static std::vector<std::string> loaded = [] {
    std::vector<std::string> out;
    for (const timezone_table::Entry& entry : timezone_table::entries()) out.push_back(entry.tz);
    return out;
  }();
  return loaded;
}

const char* zoneRuleAt(const uint8_t index) {
  return index < zoneRules().size() ? zoneRules()[index].c_str() : nullptr;
}

Item importOne(PimStore& store, ImportFormat format, const std::string& text, const char* title, const LocalTime& local,
               ZoneRuleLookup rules = nullptr) {
  ImportOptions options;
  options.rules = rules;
  Importer importer(store, format, local, options);
  importText(importer, "/Import/one", text);
  return find(store, title);
}

}  // namespace

// A UTC UNTIL ends on the date of its last occurrence in the event's zone.
TEST(PimImport, UtcUntilInEventZone) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  const Item ny = importOne(s.store, ImportFormat::ICalendar,
                            "BEGIN:VEVENT\nUID:ny\nSUMMARY:NY\nDTSTART;TZID=America/New_York:20261201T200000\n"
                            "RRULE:FREQ=DAILY;UNTIL=20261216T010000Z\nEXDATE:20261203T010000Z\nEND:VEVENT\n",
                            "NY", local, zoneRuleAt);
  EXPECT_EQ(ny.repeatRule, PString("FREQ=DAILY;UNTIL=20261215"));
  ASSERT_EQ(ny.excludedDates.size(), 1u);
  EXPECT_EQ(ny.excludedDates[0], 20261202u);  // 20:00 on the 2nd in New York
  const Item sydney = importOne(s.store, ImportFormat::ICalendar,
                                "BEGIN:VEVENT\nUID:syd\nSUMMARY:Sydney\nDTSTART;TZID=Australia/Sydney:20261201T090000\n"
                                "RRULE:FREQ=DAILY;UNTIL=20261214T220000Z\nEND:VEVENT\n",
                                "Sydney", local, zoneRuleAt);
  EXPECT_EQ(sydney.repeatRule, PString("FREQ=DAILY;UNTIL=20261215"));
  // An UNTIL before the start time on its date ends the day before.
  const Item early = importOne(s.store, ImportFormat::ICalendar,
                               "BEGIN:VEVENT\nUID:early\nSUMMARY:Early\nDTSTART;TZID=Australia/Sydney:20261201T090000\n"
                               "RRULE:FREQ=DAILY;UNTIL=20261214T200000Z\nEND:VEVENT\n",
                               "Early", local, zoneRuleAt);
  EXPECT_EQ(early.repeatRule, PString("FREQ=DAILY;UNTIL=20261214"));
}

TEST(PimImport, ByteOrderMarkIsIgnored) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  importOne(s.store, ImportFormat::VCard,
            "\xEF\xBB\xBF"
            "BEGIN:VCARD\nFN:Bom Card\nEND:VCARD\n",
            "Bom Card", local);
  const Item note =
      importOne(s.store, ImportFormat::Joplin, "\xEF\xBB\xBF---\ntitle: Bom note\n---\n\nText\n", "Bom note", local);
  EXPECT_EQ(note.body, PString("Text"));
}

TEST(PimImport, OverlongLinesAreSkipped) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  const std::string huge(kImportMaxLine + 100, 'A');
  Importer importer(s.store, ImportFormat::VCard, local);
  // A cut picture is fine; a cut note would be wrong.
  importText(importer, "big.vcf",
             "BEGIN:VCARD\nFN:Has Photo\nPHOTO;ENCODING=b:" + huge + "\nEND:VCARD\nBEGIN:VCARD\nFN:Long Note\nNOTE:" +
                 huge + "\nEND:VCARD\nBEGIN:VCARD\nFN:Folded Note\nNOTE:x\n " + huge + "\nEND:VCARD\n");
  EXPECT_EQ(importer.counts().added, 1u);
  EXPECT_EQ(importer.counts().skipped, 2u);
  EXPECT_TRUE(find(s.store, "Has Photo").body.empty());

  Importer joplin(s.store, ImportFormat::Joplin, local);
  std::string body;
  for (size_t i = 0; i * 1000 < kImportMaxBody + 1000; ++i) body += std::string(999, 'b') + "\n";
  importText(joplin, "Big.md", "---\ntitle: Big\n---\n" + body);
  EXPECT_EQ(joplin.counts().skipped, 1u);
  EXPECT_EQ(joplin.counts().added, 0u);
}

// Items without a UID are named by file and name, so adding one to the file
// doesn't move the others.
TEST(PimImport, NoUidCardInserted) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  auto noUid = [](const char* name, const char* phone) {
    return std::string("BEGIN:VCARD\nFN:") + name + "\nTEL:" + phone + "\nEND:VCARD\n";
  };
  {
    Importer importer(s.store, ImportFormat::VCard, local);
    importText(importer, "/Import/a.vcf", noUid("Al One", "1") + noUid("Cy Three", "3"));
  }
  Importer importer(s.store, ImportFormat::VCard, local);
  importText(importer, "/Import/a.vcf", noUid("Al One", "1") + noUid("Bo Two", "2") + noUid("Cy Three", "3"));
  EXPECT_EQ(importer.counts().added, 1u);
  EXPECT_EQ(importer.counts().unchanged, 2u);
  EXPECT_EQ(find(s.store, "Cy Three").phones[0].text, PString("3"));
  EXPECT_EQ(find(s.store, "Bo Two").sourceReference, PString("/Import/a.vcf#Bo Two"));
  // The same file name in another folder is another file.
  Importer other(s.store, ImportFormat::VCard, local);
  importText(other, "/Other/a.vcf", noUid("Al One", "9"));
  EXPECT_EQ(other.counts().added, 1u);
}

// An edit on the device stays until the file itself changes.
TEST(PimImport, DeviceEditKeptUntilFileChanges) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  {
    Importer importer(s.store, ImportFormat::VCard, local);
    importText(importer, "c.vcf", card(1));
  }
  Item edited = find(s.store, "First1 Last1");
  edited.jobTitle = "Treasurer";
  ASSERT_TRUE(s.store.saveItem(edited));
  {
    Importer importer(s.store, ImportFormat::VCard, local);
    importText(importer, "c.vcf", card(1));
    EXPECT_EQ(importer.counts().unchanged, 1u);
  }
  EXPECT_EQ(find(s.store, "First1 Last1").jobTitle, PString("Treasurer"));
  Importer importer(s.store, ImportFormat::VCard, local);
  importText(importer, "c.vcf", card(1, "07700 900111"));
  EXPECT_EQ(importer.counts().updated, 1u);
  const Item updated = find(s.store, "First1 Last1");
  EXPECT_EQ(updated.phones[0].text, PString("07700 900111"));
  EXPECT_TRUE(updated.jobTitle.empty());  // the file wins once it changes
}

TEST(PimImport, VCardExtraFieldsAndAppleLabels) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  const Item x = importOne(s.store, ImportFormat::VCard,
                           "BEGIN:VCARD\nFN:Xa Vier\nTITLE:Coach\nTITLE:Referee\nORG:Club\nORG:School;Maths\n"
                           "X-SKYPE:xavier99\nX-ABUID:ABC:ABPerson\nitem1.TEL:0115 1\n"
                           "item1.X-ABLabel:_$!<Mobile>!$_\nitem2.EMAIL:x@example.com\nitem2.X-ABLabel:_$!<Work>!$_\n"
                           "item3.TEL:0115 3\nitem3.X-ABLabel:Grandma\nEND:VCARD\n",
                           "Xa Vier", local);
  EXPECT_EQ(x.jobTitle, PString("Coach"));
  EXPECT_EQ(x.company, PString("Club"));
  EXPECT_EQ(x.body, PString("Title: Referee\nCompany: School, Maths\nSkype: xavier99"));
  ASSERT_EQ(x.phones.size(), 2u);
  EXPECT_EQ(x.phones[0].label, static_cast<uint8_t>(PhoneLabel::Mobile));
  EXPECT_EQ(x.phones[1].label, static_cast<uint8_t>(PhoneLabel::Other));  // a name of its own
  EXPECT_EQ(x.emails[0].label, static_cast<uint8_t>(EmailLabel::Work));
}

TEST(PimImport, BrokenStructure) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  Importer importer(s.store, ImportFormat::ICalendar, local);
  // No END before the next BEGIN: the first is still saved; the last is cut off.
  importText(importer, "x.ics",
             "BEGIN:VEVENT\nUID:a\nSUMMARY:First\nDTSTART:20261201T100000\nBEGIN:VEVENT\nUID:b\nSUMMARY:Second\n"
             "DTSTART:20261202T100000\nEND:VEVENT\nBEGIN:VEVENT\nUID:c\nSUMMARY:Cut\nDTSTART:20261203T100000\n");
  EXPECT_EQ(importer.counts().added, 2u);
  EXPECT_EQ(importer.counts().skipped, 1u);
  find(s.store, "First");
  find(s.store, "Second");

  // A quoted-printable soft break keeps a following space.
  const Item qp = importOne(s.store, ImportFormat::VCard,
                            "BEGIN:VCARD\nVERSION:2.1\nFN:Q P\nNOTE;ENCODING=QUOTED-PRINTABLE:one=\n two\nEND:VCARD\n",
                            "Q P", local);
  EXPECT_EQ(qp.body, PString("one two"));
}

// RFC 5545: the start is the first of COUNT occurrences even off the rule.
TEST(PimImport, CountIncludesTheStart) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  // Tuesday 1 December, then Mondays: 1, 7, 14 Dec.
  const Item e = importOne(s.store, ImportFormat::ICalendar,
                           "BEGIN:VEVENT\nUID:c\nSUMMARY:Count\nDTSTART:20261201T100000\n"
                           "RRULE:FREQ=WEEKLY;BYDAY=MO;COUNT=3\nEND:VEVENT\n",
                           "Count", local);
  EXPECT_EQ(e.repeatRule, PString("FREQ=WEEKLY;BYDAY=MO;UNTIL=20261214"));
}

// tasks-without-notebooks D7: a to-do has no category, and a due that is a
// date only, or local midnight, gives a plain task.
TEST(PimImport, JoplinToDoForms) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local(60);  // UTC+1: 23:00Z is local midnight
  const char* head = "---\ncompleted?: no\ntags:\n  - home\n";
  const Item dated = importOne(s.store, ImportFormat::Joplin,
                               std::string(head) + "title: Dated\ndue: 2026-12-05\n---\n\nText\n", "Dated", local);
  EXPECT_EQ(dated.roles, kRoleTask);
  EXPECT_EQ(dated.dueDate, 20261205u);
  EXPECT_TRUE(isZeroId(dated.notebook));
  EXPECT_TRUE(tagNames(s.store, dated.id).empty());
  const Item midnight =
      importOne(s.store, ImportFormat::Joplin, std::string(head) + "title: Midnight\ndue: 2026-12-05 23:00:00Z\n---\n",
                "Midnight", local);
  EXPECT_EQ(midnight.roles, kRoleTask);
  EXPECT_EQ(midnight.dueDate, 20261206u);
  const Item timed = importOne(s.store, ImportFormat::Joplin,
                               std::string(head) + "title: Timed\ndue: 2026-12-05 08:15:00Z\n---\n", "Timed", local);
  EXPECT_EQ(timed.roles, kRoleTask | kRoleEvent);
  EXPECT_EQ(timed.dueDate, 20261205u);
  EXPECT_EQ(timed.startDate, 20261205u);
  EXPECT_EQ(timed.startTime, uint16_t{9 * 60 + 15});
  EXPECT_EQ(timed.endTime, uint16_t{9 * 60 + 15});
}

// tasks-without-notebooks D7: after the tidy split an old note-and-task
// to-do, a re-import updates the task and leaves the note a note.
TEST(PimImport, JoplinReimportAfterTheTidy) {
  store_test::Device d;
  store_test::Device::Session s(d);
  FixedOffsetTime local;
  const std::string first = "---\ntitle: Fence\ncompleted?: no\ndue: 2026-12-05\n---\n\nPosts\n";
  Item todo = importOne(s.store, ImportFormat::Joplin, first, "Fence", local);
  ASSERT_EQ(todo.roles, kRoleTask);
  // As older firmware imported it: a note and task in a notebook.
  todo.roles |= kRoleNote;
  todo.notebook = s.store.defaultNotebook();
  store_test::writeAsReceived(s.store, d.random, d.clock.now, todo);
  ASSERT_EQ(s.store.tidyTasks(), 0u);
  ASSERT_EQ(s.store.itemCount(), 2u);

  Importer importer(s.store, ImportFormat::Joplin, local);
  importText(importer, "/Import/one", "---\ntitle: Fence\ncompleted?: no\ndue: 2026-12-09\n---\n\nPosts\n");
  EXPECT_EQ(importer.counts().added, 0u);
  EXPECT_EQ(importer.counts().updated, 1u);
  EXPECT_EQ(s.store.itemCount(), 2u);
  const Item note = store_test::fetch(s.store, todo.id);
  EXPECT_EQ(note.roles, kRoleNote);
  EXPECT_EQ(note.body, PString("Posts"));
  bool found = false;
  s.store.forEachItem([&](const pim::ItemSummary& item) {
    if (item.id == todo.id) return;
    found = true;
    const Item task = store_test::fetch(s.store, item.id);
    EXPECT_EQ(task.roles, kRoleTask);
    EXPECT_EQ(task.dueDate, 20261209u);
  });
  EXPECT_TRUE(found);
}
