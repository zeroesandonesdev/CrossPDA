// The one-time tidy of tasks-without-notebooks (task 3.2, design D4).
// Shared cases: test/pim_fixtures/README.md, "tasks/".
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>

#include "FixtureJson.h"
#include "PimSync.h"
#include "StoreFixture.h"

using fixture::Json;
using pim::CopyId;
using pim::Entry;

namespace {

const std::string kDir = PIM_FIXTURES_DIR;
const char* const kLog = "/CrossPDA/records-1.log";

Json loadJson(const std::string& name) {
  std::ifstream in(kDir + "/tasks/" + name, std::ios::binary);
  std::stringstream s;
  s << in.rdbuf();
  Json doc;
  EXPECT_TRUE(fixture::parseJson(s.str(), doc)) << name;
  return doc;
}

std::vector<uint8_t> unhex(const std::string& text) {
  std::vector<uint8_t> out;
  for (size_t i = 0; i + 1 < text.size(); i += 2)
    out.push_back(static_cast<uint8_t>(std::stoi(text.substr(i, 2), nullptr, 16)));
  return out;
}

std::string hex(const uint8_t* data, size_t len) {
  std::string out;
  char b[3];
  for (size_t i = 0; i < len; ++i) {
    std::snprintf(b, sizeof(b), "%02x", data[i]);
    out += b;
  }
  return out;
}

std::string hex(const RecordId& id) { return hex(id.data(), id.size()); }

RecordId idFrom(const std::string& text) {
  const std::vector<uint8_t> b = unhex(text);
  RecordId id{};
  std::copy(b.begin(), b.end(), id.begin());
  return id;
}

CopyId copyOf(const std::string& text) {
  const std::vector<uint8_t> b = unhex(text);
  CopyId c = 0;
  for (int i = 7; i >= 0; --i) c = c << 8 | b[i];
  return c;
}

using Entries = std::vector<std::vector<uint8_t>>;

Entries entriesOf(const Json& list) {
  Entries out;
  for (const Json& e : list.items) out.push_back(unhex(e["hex"].text));
  return out;
}

std::vector<uint8_t> logWith(CopyId copy, const Entries& entries) {
  Entry h;
  h.type = 0x01;
  h.origin = copy;
  h.version = 1;
  h.fields.push_back(pim::Field{1, {1, 0}});
  h.fields.push_back(pim::Field{2, {1, 0, 0, 0}});
  std::vector<uint8_t> out;
  EXPECT_TRUE(pim::encodeEntry(h, out));
  for (const auto& e : entries) out.insert(out.end(), e.begin(), e.end());
  return out;
}

struct TidyStore {
  MemoryFileSystem card;
  SetClock clock;
  SeededRandom random;
  std::unique_ptr<PimStore> store;

  TidyStore(CopyId copy, const Entries& entries, int64_t now) : TidyStore(logWith(copy, entries), now) {}
  TidyStore(const std::vector<uint8_t>& log, int64_t now) {
    clock.now = now;
    EXPECT_TRUE(card.makeDirs("/CrossPDA/backups"));
    card.putFile(kLog, log);
    store = std::make_unique<PimStore>(card, clock, random);
    EXPECT_NE(store->open().log.status, pim::Log::OpenStatus::Failed);
  }
  size_t logSize() { return card.contents(kLog).size(); }
};

// An entry's fields as [tag, hex] text, the stamps left out.
std::vector<std::string> fieldsOf(const uint8_t* entry, size_t size, bool links) {
  std::vector<std::string> out;
  pim::FieldReader reader(entry, static_cast<uint32_t>(size));
  pim::FieldRef ref;
  while (reader.next(ref)) {
    if (ref.tag == pim::kStampsTag || (links && (ref.tag == 1 || ref.tag == 2))) continue;
    out.push_back(std::to_string(ref.tag) + "=" + hex(entry + ref.offset, ref.length));
  }
  return out;
}

std::vector<std::string> expectedFields(const Json& list) {
  std::vector<std::string> out;
  for (const Json& f : list.items) out.push_back(std::to_string(f.items[0].number) + "=" + f.items[1].text);
  return out;
}

std::vector<uint8_t> record(PimStore& store, const RecordId& id) {
  std::vector<uint8_t> bytes(store.recordSize(id));
  if (!bytes.empty()) EXPECT_TRUE(store.readRecord(id, bytes.data()));
  return bytes;
}

pim::Stamps stampsOf(const std::vector<uint8_t>& entry) {
  pim::EntryHeader header;
  EXPECT_EQ(pim::checkEntry(entry.data(), entry.size(), header), pim::DecodeResult::Ok);
  pim::Stamps out;
  pim::readStamps(entry.data(), header, out);
  return out;
}

std::set<uint16_t> tagsOf(const std::vector<uint8_t>& entry, const pim::Stamps& stamps) {
  std::set<uint16_t> out;
  pim::FieldReader reader(entry.data(), static_cast<uint32_t>(entry.size()));
  pim::FieldRef ref;
  while (reader.next(ref)) {
    if (ref.tag != pim::kStampsTag) out.insert(ref.tag);
  }
  for (const auto& f : stamps.fields) out.insert(f.tag);
  return out;
}

// Every live record of `type` in the store.
std::set<std::string> liveIds(PimStore& store, uint8_t type) {
  std::set<std::string> out;
  for (const auto& slot : store.storeLog().slots()) {
    if (slot.second.type == type && slot.second.flags == 0) out.insert(hex(slot.first));
  }
  return out;
}

// The store holds exactly the case's expected items and links.
void expectStore(PimStore& store, const Json& expect, const std::string& when) {
  SCOPED_TRACE(when);
  std::set<std::string> items;
  for (const Json& e : expect["items"].items) {
    items.insert(e["id"].text);
    const std::vector<uint8_t> bytes = record(store, idFrom(e["id"].text));
    ASSERT_FALSE(bytes.empty()) << e["id"].text;
    EXPECT_EQ(fieldsOf(bytes.data(), bytes.size(), false), expectedFields(e["fields"])) << e["id"].text;
  }
  EXPECT_EQ(liveIds(store, pim::kTypeItem), items);
  std::set<std::string> links;
  for (const Json& l : expect["links"].items) {
    links.insert(l["id"].text);
    const std::vector<uint8_t> bytes = record(store, idFrom(l["id"].text));
    ASSERT_FALSE(bytes.empty()) << l["id"].text;
    pim::Link link;
    pim::EntryHeader header;
    ASSERT_EQ(pim::checkEntry(bytes.data(), bytes.size(), header), pim::DecodeResult::Ok);
    pim::decodeLink(bytes.data(), header, link);
    EXPECT_EQ(hex(link.from), l["from"].text) << l["id"].text;
    EXPECT_EQ(hex(link.to), l["to"].text) << l["id"].text;
    EXPECT_EQ(fieldsOf(bytes.data(), bytes.size(), true), expectedFields(l["fields"])) << l["id"].text;
  }
  EXPECT_EQ(liveIds(store, pim::kTypeLink), links);
  for (const auto& nb : expect["inNotebook"].fields) {
    std::vector<std::string> got;
    for (const RecordId& id : store.itemsInNotebook(idFrom(nb.first), 0xFF, true, PimStore::Hidden::Include)) {
      got.push_back(hex(id));
    }
    std::sort(got.begin(), got.end());
    std::vector<std::string> want;
    for (const Json& id : nb.second.items) want.push_back(id.text);
    EXPECT_EQ(got, want) << nb.first;
  }
}

void runCase(const std::string& name) {
  SCOPED_TRACE(name);
  const Json doc = loadJson("tidy/" + name + ".json");
  const CopyId copy = copyOf(doc["copyId"].text);
  const Entries store = entriesOf(doc["store"]);
  const int64_t wall = doc["wallClock"].number;
  const Json& expect = doc["expect"];

  TidyStore f(copy, store, wall);
  // Before: D1 read, and the mixed items the work list splits.
  for (const auto& nb : doc["before"]["inNotebook"].fields) {
    std::vector<std::string> got;
    for (const RecordId& id : f.store->itemsInNotebook(idFrom(nb.first), 0xFF, true, PimStore::Hidden::Include)) {
      got.push_back(hex(id));
    }
    std::sort(got.begin(), got.end());
    std::vector<std::string> want;
    for (const Json& id : nb.second.items) want.push_back(id.text);
    EXPECT_EQ(got, want) << "before " << nb.first;
  }
  std::vector<std::string> mixed;
  for (const PimStore::TidyStep& step : f.store->tidyWork()) {
    if (step.kind == PimStore::TidyStep::Split) mixed.push_back(hex(step.id));
  }
  std::sort(mixed.begin(), mixed.end());
  std::vector<std::string> wantMixed;
  for (const Json& id : doc["before"]["mixed"].items) wantMixed.push_back(id.text);
  EXPECT_EQ(mixed, wantMixed);

  const size_t before = f.logSize();
  EXPECT_EQ(f.store->tidyTasks(), 0u);
  const size_t after = f.logSize();
  // As many entries as the reference: count them in the appended bytes.
  const std::vector<uint8_t> log = f.card.contents(kLog);
  std::vector<size_t> ends;  // where each entry the run appended ends
  for (size_t at = before; at < after;) {
    pim::EntryHeader header;
    ASSERT_EQ(pim::checkEntry(log.data() + at, after - at, header), pim::DecodeResult::Ok);
    at += header.size;
    ends.push_back(at);
  }
  EXPECT_EQ(ends.size(), static_cast<size_t>(expect["writes"].number));
  expectStore(*f.store, expect, "after the tidy");

  // Stamps: only what changed is stamped (a tag 6 clear: tag 6 alone).
  std::map<std::string, std::vector<uint8_t>> old;
  for (const auto& e : store) old[hex(e.data() + 8, 16)] = e;  // later entries win in these cases
  for (const auto& r : expect["restamped"].fields) {
    const std::vector<uint8_t> now = record(*f.store, idFrom(r.first));
    const pim::Stamps a = stampsOf(old.at(r.first));
    const pim::Stamps b = stampsOf(now);
    std::set<uint16_t> tags = tagsOf(old.at(r.first), a);
    for (uint16_t t : tagsOf(now, b)) tags.insert(t);
    std::vector<int64_t> changed;
    for (uint16_t t : tags) {
      if (t != pim::kBodyTag && a.of(t) != b.of(t)) changed.push_back(t);
    }
    std::vector<int64_t> want;
    for (const Json& t : r.second.items) want.push_back(t.number);
    EXPECT_EQ(changed, want) << r.first;
  }

  // A second run writes nothing, and nor does a reopen and a run.
  EXPECT_TRUE(f.store->tidyWork().empty());
  EXPECT_EQ(f.store->tidyTasks(), 0u);
  EXPECT_EQ(f.logSize(), after);
  f.store = std::make_unique<PimStore>(f.card, f.clock, f.random);
  f.store->open();
  EXPECT_TRUE(f.store->tidyWork().empty());

  // A power cut after each entry this run appended, in its own order, then
  // the next open finishes the same store.
  if (doc["cutAfterEachWrite"].boolean) {
    for (size_t k = 0; k + 1 < ends.size(); ++k) {
      TidyStore c(std::vector<uint8_t>(log.begin(), log.begin() + static_cast<std::ptrdiff_t>(ends[k])), wall);
      EXPECT_EQ(c.store->tidyTasks(), 0u);
      expectStore(*c.store, expect, "cut after write " + std::to_string(k + 1));
    }
  }
}

}  // namespace

TEST(Tidy, StoreFixture) { runCase("store"); }
TEST(Tidy, RemixedByOldFirmware) { runCase("remix"); }
TEST(Tidy, WorkedOutIdsTaken) { runCase("marker"); }
TEST(Tidy, ReusedTaskKeepsItsRepeat) { runCase("reuse"); }

// D4: the tag 6 clear works on the stored entry. A task as another writer
// may store it (no tag 4, priority 1 written out, an unknown task field and
// a field this version doesn't know) keeps every field but tag 6, and only
// tag 6 gets a new stamp.
TEST(Tidy, ClearKeepsTheStoredFields) {
  const CopyId hub = copyOf("99aabbccddeeff00");
  const RecordId inbox = idFrom("0a0b0c0d0e0f00112233445566778899");
  const RecordId id = idFrom("51525354555657585960616263646566");
  Entry nb;
  nb.type = pim::kTypeNotebook;
  nb.id = inbox;
  nb.origin = hub;
  nb.version = 100ull << 16;
  nb.fields.push_back(pim::Field{1, {'I', 'n'}});
  Entry task;
  task.type = pim::kTypeItem;
  task.id = id;
  task.origin = hub;
  task.version = 101ull << 16;
  task.fields.push_back(pim::Field{1, {'P', 'a', 'y'}});
  task.fields.push_back(pim::Field{5, {pim::kRoleTask}});
  task.fields.push_back(pim::Field{6, std::vector<uint8_t>(inbox.begin(), inbox.end())});
  task.fields.push_back(pim::Field{513, {1}});
  task.fields.push_back(pim::Field{700, {7, 7}});
  task.fields.push_back(pim::Field{1900, {9}});
  pim::stampEntry(nb, nullptr, nullptr);
  pim::stampEntry(task, nullptr, nullptr);
  Entries entries(2);
  ASSERT_TRUE(pim::encodeEntry(nb, entries[0]));
  ASSERT_TRUE(pim::encodeEntry(task, entries[1]));
  TidyStore f(hub, entries, 1798113600000);
  const std::vector<uint8_t> old = record(*f.store, id);

  EXPECT_EQ(f.store->tidyTasks(), 0u);
  const std::vector<uint8_t> now = record(*f.store, id);
  std::vector<std::string> want = fieldsOf(old.data(), old.size(), false);
  for (std::string& field : want) {
    if (field.rfind("6=", 0) == 0) field = "6=" + std::string(32, '0');
  }
  EXPECT_EQ(fieldsOf(now.data(), now.size(), false), want);
  const pim::Stamps a = stampsOf(old);
  const pim::Stamps b = stampsOf(now);
  std::vector<uint16_t> changed;
  for (uint16_t t : tagsOf(now, b)) {
    if (t != pim::kBodyTag && a.of(t) != b.of(t)) changed.push_back(t);
  }
  EXPECT_EQ(changed, std::vector<uint16_t>{6});
  EXPECT_TRUE(pim::isZeroId(f.store->summary(id)->notebook));
  EXPECT_TRUE(f.store->tidyWork().empty());
}

// rules.json: D1 and D2 for every roles value.
TEST(Tidy, RulesFixture) {
  const Json doc = loadJson("rules.json");
  ASSERT_FALSE(doc["cases"].items.empty());
  for (const Json& c : doc["cases"].items) {
    const uint8_t roles = static_cast<uint8_t>(c["roles"].number);
    EXPECT_EQ(pim::inNotebook(roles), c["inNotebook"].boolean) << c["roles"].number;
    Item item = withRoles("x", roles);
    EXPECT_EQ(pim::validateItem(item) == pim::ItemError::TaskMixed, c["refused"].boolean) << c["roles"].number;
  }
}
