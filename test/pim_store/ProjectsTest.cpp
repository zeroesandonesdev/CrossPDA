// Projects and attachments in the store (pim-projects tasks 3.1 and 3.2):
// the project and file roles, link types 5 and 6, the note-to-file delete
// cascade and the queries. Shared cases: test/pim_fixtures/README.md,
// "projects/".
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>

#include "FixtureJson.h"
#include "StoreFixture.h"

using fixture::Json;
using pim::CopyId;
using pim::Entry;
using pim::LinkType;

namespace {

const std::string kDir = PIM_FIXTURES_DIR;
const char* const kLog = "/CrossPDA/records-1.log";
constexpr int64_t kT0 = 1798113600000;  // the fixtures' time 0, 2026-12-24T12:00:00Z

Json loadJson(const std::string& name) {
  std::ifstream in(kDir + "/projects/" + name, std::ios::binary);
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

RecordId idOf(const std::vector<uint8_t>& entry) {
  RecordId id;
  std::copy(entry.begin() + 8, entry.begin() + 24, id.begin());
  return id;
}

CopyId copyOf(const std::string& text) {
  const std::vector<uint8_t> b = unhex(text);
  CopyId c = 0;
  for (int i = 7; i >= 0; --i) c = c << 8 | b[i];
  return c;
}

const CopyId kDev = copyOf("1122334455667788");
const CopyId kHub = copyOf("99aabbccddeeff00");

std::vector<std::vector<uint8_t>> entriesOf(const Json& list) {
  std::vector<std::vector<uint8_t>> out;
  for (const Json& e : list.items) out.push_back(unhex(e["hex"].text));
  return out;
}

std::vector<uint8_t> joined(const std::vector<std::vector<uint8_t>>& entries) {
  std::vector<uint8_t> out;
  for (const auto& e : entries) out.insert(out.end(), e.begin(), e.end());
  return out;
}

// A generation 1 log written by `copy`, holding `entries`.
std::vector<uint8_t> logWith(CopyId copy, const std::vector<std::vector<uint8_t>>& entries) {
  Entry h;
  h.type = 0x01;
  h.origin = copy;
  h.version = 1;
  h.fields.push_back(pim::Field{1, {1, 0}});
  h.fields.push_back(pim::Field{2, {1, 0, 0, 0}});
  std::vector<uint8_t> out;
  EXPECT_TRUE(pim::encodeEntry(h, out));
  const std::vector<uint8_t> rest = joined(entries);
  out.insert(out.end(), rest.begin(), rest.end());
  return out;
}

struct FixtureStore {
  MemoryFileSystem card;
  SetClock clock;
  SeededRandom random;
  std::unique_ptr<PimStore> store;

  FixtureStore(CopyId copy, const std::vector<std::vector<uint8_t>>& entries, int64_t now) {
    clock.now = now;
    EXPECT_TRUE(card.makeDirs("/CrossPDA/backups"));
    card.putFile(kLog, logWith(copy, entries));
    store = std::make_unique<PimStore>(card, clock, random);
    EXPECT_NE(store->open().log.status, pim::Log::OpenStatus::Failed);
  }
  std::vector<uint8_t> record(const RecordId& id) const {
    std::vector<uint8_t> bytes(store->recordSize(id));
    if (!bytes.empty()) {
      EXPECT_TRUE(store->readRecord(id, bytes.data()));
    }
    return bytes;
  }
};

std::vector<std::string> sortedHex(const pim::PVector<RecordId>& ids) {
  std::vector<std::string> out;
  for (const RecordId& id : ids) out.push_back(hex(id));
  std::sort(out.begin(), out.end());
  return out;
}

std::vector<std::string> texts(const Json& list) {
  std::vector<std::string> out;
  for (const Json& e : list.items) out.push_back(e.text);
  return out;
}

uint64_t le(const pim::PVector<uint8_t>& v) {
  uint64_t n = 0;
  for (size_t i = v.size(); i-- > 0;) n = n << 8 | v[i];
  return n;
}

std::string rawText(const Item& item, uint16_t tag) {
  const pim::RawField* f = pim::rawField(item, tag);
  return f == nullptr ? std::string() : std::string(f->value.begin(), f->value.end());
}

// The store fixture's entries, opened by the device (kDev).
struct StoreCase {
  Json doc = loadJson("store.json");
  std::vector<std::vector<uint8_t>> entries = entriesOf(doc["store"]);
  FixtureStore f{kDev, entries, kT0 + 3600 * 1000};
};

}  // namespace

TEST(Projects, StoreFixtureReadsAsExpected) {
  StoreCase c;
  PimStore& store = *c.f.store;
  const Json& expect = c.doc["expect"];
  for (const Json& e : expect["items"].items) {
    SCOPED_TRACE(e["name"].text);
    const RecordId id = idFrom(e["id"].text);
    const pim::ItemSummary* s = store.summary(id);
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->roles, e["roles"].number);
    const RecordId nb = store.notebookOf(*s);
    // The shared expectation predates tasks-without-notebooks (D1: a task is
    // in no notebook); it changes with that change's hub task 5.1.
    if (e["notebook"].kind == Json::Kind::Null || !pim::inNotebook(s->roles)) {
      EXPECT_TRUE(pim::isZeroId(nb));
    } else {
      EXPECT_EQ(hex(nb), e["notebook"].text);
    }
    const Item item = fetch(store, id);
    EXPECT_EQ(item.title, e["title"].text.c_str());
    if (e.has("project")) {
      const Json& p = e["project"];
      EXPECT_EQ(item.projectStart.value_or(0), p.has("startDate") ? p["startDate"].number : 0);
      EXPECT_EQ(item.projectTarget.value_or(0), p.has("targetDate") ? p["targetDate"].number : 0);
      // Retired tags (D18) are dropped on reading: not kept as unknown fields.
      if (p.has("retiredFields")) {
        for (const Json& t : p["retiredFields"].items) {
          EXPECT_EQ(pim::rawField(item, static_cast<uint16_t>(t.number)), nullptr) << t.number;
        }
      }
    }
    if (e.has("file")) {
      const Json& file = e["file"];
      EXPECT_EQ(rawText(item, pim::kFileNameTag), file["name"].text);
      ASSERT_NE(pim::rawField(item, pim::kFileSizeTag), nullptr);
      EXPECT_EQ(le(pim::rawField(item, pim::kFileSizeTag)->value), static_cast<uint64_t>(file["size"].number));
      const pim::RawField* hash = pim::rawField(item, 1538);
      ASSERT_NE(hash, nullptr);
      EXPECT_EQ(hex(hash->value.data(), hash->value.size()), file["sha256"].text);
      EXPECT_EQ(rawText(item, 1539), file["mediaType"].text);
      EXPECT_EQ(rawText(item, 1540), file["addedOn"].text);
    }
    // File fields are kept raw on the device; any other raw tag is unknown.
    std::vector<int64_t> unknown;
    for (const pim::RawField& raw : item.unknown) {
      if (raw.tag < pim::kFileNameTag || raw.tag > pim::kFileLastTag) unknown.push_back(raw.tag);
    }
    std::vector<int64_t> want;
    if (e.has("unknownFields")) {
      for (const Json& t : e["unknownFields"].items) want.push_back(t.number);
    }
    EXPECT_EQ(unknown, want);
  }
  for (const Json& l : expect["links"].items) {
    const RecordId from = idFrom(l["from"].text);
    bool found = false;
    for (const PimStore::LinkView& view : store.linksOf(from)) {
      if (hex(view.link) == l["id"].text) {
        found = view.outgoing && hex(view.other) == l["to"].text && static_cast<int>(view.type) == l["type"].number;
      }
    }
    EXPECT_TRUE(found) << l["id"].text;
  }
  for (const auto& nb : expect["inNotebook"].fields) {
    std::vector<std::string> want;
    for (const std::string& id : texts(nb.second)) {
      const pim::ItemSummary* s = store.summary(idFrom(id));
      if (s != nullptr && pim::inNotebook(s->roles)) want.push_back(id);  // tasks: see above
    }
    EXPECT_EQ(sortedHex(store.itemsInNotebook(idFrom(nb.first), 0xFF, true, PimStore::Hidden::Include)), want)
        << nb.first;
  }
  for (const auto& m : expect["projectsOf"].fields) {
    EXPECT_EQ(sortedHex(store.projectsOf(idFrom(m.first))), texts(m.second)) << m.first;
  }
  for (const auto& p : expect["membersOf"].fields) {
    EXPECT_EQ(sortedHex(store.membersOf(idFrom(p.first))), texts(p.second)) << p.first;
  }
  for (const auto& n : expect["attachmentsOf"].fields) {
    EXPECT_EQ(sortedHex(store.attachmentsOf(idFrom(n.first))), texts(n.second)) << n.first;
  }
}

TEST(Projects, RemovingAMembershipDeletesEveryLinkOfThePair) {
  StoreCase c;
  PimStore& store = *c.f.store;
  for (const Json& r : c.doc["expect"]["removeMembership"].items) {
    const RecordId member = idFrom(r["member"].text);
    const RecordId project = idFrom(r["project"].text);
    ASSERT_TRUE(store.removeFromProject(member, project));
    for (const Json& gone : r["deletes"].items) {
      const std::vector<uint8_t> held = c.f.record(idFrom(gone.text));
      ASSERT_GT(held.size(), 7u);
      EXPECT_EQ(held[7] & pim::kFlagDeleted, pim::kFlagDeleted) << gone.text;  // a deletion marker
    }
    EXPECT_TRUE(store.projectsOf(member).empty());
    EXPECT_FALSE(store.removeFromProject(member, project));
  }
}

// Pass-through: every item decodes and encodes to the same fields but the
// retired ones (D18), and every entry survives compaction byte for byte and
// is sent unchanged.
TEST(Projects, StoreFixtureWritesBackByteForByte) {
  StoreCase c;
  for (const std::vector<uint8_t>& e : c.entries) {
    pim::EntryHeader header;
    ASSERT_EQ(pim::checkEntry(e.data(), e.size(), header), pim::DecodeResult::Ok);
    if (header.type != pim::kTypeItem) continue;
    Item item;
    EXPECT_EQ(pim::decodeItem(e.data(), header, true, item), 0u);
    Entry encoded;
    ASSERT_TRUE(pim::encodeItem(item, encoded));
    // encodeItem always writes the changed time and a note's position, which
    // the fixtures leave out; the stamps are the store's, not the codec's.
    std::vector<std::pair<uint16_t, std::string>> want;
    pim::FieldReader reader(e.data(), static_cast<uint32_t>(e.size()));
    pim::FieldRef ref;
    while (reader.next(ref)) {
      if (ref.tag != pim::kStampsTag && !pim::retiredItemTag(ref.tag)) {
        want.emplace_back(ref.tag, hex(e.data() + ref.offset, ref.length));
      }
    }
    std::vector<std::pair<uint16_t, std::string>> got;
    for (const pim::Field& f : encoded.fields) {
      if (f.tag != 4 && f.tag != 256) got.emplace_back(f.tag, hex(f.value.data(), f.value.size()));
    }
    EXPECT_EQ(got, want) << hex(header.id);
  }
  ASSERT_TRUE(c.f.store->compactNow());
  for (const std::vector<uint8_t>& e : c.entries) {
    const std::vector<uint8_t> held = c.f.record(idOf(e));
    EXPECT_EQ(hex(held.data(), held.size()), hex(e.data(), e.size()));
  }
  const pim::PVector<RecordId> sent = c.f.store->idsToSend(pim::KnowledgeVector{}, {1}, {1});
  EXPECT_EQ(sent.size(), c.entries.size());
}

TEST(Projects, SavingAProjectWritesNoNotebook) {
  StoreCase c;
  PimStore& store = *c.f.store;
  const RecordId garden = idFrom("551e49f2ab0326cfd498d90dbb115a5b");  // tag 6 names the default notebook
  Item item = fetch(store, garden);
  EXPECT_FALSE(pim::isZeroId(item.notebook));
  item.title = "Garden and shed";
  ASSERT_TRUE(store.saveItem(item));
  EXPECT_TRUE(pim::isZeroId(fetch(store, garden).notebook));
  EXPECT_TRUE(pim::isZeroId(store.notebookOf(*store.summary(garden))));
  EXPECT_EQ(fetch(store, garden).projectTarget.value_or(0), 20270301u);
}

TEST(Projects, DeleteNoteWithFileFixture) {
  const Json doc = loadJson("delete/note-with-file.json");
  FixtureStore f(copyOf(doc["copyId"].text), entriesOf(doc["store"]), doc["wallClock"].number);
  const size_t before = f.card.contents(kLog).size();
  ASSERT_TRUE(f.store->deleteItem(idFrom(doc["deleteItem"].text)));
  const std::vector<uint8_t>& log = f.card.contents(kLog);
  const std::vector<uint8_t> want = joined(entriesOf(doc["expectWritten"]));
  EXPECT_EQ(hex(log.data() + before, log.size() - before), hex(want.data(), want.size()));
}

// The device applies records newest-wins, so memberships from two copies
// both stay (merge/two-projects from the device's side).
TEST(Projects, TwoProjectsFromTwoCopiesBothStay) {
  const Json doc = loadJson("merge/two-projects.json");
  std::vector<std::vector<uint8_t>> held;
  std::vector<std::vector<uint8_t>> fromHub;
  // The device holds what the hub held, except the hub's own link, plus the
  // link it made itself (the batch); the hub's link then arrives.
  for (const std::vector<uint8_t>& e : entriesOf(doc["hub"])) (e[6] == pim::kTypeLink ? fromHub : held).push_back(e);
  for (const std::vector<uint8_t>& e : entriesOf(doc["batches"].items[0])) held.push_back(e);
  FixtureStore f(kDev, held, kT0 + 3600 * 1000);
  const std::vector<uint8_t> batch = joined(fromHub);
  pim::KnowledgeVector vector;
  ASSERT_EQ(f.store->applyBatch(batch.data(), batch.size(), kT0 + 3600 * 1000, {1, 13}, vector),
            PimStore::ApplyStatus::Ok);
  const RecordId task = idOf(entriesOf(doc["hub"])[0]);
  EXPECT_EQ(f.store->projectsOf(task).size(), 2u);
}

TEST(Projects, LinksAreRefusedOutsideTheirRoles) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item project = withRoles("Bathroom renovation", pim::kRoleProject);
  Item other = withRoles("Kitchen", pim::kRoleProject);
  Item task = withRoles("Order tiles", pim::kRoleTask);
  Item note = withRoles("Tile sizes", pim::kRoleNote);
  Item file = withRoles("Quote", pim::kRoleFile);
  for (Item* i : {&project, &other, &task, &note, &file}) ASSERT_TRUE(store.createItem(*i));
  EXPECT_TRUE(pim::isZeroId(fetch(store, project.id).notebook));

  EXPECT_FALSE(store.addToProject(other.id, project.id));  // no sub-projects
  EXPECT_FALSE(store.addToProject(file.id, project.id));   // a file joins through its note
  EXPECT_FALSE(store.addToProject(task.id, note.id));      // `to` must be a project
  ASSERT_TRUE(store.addToProject(task.id, project.id));
  ASSERT_TRUE(store.addToProject(task.id, project.id));  // at most one per pair
  EXPECT_EQ(store.linksOf(task.id).size(), 1u);
  ASSERT_TRUE(store.addToProject(task.id, other.id));
  EXPECT_EQ(store.projectsOf(task.id).size(), 2u);

  EXPECT_FALSE(store.attachFile(note.id, note.id));
  EXPECT_FALSE(store.attachFile(task.id, note.id));  // `from` must be a file
  EXPECT_FALSE(store.attachFile(file.id, task.id));  // `to` must be a note
  ASSERT_TRUE(store.attachFile(file.id, note.id));
  Item second = withRoles("Second note", pim::kRoleNote);
  ASSERT_TRUE(store.createItem(second));
  EXPECT_FALSE(store.attachFile(file.id, second.id));  // one note per file
  EXPECT_EQ(store.attachmentsOf(note.id).size(), 1u);
}

TEST(Projects, ProjectFieldsAndRules) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item project = withRoles("Garden", pim::kRoleProject);
  project.projectStart = 20270112;
  project.projectTarget = 20270105;
  EXPECT_FALSE(store.createItem(project));
  EXPECT_EQ(store.lastError(), pim::ItemError::TargetBeforeStart);
  project.projectTarget = 20270129;
  ASSERT_TRUE(store.createItem(project));
  Item read = fetch(store, project.id);
  EXPECT_EQ(read.projectTarget.value_or(0), 20270129u);

  // Removing the role removes its whole range, the reserved tag 1285 too.
  read.unknown.push_back(pim::RawField{1285, {1}});
  read.roles |= pim::kRoleNote;
  pim::removeRole(read, pim::kRoleProject);
  EXPECT_FALSE(read.projectTarget.has_value());
  EXPECT_EQ(pim::rawField(read, 1285), nullptr);
}

TEST(Projects, FileFieldsNeverChange) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item file = withRoles("Quote - tiler", pim::kRoleFile);
  file.unknown.push_back(pim::RawField{pim::kFileNameTag, {'Q', '.', 'p', 'd', 'f'}});
  ASSERT_TRUE(store.createItem(file));
  Item edited = fetch(store, file.id);
  edited.title = "Tiler's quote";  // the title can change
  ASSERT_TRUE(store.saveItem(edited));
  edited.unknown.back().value = {'X', '.', 'p', 'd', 'f'};
  EXPECT_FALSE(store.saveItem(edited));
  EXPECT_EQ(store.lastError(), pim::ItemError::FileChanged);
  Item dropped = fetch(store, file.id);
  dropped.roles = pim::kRoleNote;  // removing the role would remove the fields
  EXPECT_FALSE(store.saveItem(dropped));
  EXPECT_EQ(rawText(fetch(store, file.id), pim::kFileNameTag), "Q.pdf");
}

TEST(Projects, AProjectNeverStopsANotebookBeingDeleted) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  RecordId garden;
  ASSERT_TRUE(store.createNotebook("Garden", RecordId{}, garden));
  // As older firmware may write it: a project whose tag 6 names the notebook.
  Item project = withRoles("Shed", pim::kRoleProject);
  project.id = RecordId{{9}};
  project.notebook = garden;
  Entry e;
  ASSERT_TRUE(pim::encodeItem(project, e));
  e.origin = kHub;
  e.version = static_cast<uint64_t>(d.clock.now) << 16;
  std::vector<uint8_t> bytes;
  ASSERT_TRUE(pim::encodeEntry(e, bytes));
  pim::KnowledgeVector vector;
  ASSERT_EQ(store.applyBatch(bytes.data(), bytes.size(), d.clock.now, {1, 13}, vector), PimStore::ApplyStatus::Ok);
  ASSERT_NE(store.summary(project.id), nullptr);
  EXPECT_TRUE(store.itemsInNotebook(garden, 0xFF, true, PimStore::Hidden::Include).empty());
  EXPECT_TRUE(store.deleteNotebook(garden));
}

TEST(Projects, DeletingAProjectKeepsItsMembers) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item project = withRoles("Bathroom renovation", pim::kRoleProject);
  Item task = withRoles("Fit shower", pim::kRoleTask);
  ASSERT_TRUE(store.createItem(project));
  ASSERT_TRUE(store.createItem(task));
  ASSERT_TRUE(store.addToProject(task.id, project.id));
  ASSERT_TRUE(store.trashItem(project.id));
  EXPECT_TRUE(store.projectsOf(task.id).empty());  // hidden while in the trash
  ASSERT_TRUE(store.restoreItem(project.id));
  EXPECT_EQ(store.projectsOf(task.id).size(), 1u);
  ASSERT_TRUE(store.deleteItem(project.id));
  ASSERT_NE(store.summary(task.id), nullptr);
  EXPECT_TRUE(store.linksOf(task.id).empty());
}

namespace {

// Writes links as received from the hub, so they skip the store's refusals.
void receiveLinks(Device& d, PimStore& store, const std::vector<pim::Link>& links) {
  std::vector<uint8_t> batch;
  uint64_t version = static_cast<uint64_t>(d.clock.now) << 16;
  for (const pim::Link& link : links) {
    Entry e;
    ASSERT_TRUE(pim::encodeLink(link, e));
    e.origin = kHub;
    e.version = ++version;
    std::vector<uint8_t> bytes;
    ASSERT_TRUE(pim::encodeEntry(e, bytes));
    batch.insert(batch.end(), bytes.begin(), bytes.end());
  }
  pim::KnowledgeVector vector;
  ASSERT_EQ(store.applyBatch(batch.data(), batch.size(), d.clock.now, {1, 13}, vector), PimStore::ApplyStatus::Ok);
}

pim::Link linkOf(uint8_t n, const RecordId& from, const RecordId& to, LinkType type) {
  pim::Link link;
  link.id = RecordId{{0xEE, n}};
  link.from = from;
  link.to = to;
  link.type = static_cast<uint8_t>(type);
  return link;
}

// The record is held as a deletion marker.
bool deleted(PimStore& store, const RecordId& id) {
  std::vector<uint8_t> bytes(store.recordSize(id));
  return bytes.size() > 7 && store.readRecord(id, bytes.data()) && (bytes[7] & pim::kFlagDeleted) != 0;
}

}  // namespace

// A file takes nothing, so links in a cycle can't recurse without end. B stays,
// with no live link, for the hub's sweep.
TEST(Projects, FileNotesAttachedToEachOtherDelete) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item a = withRoles("A", pim::kRoleFile | pim::kRoleNote);
  Item b = withRoles("B", pim::kRoleFile | pim::kRoleNote);
  ASSERT_TRUE(store.createItem(a));
  ASSERT_TRUE(store.createItem(b));
  EXPECT_FALSE(store.attachFile(a.id, b.id));  // a file that is also a note is refused
  const pim::Link ab = linkOf(1, a.id, b.id, LinkType::AttachmentOf);
  const pim::Link ba = linkOf(2, b.id, a.id, LinkType::AttachmentOf);
  receiveLinks(d, store, {ab, ba});
  ASSERT_TRUE(store.deleteItem(a.id));
  for (const RecordId& id : {a.id, ab.id, ba.id}) EXPECT_TRUE(deleted(store, id)) << hex(id);
  EXPECT_FALSE(deleted(store, b.id));
}

TEST(Projects, AFileNoteAttachedToItselfDeletes) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item a = withRoles("A", pim::kRoleFile | pim::kRoleNote);
  ASSERT_TRUE(store.createItem(a));
  EXPECT_FALSE(store.attachFile(a.id, a.id));
  const pim::Link self = linkOf(1, a.id, a.id, LinkType::AttachmentOf);
  receiveLinks(d, store, {self});
  ASSERT_TRUE(store.deleteItem(a.id));
  EXPECT_TRUE(deleted(store, a.id));
  EXPECT_TRUE(deleted(store, self.id));
}

TEST(Projects, OccurrenceCyclesDelete) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item a = withRoles("A", pim::kRoleEvent);
  a.allDay = true;
  a.startDate = 20270104;
  Item b = a;
  b.title = "B";
  Item c = a;
  c.title = "C";
  for (Item* i : {&a, &b, &c}) ASSERT_TRUE(store.createItem(*i));
  const pim::Link ab = linkOf(1, a.id, b.id, LinkType::OccurrenceOf);
  const pim::Link ba = linkOf(2, b.id, a.id, LinkType::OccurrenceOf);
  const pim::Link cc = linkOf(3, c.id, c.id, LinkType::OccurrenceOf);
  receiveLinks(d, store, {ab, ba, cc});
  ASSERT_TRUE(store.deleteItem(a.id));
  for (const RecordId& id : {a.id, b.id, ab.id, ba.id}) EXPECT_TRUE(deleted(store, id)) << hex(id);
  ASSERT_TRUE(store.deleteItem(c.id));
  EXPECT_TRUE(deleted(store, c.id));
  EXPECT_TRUE(deleted(store, cc.id));
}

// A series takes its changed occurrence, which still takes its file.
TEST(Projects, ASeriesTakesItsChangedOccurrencesFiles) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item series = withRoles("Series", pim::kRoleEvent);
  series.allDay = true;
  series.startDate = 20270104;
  series.repeatRule = "FREQ=WEEKLY";
  Item occurrence = withRoles("Changed", pim::kRoleEvent | pim::kRoleNote);
  occurrence.allDay = true;
  occurrence.startDate = 20270112;
  Item file = withRoles("photo.jpg", pim::kRoleFile);
  for (Item* i : {&series, &occurrence, &file}) ASSERT_TRUE(store.createItem(*i));
  const pim::Link of = linkOf(1, occurrence.id, series.id, LinkType::OccurrenceOf);
  const pim::Link attached = linkOf(2, file.id, occurrence.id, LinkType::AttachmentOf);
  receiveLinks(d, store, {of, attached});
  ASSERT_TRUE(store.deleteItem(series.id));
  for (const RecordId& id : {series.id, occurrence.id, file.id, of.id, attached.id}) {
    EXPECT_TRUE(deleted(store, id)) << hex(id);
  }
  std::vector<uint8_t> bytes(store.recordSize(file.id));
  ASSERT_TRUE(store.readRecord(file.id, bytes.data()));
  Entry marker;
  ASSERT_EQ(pim::decodeEntry(bytes.data(), bytes.size(), marker), pim::DecodeResult::Ok);
  const auto label = std::find_if(marker.fields.begin(), marker.fields.end(),
                                  [](const pim::Field& f) { return f.tag == pim::kDeletedWithTag; });
  ASSERT_NE(label, marker.fields.end());
  EXPECT_EQ(label->value, std::vector<uint8_t>(occurrence.id.begin(), occurrence.id.end()));
}

namespace {

Item projectDue(const char* title, uint32_t target) {
  Item p = withRoles(title, pim::kRoleProject);
  if (target != 0) p.projectTarget = target;
  return p;
}

std::vector<std::string> markerTitles(PimStore& store, uint32_t from, uint32_t to) {
  std::vector<std::string> out;
  for (const PimStore::TargetMarker& m : store.targetsBetween(from, to)) {
    out.push_back(std::to_string(m.date) + " " + store.summary(m.project)->title.c_str());
  }
  std::sort(out.begin(), out.end());  // the query gives no order
  return out;
}

}  // namespace

// A project keeps its target date in the summary's due date slot (design
// D10); no task query reads it as a task.
TEST(Projects, AProjectIsNeverReadAsATask) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  constexpr uint32_t kDue = 20270129;
  Item open = projectDue("Bathroom", kDue);
  Item shed = projectDue("Shed", kDue);
  Item undated = projectDue("Garden", 0);
  Item task = withRoles("Order tiles", pim::kRoleTask);
  task.dueDate = kDue;
  for (Item* i : {&open, &shed, &undated, &task}) ASSERT_TRUE(store.createItem(*i));

  const pim::ItemSummary* o = store.summary(open.id);
  EXPECT_EQ(o->targetDate(), kDue);
  EXPECT_EQ(o->taskDueDate(), 0u);
  EXPECT_FALSE(o->isTask());
  EXPECT_FALSE(store.summary(shed.id)->is(pim::ItemSummary::kDone));  // D18: a project is never done
  EXPECT_EQ(store.summary(task.id)->targetDate(), 0u);

  EXPECT_EQ(sortedHex(store.tasksDueOn(kDue)), sortedHex({task.id}));
  for (uint32_t today : {kDue, 20270205u}) {
    pim::PVector<RecordId> due;
    for (const PimStore::DueTask& t : store.tasksDueBetween(20270101, 20270228, today)) due.push_back(t.task);
    for (const RecordId& id : due) EXPECT_EQ(id, task.id);
    EXPECT_FALSE(due.empty());
  }
  EXPECT_TRUE(store.repeatingTasksDue(kDue).empty());
  // A project is never a completed task.
  EXPECT_TRUE(store.itemsByTime(PimStore::kCompletedTime, 0, INT64_MAX, false).empty());

  // A project that is also a task (the format allows it) is read as the task.
  Item both = projectDue("Both", 20270301);
  both.roles |= pim::kRoleTask;
  both.dueDate = kDue;
  ASSERT_TRUE(store.createItem(both));
  EXPECT_EQ(store.summary(both.id)->taskDueDate(), kDue);
  EXPECT_EQ(store.summary(both.id)->targetDate(), 0u);
}

// D18: the retired status, priority and finished tags are dropped on
// reading; the project's next write leaves them and their stamps out, and
// its summary is never Done.
TEST(Projects, RetiredProjectFieldsAreDropped) {
  StoreCase c;
  PimStore& store = *c.f.store;
  const RecordId kitchen = idFrom("d57b1495dc68178ee90d611c8ba5defa");
  const auto has = [&c, &kitchen](const uint16_t tag) {
    const std::vector<uint8_t> e = c.f.record(kitchen);
    pim::FieldReader reader(e.data(), static_cast<uint32_t>(e.size()));
    pim::FieldRef ref;
    while (reader.next(ref)) {
      if (ref.tag == tag) return true;
    }
    return false;
  };
  ASSERT_TRUE(has(1280));  // held as received until written
  EXPECT_FALSE(store.summary(kitchen)->is(pim::ItemSummary::kDone));
  Item item = fetch(store, kitchen);
  EXPECT_TRUE(item.unknown.empty());
  item.title = "Kitchen refit";
  ASSERT_TRUE(store.saveItem(item));
  for (const uint16_t tag : {1280, 1281, 1284}) EXPECT_FALSE(has(tag)) << tag;
  const std::vector<uint8_t> e = c.f.record(kitchen);
  pim::EntryHeader header;
  ASSERT_EQ(pim::checkEntry(e.data(), e.size(), header), pim::DecodeResult::Ok);
  pim::Stamps stamps;
  ASSERT_TRUE(pim::readStamps(e.data(), header, stamps));
  for (const pim::Stamps::FieldStamp& f : stamps.fields) EXPECT_FALSE(pim::retiredItemTag(f.tag)) << f.tag;
  EXPECT_EQ(fetch(store, kitchen).projectTarget.value_or(0), 20270601u);
}

// D18: a retired tag listed in the stamps with its own version (written by a
// copy that changed the status) goes with its stamp on the next save.
TEST(Projects, RetiredFieldStampsAreDropped) {
  const Json doc = loadJson("store.json");
  const RecordId kitchen = idFrom("d57b1495dc68178ee90d611c8ba5defa");
  std::vector<std::vector<uint8_t>> entries = entriesOf(doc["store"]);
  bool replaced = false;
  for (std::vector<uint8_t>& e : entries) {
    if (idOf(e) != kitchen) continue;
    Entry entry;
    ASSERT_EQ(pim::decodeEntry(e.data(), e.size(), entry), pim::DecodeResult::Ok);
    pim::Stamps stamps;
    stamps.base = entry.version - 10;
    stamps.body = pim::BodyStamp{stamps.base, entry.origin, 0, 0};
    stamps.fields.push_back({1280, entry.version});
    stamps.fields.push_back({1281, entry.version});
    pim::writeStamps(entry, stamps);
    std::vector<uint8_t> bytes;
    ASSERT_TRUE(pim::encodeEntry(entry, bytes));
    e = bytes;
    replaced = true;
  }
  ASSERT_TRUE(replaced);
  FixtureStore f{kDev, entries, kT0 + 3600 * 1000};
  const auto stampedTags = [&f, &kitchen] {
    const std::vector<uint8_t> e = f.record(kitchen);
    pim::EntryHeader header;
    EXPECT_EQ(pim::checkEntry(e.data(), e.size(), header), pim::DecodeResult::Ok);
    pim::Stamps stamps;
    EXPECT_TRUE(pim::readStamps(e.data(), header, stamps));
    std::vector<int> tags;
    for (const pim::Stamps::FieldStamp& s : stamps.fields) tags.push_back(s.tag);
    return tags;
  };
  const std::vector<int> before = stampedTags();
  ASSERT_TRUE(std::find(before.begin(), before.end(), 1280) != before.end());  // held as received
  Item item = fetch(*f.store, kitchen);
  item.title = "Kitchen refit";
  ASSERT_TRUE(f.store->saveItem(item));
  for (const int tag : stampedTags()) EXPECT_FALSE(pim::retiredItemTag(static_cast<uint16_t>(tag))) << tag;
}

TEST(Projects, TargetMarkersInADateRange) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item bathroom = projectDue("Bathroom", 20270129);
  Item attic = projectDue("Attic", 20270129);
  Item kitchen = projectDue("Kitchen", 20270110);
  Item shed = projectDue("Shed", 20270115);
  Item trashed = projectDue("Porch", 20270116);
  Item secret = projectDue("Surprise party", 20270120);
  secret.isPrivate = true;
  Item later = projectDue("Loft", 20270301);
  Item undated = projectDue("Garden", 0);
  Item task = withRoles("Order tiles", pim::kRoleTask);
  task.dueDate = 20270112;
  for (Item* i : {&bathroom, &attic, &kitchen, &shed, &trashed, &secret, &later, &undated, &task}) {
    ASSERT_TRUE(store.createItem(*i));
  }
  ASSERT_TRUE(store.trashItem(trashed.id));

  using V = std::vector<std::string>;
  // D18: every project with a target date is marked.
  EXPECT_EQ(markerTitles(store, 20270101, 20270131),
            (V{"20270110 Kitchen", "20270115 Shed", "20270129 Attic", "20270129 Bathroom"}));
  EXPECT_EQ(markerTitles(store, 20270129, 20270129), (V{"20270129 Attic", "20270129 Bathroom"}));
  EXPECT_TRUE(markerTitles(store, 20270130, 20270228).empty());
  EXPECT_TRUE(markerTitles(store, 20270131, 20270101).empty());  // an empty range
  EXPECT_TRUE(markerTitles(store, 0, 20270131).empty());
  store.setPrivateShown(true);
  EXPECT_EQ(markerTitles(store, 20270120, 20270120), (V{"20270120 Surprise party"}));
  store.setPrivateShown(false);

  // A moved target date moves the marker.
  Item moved = fetch(store, bathroom.id);
  moved.projectTarget = 20270205;
  ASSERT_TRUE(store.saveItem(moved));
  EXPECT_EQ(markerTitles(store, 20270129, 20270205), (V{"20270129 Attic", "20270205 Bathroom"}));
}

TEST(Projects, StoreFixtureTargetMarkers) {
  StoreCase c;
  EXPECT_EQ(markerTitles(*c.f.store, 20261201, 20271231),
            (std::vector<std::string>{"20261222 Bathroom renovation", "20270301 Garden", "20270601 Kitchen"}));
}

TEST(Projects, SearchLeavesOutFiles) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item note = withRoles("Quote notes", pim::kRoleNote);
  Item file = withRoles("Quote", pim::kRoleFile);
  Item fileNote = withRoles("Quote copy", pim::kRoleFile | pim::kRoleNote);
  for (Item* i : {&note, &file, &fileNote}) ASSERT_TRUE(store.createItem(*i));
  const pim::PVector<PimStore::SearchHit> hits = store.search(pim::PString("quote"));
  ASSERT_EQ(hits.size(), 1u);
  EXPECT_EQ(hits[0].item, note.id);
}

namespace {

// The fields of an entry, stamps left out (a restore stamps afresh).
std::vector<std::pair<uint16_t, std::string>> fieldsBut(const std::vector<uint8_t>& e) {
  std::vector<std::pair<uint16_t, std::string>> out;
  pim::FieldReader reader(e.data(), static_cast<uint32_t>(e.size()));
  pim::FieldRef ref;
  while (reader.next(ref)) {
    if (ref.tag != pim::kStampsTag) out.emplace_back(ref.tag, hex(e.data() + ref.offset, ref.length));
  }
  return out;
}

}  // namespace

// File items and their links pass through untouched (design D7): received,
// compacted, restored from a backup and sent back.
TEST(Projects, FilesAndTheirLinksPassThrough) {
  const Json doc = loadJson("store.json");
  std::vector<std::vector<uint8_t>> held;
  std::vector<std::vector<uint8_t>> received;
  for (const std::vector<uint8_t>& e : entriesOf(doc["store"])) {
    pim::EntryHeader header;
    ASSERT_EQ(pim::checkEntry(e.data(), e.size(), header), pim::DecodeResult::Ok);
    bool passes = false;
    if (header.type == pim::kTypeItem) {
      Item item;
      EXPECT_EQ(pim::decodeItem(e.data(), header, true, item), 0u);
      passes = item.has(pim::kRoleFile);
    } else if (header.type == pim::kTypeLink) {
      pim::Link link;
      pim::decodeLink(e.data(), header, link);
      passes = link.type == static_cast<uint8_t>(LinkType::AttachmentOf);
    }
    (passes ? received : held).push_back(e);
  }
  ASSERT_EQ(received.size(), 5u);  // two files, three type 6 links
  FixtureStore f(kDev, held, kT0 + 3600 * 1000);
  const std::vector<uint8_t> batch = joined(received);
  pim::KnowledgeVector vector;
  ASSERT_EQ(f.store->applyBatch(batch.data(), batch.size(), kT0 + 3600 * 1000, {1, 13}, vector),
            PimStore::ApplyStatus::Ok);
  for (const std::vector<uint8_t>& e : received) {
    const std::vector<uint8_t> got = f.record(idOf(e));
    EXPECT_EQ(hex(got.data(), got.size()), hex(e.data(), e.size()));
  }
  ASSERT_TRUE(f.store->compactNow());
  for (const std::vector<uint8_t>& e : received) {
    const std::vector<uint8_t> got = f.record(idOf(e));
    EXPECT_EQ(hex(got.data(), got.size()), hex(e.data(), e.size()));
  }

  ASSERT_TRUE(f.store->backupNow(20270101, 12 * 3600));
  const pim::PVector<pim::PString> names = f.store->backups();
  ASSERT_EQ(names.size(), 1u);
  ASSERT_EQ(f.store->restoreBackup(names[0], 20270102, 12 * 3600), PimStore::RestoreStatus::Done);
  const pim::PVector<RecordId> sent = f.store->idsToSend(pim::KnowledgeVector{}, {1}, {1});
  for (const std::vector<uint8_t>& e : received) {
    const RecordId id = idOf(e);
    EXPECT_TRUE(std::find(sent.begin(), sent.end(), id) != sent.end()) << hex(id);
    const std::vector<uint8_t> got = f.record(id);
    EXPECT_EQ(fieldsBut(got), fieldsBut(e)) << hex(id);
  }
}

namespace {

std::string occurrenceText(const PimStore::Occurrence& o) {
  return hex(o.item) + " " + std::to_string(o.date) + "-" + std::to_string(o.endDate) + " " +
         std::to_string(o.startTime) + "-" + std::to_string(o.endTime) + (o.repeating ? " r " : " s ") + hex(o.series) +
         " " + std::to_string(o.eventDate);
}

bool collect(const PimStore::Occurrence& o, void* context) {
  static_cast<std::vector<std::string>*>(context)->push_back(occurrenceText(o));
  return true;
}

// The series a changed occurrence replaces a date of, if it still exists.
bool hasSeries(PimStore& store, const RecordId& id) {
  for (const PimStore::LinkView& link : store.linksOf(id)) {
    if (link.type == LinkType::OccurrenceOf && link.outgoing && store.summary(link.other) != nullptr) return true;
  }
  return false;
}

RecordId moveOccurrence(PimStore& store, const RecordId& series, uint32_t date, uint32_t to) {
  Item moved;
  EXPECT_TRUE(store.occurrenceTemplate(series, date, moved));
  moved.startDate = to;
  moved.endDate = to;
  EXPECT_TRUE(store.changeOccurrence(series, date, moved));
  return moved.id;
}

}  // namespace

// visitOccurrences() over every event a list would start from gives what
// eventOccurrences() gives (design D9: one set of rules for every view).
TEST(Projects, VisitOccurrencesMatchesEventOccurrences) {
  Device d;
  Device::Session s(d);
  PimStore& store = s.store;
  Item weekly = withRoles("Site meeting", pim::kRoleEvent);
  weekly.startDate = 20270104;  // Mondays
  weekly.startTime = 9 * 60;
  weekly.endTime = 10 * 60;
  weekly.repeatRule = "FREQ=WEEKLY";
  weekly.excludedDates.push_back(20270111);
  ASSERT_TRUE(store.createItem(weekly));
  moveOccurrence(store, weekly.id, 20270118, 20270119);
  ASSERT_TRUE(store.trashItem(moveOccurrence(store, weekly.id, 20270125, 20270126)));
  Item hidden = fetch(store, moveOccurrence(store, weekly.id, 20270201, 20270202));
  hidden.isPrivate = true;
  ASSERT_TRUE(store.saveItem(hidden));
  // A changed occurrence given a rule of its own.
  Item own = fetch(store, moveOccurrence(store, weekly.id, 20270208, 20270209));
  own.repeatRule = "FREQ=DAILY;UNTIL=20270212";
  ASSERT_TRUE(store.saveItem(own));
  ASSERT_TRUE(store.hasRepeat(own.id));
  Item daily = withRoles("Skip hire", pim::kRoleEvent);
  daily.allDay = true;
  daily.startDate = 20270101;
  daily.endDate = 20270102;
  daily.repeatRule = "FREQ=WEEKLY";
  ASSERT_TRUE(store.createItem(daily));
  Item gone = daily;
  gone.id = RecordId{};
  gone.title = "Trashed series";
  ASSERT_TRUE(store.createItem(gone));
  moveOccurrence(store, gone.id, 20270108, 20270109);
  ASSERT_TRUE(store.trashItem(gone.id));
  Item single = withRoles("Survey", pim::kRoleEvent);
  single.allDay = true;
  single.startDate = 20270120;
  ASSERT_TRUE(store.createItem(single));

  for (const bool shown : {false, true}) {
    store.setPrivateShown(shown);
    std::vector<std::string> want;
    for (const PimStore::Occurrence& o : store.eventOccurrences(20270101, 20270228)) want.push_back(occurrenceText(o));
    std::vector<std::string> got;
    store.forEachItem([&](const pim::ItemSummary& item) {
      if (!item.has(pim::kRoleEvent) || (hasSeries(store, item.id) && !store.hasRepeat(item.id))) return;
      store.visitOccurrences(item.id, 20270101, 20270228, collect, &got);
    });
    std::sort(want.begin(), want.end());
    std::sort(got.begin(), got.end());
    EXPECT_EQ(got, want) << "private shown: " << shown;
    EXPECT_FALSE(want.empty());
  }
}
