// The store's side of hub-sync (tasks 2.1-2.8): field stamps, labelled
// markers, export, apply, the sync file, marker removal, the ID list, Reset
// sync identity, the area 13 PIN and the streamed restore. Shared cases come
// from test/pim_fixtures/sync/ (see its README).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>

#include "FixtureJson.h"
#include "StoreFixture.h"

using fixture::Json;
using pim::CopyId;
using pim::Entry;
using pim::EntryHeader;
using pim::KnowledgeVector;
using pim::Stamps;

namespace {

const std::string kDir = PIM_FIXTURES_DIR;
constexpr int64_t kT0 = 1798113600000;  // 2026-12-24T12:00:00Z, the fixtures' time 0
constexpr uint32_t kNoon = 12 * 60 * 60;
const char* const kLog = "/CrossPDA/records-1.log";

Json loadJson(const std::string& name) {
  std::ifstream in(kDir + "/sync/" + name, std::ios::binary);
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

// A copy ID as the fixtures write it: its 8 stored bytes.
CopyId copyOf(const std::string& text) {
  const std::vector<uint8_t> b = unhex(text);
  CopyId c = 0;
  for (int i = 7; i >= 0; --i) c = c << 8 | b[i];
  return c;
}

const CopyId kDev = copyOf("1122334455667788");
const CopyId kHub = copyOf("99aabbccddeeff00");
const CopyId kPhone = copyOf("5566778899aabbcc");
// The settings areas that sync in milestone 1 (record format).
const pim::PVector<uint8_t> kAreas = {1, 13};

uint64_t version(int seconds, int counter = 0) { return static_cast<uint64_t>(kT0 + seconds * 1000LL) << 16 | counter; }

RecordId idOf(const std::vector<uint8_t>& entry) {
  RecordId id;
  std::copy(entry.begin() + 8, entry.begin() + 24, id.begin());
  return id;
}

pim::Field field(uint16_t tag, std::vector<uint8_t> value) {
  pim::Field f;
  f.tag = tag;
  f.value = std::move(value);
  return f;
}

std::vector<uint8_t> encode(const Entry& e) {
  std::vector<uint8_t> out;
  EXPECT_TRUE(pim::encodeEntry(e, out));
  return out;
}

// A log (or, at generation 0 with `complete`, a backup) written by `copy`.
std::vector<uint8_t> logWith(CopyId copy, uint32_t generation, const std::vector<std::vector<uint8_t>>& entries,
                             bool complete) {
  Entry h;
  h.type = 0x01;
  h.origin = copy;
  h.version = 1;
  h.fields.push_back(field(1, {1, 0}));
  h.fields.push_back(field(2, {static_cast<uint8_t>(generation), 0, 0, 0}));
  std::vector<uint8_t> out = encode(h);
  for (const auto& e : entries) out.insert(out.end(), e.begin(), e.end());
  if (complete) {
    Entry m;
    m.type = 0x02;
    m.origin = copy;
    m.version = 2;
    const uint32_t n = static_cast<uint32_t>(entries.size());
    const uint32_t crc = pim::crc32(out.data(), out.size());
    m.fields.push_back(field(1, {static_cast<uint8_t>(n), static_cast<uint8_t>(n >> 8), 0, 0}));
    m.fields.push_back(field(2, {static_cast<uint8_t>(crc), static_cast<uint8_t>(crc >> 8),
                                 static_cast<uint8_t>(crc >> 16), static_cast<uint8_t>(crc >> 24)}));
    const std::vector<uint8_t> marker = encode(m);
    out.insert(out.end(), marker.begin(), marker.end());
  }
  return out;
}

std::vector<std::vector<uint8_t>> entriesOf(const Json& list) {
  std::vector<std::vector<uint8_t>> out;
  for (const Json& e : list.items) out.push_back(unhex(e.has("hex") ? e["hex"].text : e.text));
  return out;
}

std::vector<uint8_t> joined(const std::vector<std::vector<uint8_t>>& entries) {
  std::vector<uint8_t> out;
  for (const auto& e : entries) out.insert(out.end(), e.begin(), e.end());
  return out;
}

KnowledgeVector vectorOf(const Json& list) {
  KnowledgeVector v;
  for (const Json& e : list.items)
    pim::vectorRaise(v, copyOf(e["copyId"].text), static_cast<uint64_t>(e["version"].number));
  return v;
}

pim::PVector<uint8_t> areasOf(const Json& list) {
  pim::PVector<uint8_t> out;
  for (const Json& a : list.items) out.push_back(static_cast<uint8_t>(a.number));
  return out;
}

// A device store holding fixture entries, as the device `kDev`.
struct FixtureDevice {
  MemoryFileSystem card;
  SetClock clock;
  SeededRandom random;
  std::unique_ptr<PimStore> store;

  explicit FixtureDevice(const std::vector<std::vector<uint8_t>>& entries, int64_t now = kT0 + 3600 * 1000) {
    clock.now = now;
    EXPECT_TRUE(card.makeDirs("/CrossPDA/backups"));
    card.putFile(kLog, logWith(kDev, 1, entries, false));
    reopen();
  }
  void reopen() {
    store.reset();
    store = std::make_unique<PimStore>(card, clock, random);
    EXPECT_NE(store->open().log.status, pim::Log::OpenStatus::Failed);
  }
  std::vector<uint8_t> record(const RecordId& id) const {
    std::vector<uint8_t> bytes(store->recordSize(id));
    if (!bytes.empty()) EXPECT_TRUE(store->readRecord(id, bytes.data()));
    return bytes;
  }
};

EntryHeader headerOf(const std::vector<uint8_t>& entry) {
  EntryHeader h;
  EXPECT_EQ(pim::checkEntry(entry.data(), entry.size(), h), pim::DecodeResult::Ok);
  return h;
}

Stamps stampsOf(const std::vector<uint8_t>& entry, bool* valid = nullptr) {
  Stamps s;
  const bool ok = pim::readStamps(entry.data(), headerOf(entry), s);
  if (valid != nullptr) *valid = ok;
  return s;
}

std::vector<uint8_t> stored(PimStore& store, const RecordId& id) {
  std::vector<uint8_t> bytes(store.recordSize(id));
  if (!bytes.empty()) EXPECT_TRUE(store.readRecord(id, bytes.data()));
  return bytes;
}

// The fields of an entry, without its stamps, as (tag, hex) pairs.
std::vector<std::pair<uint16_t, std::string>> fieldsOf(const std::vector<uint8_t>& entry, bool withStamps = false) {
  std::vector<std::pair<uint16_t, std::string>> out;
  pim::FieldReader reader(entry.data(), static_cast<uint32_t>(entry.size()));
  pim::FieldRef ref;
  while (reader.next(ref)) {
    if (ref.tag != pim::kStampsTag || withStamps) out.emplace_back(ref.tag, hex(entry.data() + ref.offset, ref.length));
  }
  return out;
}

RecordId addNote(PimStore& store, const char* title, const char* body = "") {
  Item item = withRoles(title, pim::kRoleNote);
  item.body = body;
  EXPECT_TRUE(store.createItem(item));
  return item.id;
}

}  // namespace

// --- 2.1 Field stamps ---

TEST(Stamps, NewRecordWritesOnlyTheHeader) {
  Device d;
  Device::Session s(d);
  const RecordId id = addNote(s.store, "Fence", "Posts");
  const std::vector<uint8_t> entry = stored(s.store, id);
  bool valid = false;
  const Stamps st = stampsOf(entry, &valid);
  ASSERT_TRUE(valid);
  EXPECT_EQ(st.base, headerOf(entry).version);
  EXPECT_TRUE(st.fields.empty());
  EXPECT_EQ(st.body.origin, s.store.copyId());
  for (const auto& f : fieldsOf(entry, true)) {
    if (f.first == pim::kStampsTag) EXPECT_EQ(f.second.size(), 32u);  // 16 bytes
  }
}

TEST(Stamps, OnlyChangedFieldsGetTheNewVersion) {
  Device d;
  Device::Session s(d);
  const RecordId id = addNote(s.store, "Fence", "Posts");
  const uint64_t created = headerOf(stored(s.store, id)).version;
  Item edit = fetch(s.store, id);
  edit.title = "Fence, north";
  ASSERT_TRUE(s.store.saveItem(edit));
  std::vector<uint8_t> entry = stored(s.store, id);
  const uint64_t second = headerOf(entry).version;
  Stamps st = stampsOf(entry);
  EXPECT_EQ(st.base, created);
  EXPECT_EQ(st.of(1), second);  // the title
  EXPECT_EQ(st.body.version, created);
  for (const auto& f : st.fields) EXPECT_EQ(f.version, second) << f.tag;  // title and changed time only
  EXPECT_LE(st.fields.size(), 2u);

  // A body edit on the copy that wrote the body keeps based-on as it was.
  edit = fetch(s.store, id);
  edit.body = "Posts every 2 m";
  ASSERT_TRUE(s.store.saveItem(edit));
  entry = stored(s.store, id);
  st = stampsOf(entry);
  EXPECT_EQ(st.body.version, headerOf(entry).version);
  EXPECT_EQ(st.body.origin, s.store.copyId());
  EXPECT_EQ(st.body.basedVersion, 0u);
  EXPECT_EQ(st.of(1), second);  // unchanged since
  // Stamps are the store's: they never reach Item::unknown.
  EXPECT_TRUE(fetch(s.store, id).unknown.empty());
}

// A body edit of text another copy wrote is based on that copy's stamp, and
// a received record keeps its stamps exactly.
TEST(Stamps, EditingAnotherCopysTextIsBasedOnIt) {
  FixtureDevice f({});
  Entry hubItem;
  hubItem.type = pim::kTypeItem;
  hubItem.id = RecordId{1, 2, 3};
  hubItem.origin = kHub;
  hubItem.version = version(10);
  hubItem.fields.push_back(field(1, {'T'}));
  hubItem.fields.push_back(field(2, {'H', 'u', 'b'}));
  hubItem.fields.push_back(field(5, {1}));
  pim::stampEntry(hubItem, nullptr, nullptr);
  const std::vector<uint8_t> bytes = encode(hubItem);
  KnowledgeVector v;
  ASSERT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v), PimStore::ApplyStatus::Ok);
  EXPECT_EQ(f.record(hubItem.id), bytes);
  Item edit = fetch(*f.store, hubItem.id);
  edit.body = "Hub, and mine";
  ASSERT_TRUE(f.store->saveItem(edit));
  const std::vector<uint8_t> entry = f.record(hubItem.id);
  const Stamps st = stampsOf(entry);
  EXPECT_EQ(st.base, version(10));
  EXPECT_EQ(st.body.origin, kDev);
  EXPECT_EQ(st.body.basedVersion, version(10));
  EXPECT_EQ(st.body.basedOrigin, kHub);
  EXPECT_EQ(st.of(1), version(10));  // the title kept its stamp
}

// Stamps written back by older firmware are stale: every field counts as
// stamped at the entry's version.
TEST(Stamps, StaleStampsCountAsAbsent) {
  const Json doc = loadJson("merge/stale-stamps.json");
  std::vector<uint8_t> staleEntry;
  for (const auto& e : entriesOf(doc["batches"].items[0])) {
    bool valid = true;
    stampsOf(e, &valid);
    if (!valid) staleEntry = e;
  }
  ASSERT_FALSE(staleEntry.empty());
  FixtureDevice f({staleEntry});
  const RecordId id = idOf(staleEntry);
  const uint64_t at = headerOf(staleEntry).version;
  Item edit = fetch(*f.store, id);
  edit.title += " again";
  ASSERT_TRUE(f.store->saveItem(edit));
  const Stamps st = stampsOf(f.record(id));
  EXPECT_EQ(st.base, at);
  EXPECT_EQ(st.body.origin, headerOf(staleEntry).origin);
  EXPECT_GT(st.of(1), at);
}

TEST(Stamps, SettingsAreStampedButReadWithout) {
  Device d;
  Device::Session s(d);
  pim::PVector<pim::RawField> fields(2);
  fields[0].tag = 1;
  fields[0].value = {1};
  fields[1].tag = 2;
  fields[1].value = {2};
  ASSERT_TRUE(s.store.writeSettings(8, fields));
  const uint64_t first = headerOf(stored(s.store, pim::settingsId(8))).version;
  fields[1].value = {3};
  ASSERT_TRUE(s.store.writeSettings(8, fields));
  const std::vector<uint8_t> entry = stored(s.store, pim::settingsId(8));
  const Stamps st = stampsOf(entry);
  EXPECT_EQ(st.base, first);
  ASSERT_EQ(st.fields.size(), 1u);
  EXPECT_EQ(st.fields[0].tag, 2);  // a settings tag 2 is not a body
  EXPECT_EQ(st.fields[0].version, headerOf(entry).version);
  pim::PVector<pim::RawField> back;
  ASSERT_TRUE(s.store.readSettings(8, back));
  ASSERT_EQ(back.size(), 2u);
  for (const pim::RawField& f : back) EXPECT_NE(f.tag, pim::kStampsTag);
}

// design D8: deleteItem labels the markers of what it takes with it; the
// item's own marker and a user's unlink carry no label.
TEST(Stamps, DeleteItemWritesLabelledMarkers) {
  Device d;
  Device::Session s(d);
  Item series = withRoles("Training", pim::kRoleEvent);
  series.startDate = 20270102;
  series.startTime = 13 * 60;
  series.repeatRule = "FREQ=WEEKLY;BYDAY=SA";
  ASSERT_TRUE(s.store.createItem(series));
  Item changed;
  ASSERT_TRUE(s.store.occurrenceTemplate(series.id, 20270116, changed));
  changed.startTime = 15 * 60;
  ASSERT_TRUE(s.store.changeOccurrence(series.id, 20270116, changed));
  const RecordId note = addNote(s.store, "Kit list");
  const RecordId other = addNote(s.store, "Other");
  ASSERT_TRUE(s.store.attach(changed.id, note));
  ASSERT_TRUE(s.store.attach(series.id, other));
  RecordId occurrenceLink{}, noteLink{}, otherLink{};
  for (const auto& l : s.store.linksOf(changed.id)) {
    if (l.type == pim::LinkType::OccurrenceOf) occurrenceLink = l.link;
    if (l.other == note) noteLink = l.link;
  }
  for (const auto& l : s.store.linksOf(series.id)) {
    if (l.other == other) otherLink = l.link;
  }
  const std::vector<uint8_t> occurrenceBefore = stored(s.store, changed.id);
  const std::vector<uint8_t> noteLinkBefore = stored(s.store, noteLink);
  ASSERT_TRUE(s.store.deleteItem(series.id));

  auto label = [&](const RecordId& id) {
    const std::vector<uint8_t> entry = stored(s.store, id);
    EXPECT_EQ(headerOf(entry).flags, pim::kFlagDeleted);
    auto fields = fieldsOf(entry, true);
    std::string text;
    if (!fields.empty() && fields.back().first == pim::kDeletedWithTag) text = fields.back().second;
    return text;
  };
  const std::string seriesHex = hex(series.id.data(), 16);
  const std::string changedHex = hex(changed.id.data(), 16);
  EXPECT_EQ(label(changed.id), seriesHex);
  EXPECT_EQ(label(occurrenceLink), changedHex);  // an occurrence's own links name it
  EXPECT_EQ(label(noteLink), changedHex);
  EXPECT_EQ(label(otherLink), seriesHex);
  EXPECT_TRUE(fieldsOf(stored(s.store, series.id), true).empty());
  // The kept fields are the record's last ones, stamps included.
  auto kept = fieldsOf(stored(s.store, changed.id), true);
  kept.pop_back();
  EXPECT_EQ(kept, fieldsOf(occurrenceBefore, true));
  kept = fieldsOf(stored(s.store, noteLink), true);
  kept.pop_back();
  EXPECT_EQ(kept, fieldsOf(noteLinkBefore, true));

  // A user's unlink is not labelled.
  const RecordId a = addNote(s.store, "A");
  ASSERT_TRUE(s.store.attach(a, note));
  const RecordId link = s.store.linksOf(a)[0].link;
  ASSERT_TRUE(s.store.removeLink(link));
  EXPECT_TRUE(fieldsOf(stored(s.store, link), true).empty());
  // Still deletion markers to the store.
  Device::Session again(d);
  EXPECT_EQ(again.store.summary(changed.id), nullptr);
  EXPECT_TRUE(again.store.linksOf(note).empty());
}

// --- 2.4 Export ---

TEST(SyncFixtures, Export) {
  for (const char* name : {"records-above-vector", "settings-areas"}) {
    SCOPED_TRACE(name);
    const Json doc = loadJson(std::string("export/") + name + ".json");
    FixtureDevice f(entriesOf(doc["store"]));
    const pim::PVector<RecordId> ids = f.store->idsToSend(vectorOf(doc["receiverVector"]), areasOf(doc["sharedAreas"]),
                                                          areasOf(doc["previousSharedAreas"]));
    const auto expected = entriesOf(doc["expectSend"]);
    ASSERT_EQ(ids.size(), expected.size());
    for (size_t i = 0; i < ids.size(); ++i) EXPECT_EQ(f.record(ids[i]), expected[i]) << i;
  }
}

// --- 2.5 Apply ---

TEST(SyncFixtures, ClockAhead) {
  const Json doc = loadJson("clock/cases.json");
  const int64_t trusted = doc["receiverTrustedTime"].number;
  for (const Json& c : doc["cases"].items) {
    SCOPED_TRACE(c["name"].text);
    FixtureDevice f({});
    const auto batch = entriesOf(c["batch"]);
    const std::vector<uint8_t> bytes = joined(batch);
    EXPECT_EQ(PimStore::clockAhead(bytes.data(), bytes.size(), trusted),
              c["expect"]["abort"].kind == Json::Kind::Number);
    KnowledgeVector v;
    const PimStore::ApplyStatus status = f.store->applyBatch(bytes.data(), bytes.size(), trusted, kAreas, v);
    if (c["expect"]["abort"].kind == Json::Kind::Number) {
      EXPECT_EQ(status, PimStore::ApplyStatus::ClockAhead);
      EXPECT_TRUE(v.empty());
      for (const auto& e : batch) EXPECT_EQ(f.store->recordSize(idOf(e)), 0u);
    } else {
      EXPECT_EQ(status, PimStore::ApplyStatus::Ok);
      for (const auto& e : entriesOf(c["expect"]["written"])) EXPECT_EQ(f.record(idOf(e)), e);
    }
  }
}

TEST(Sync, ApplyKeepsEntriesIgnoresOlderAndRaisesTheVector) {
  const Json doc = loadJson("export/records-above-vector.json");
  const auto all = entriesOf(doc["store"]);
  FixtureDevice f({});
  const std::vector<uint8_t> bytes = joined(all);
  KnowledgeVector v;
  ASSERT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v), PimStore::ApplyStatus::Ok);
  // Each winner as received (a relayed one keeps its origin); losers ignored.
  for (const auto& e : entriesOf(doc["expectSend"])) EXPECT_EQ(f.record(idOf(e)), e);
  // The own origin is the clock, not stored; others at their highest.
  EXPECT_EQ(pim::vectorGet(v, kDev), 0u);
  EXPECT_EQ(pim::vectorGet(v, kPhone), version(22));
  ASSERT_EQ(v.size(), 1u);
  EXPECT_GE(f.store->ownVersion(), version(30));
  // The same batch again, or an older entry, writes nothing.
  uint64_t size = 0;
  ASSERT_TRUE(f.card.fileSize(kLog, size));
  ASSERT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v), PimStore::ApplyStatus::Ok);
  uint64_t after = 0;
  ASSERT_TRUE(f.card.fileSize(kLog, after));
  EXPECT_EQ(after, size);
  // A local edit afterwards wins over everything received.
  Item edit = fetch(*f.store, idOf(all[3]));
  edit.title = "Edited here";
  ASSERT_TRUE(f.store->saveItem(edit));
  EXPECT_GT(headerOf(f.record(edit.id)).version, version(30));
  // Kept across a reopen.
  f.reopen();
  EXPECT_EQ(f.store->summary(edit.id)->title, "Edited here");
  EXPECT_EQ(f.store->summary(idOf(all[5])), nullptr);  // the deletion marker
}

TEST(Sync, ApplyRefusesDamagedBatches) {
  FixtureDevice f({});
  const Json doc = loadJson("export/records-above-vector.json");
  std::vector<uint8_t> bytes = joined(entriesOf(doc["store"]));
  bytes[bytes.size() - 1] ^= 1;
  KnowledgeVector v;
  EXPECT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v), PimStore::ApplyStatus::Damaged);
  EXPECT_TRUE(v.empty());
  uint64_t size = 0;
  ASSERT_TRUE(f.card.fileSize(kLog, size));
  EXPECT_EQ(size, logWith(kDev, 1, {}, false).size());
}

TEST(Sync, ApplyThousandItemsInOneBatch) {
  FixtureDevice f({});
  std::vector<uint8_t> bytes;
  for (int i = 0; i < 1000; ++i) {
    Entry e;
    e.type = pim::kTypeItem;
    e.id = RecordId{static_cast<uint8_t>(i), static_cast<uint8_t>(i >> 8), 7};
    e.origin = kHub;
    e.version = version(10, i);
    e.fields.push_back(field(1, {'n'}));
    e.fields.push_back(field(3, {0, 0xc6, 0xc5, 0xa2, 0xa2, 0x01, 0, 0}));  // created
    e.fields.push_back(field(5, {1}));
    pim::stampEntry(e, nullptr, nullptr);
    const auto one = encode(e);
    bytes.insert(bytes.end(), one.begin(), one.end());
  }
  KnowledgeVector v;
  const auto start = std::chrono::steady_clock::now();
  ASSERT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v), PimStore::ApplyStatus::Ok);
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
  RecordProperty("applyMs", static_cast<int>(ms.count()));
  EXPECT_EQ(f.store->itemsWithRole(pim::kRoleNote).size(), 1000u);
  EXPECT_EQ(pim::vectorGet(v, kHub), version(10, 999));
  // The time index was rebuilt: every item's created time is found.
  EXPECT_EQ(f.store->itemsByTime(PimStore::kCreatedTime, 0, INT64_MAX, false).size(), 1000u);
}

TEST(Sync, ReceivedPinChangeHidesPrivateItems) {
  FixtureDevice f({});
  f.store->setPrivateShown(true);
  Entry e;
  e.type = pim::kTypeSettings;
  e.id = pim::settingsId(13);
  e.origin = kHub;
  e.version = version(5);
  e.fields.push_back(field(1, std::vector<uint8_t>(52, 9)));
  pim::stampEntry(e, nullptr, nullptr);
  std::vector<uint8_t> bytes = encode(e);
  KnowledgeVector v;
  PimStore::ApplyReport report;
  ASSERT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v, &report), PimStore::ApplyStatus::Ok);
  EXPECT_TRUE(report.pinChanged);
  EXPECT_TRUE(report.settingsChanged);
  EXPECT_FALSE(f.store->privateShown());
  // Another area changes nothing.
  f.store->setPrivateShown(true);
  e.id = pim::settingsId(1);
  e.version = version(6);
  bytes = encode(e);
  ASSERT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v, &report), PimStore::ApplyStatus::Ok);
  EXPECT_FALSE(report.pinChanged);
  EXPECT_TRUE(report.settingsChanged);
  EXPECT_TRUE(f.store->privateShown());
}

// --- 2.6 Sync file, marker rule, ID list ---

namespace {

pim::Pairing pairing(uint8_t n, CopyId peer) {
  pim::Pairing p;
  p.id = RecordId{n, 0xAA};
  for (uint8_t i = 0; i < 32; ++i) p.key[i] = static_cast<uint8_t>(n + i);
  p.peer = peer;
  p.name = "Desk";
  p.areas = {1, 13};
  p.address = "192.168.1.20:47321";
  p.lastSession = kT0;
  p.peerOwnHighest = version(3);
  return p;
}

}  // namespace

TEST(SyncPeers, SavedPairingsAndVectorReopen) {
  Device d;
  {
    Device::Session s(d);
    pim::SyncPeers& peers = s.store.syncPeers();
    EXPECT_TRUE(peers.pairings().empty());
    pim::Pairing a = pairing(1, kHub);
    pim::vectorRaise(a.peerVector, kHub, version(9));
    ASSERT_TRUE(peers.savePairing(a));
    ASSERT_TRUE(peers.savePairing(pairing(2, kPhone)));
    KnowledgeVector v;
    pim::vectorRaise(v, kHub, version(9));
    pim::vectorRaise(v, kPhone, version(4));
    ASSERT_TRUE(peers.saveVector(v));
    ASSERT_TRUE(peers.removePairing(pairing(2, kPhone).id));
  }
  EXPECT_TRUE(d.card.exists("/CrossPDA/sync-peers-1.log"));
  Device::Session s(d);
  const pim::SyncPeers& peers = s.store.syncPeers();
  ASSERT_EQ(peers.pairings().size(), 1u);
  const pim::Pairing& p = peers.pairings()[0];
  EXPECT_EQ(p.id, pairing(1, kHub).id);
  EXPECT_EQ(p.peer, kHub);
  EXPECT_EQ(p.key[31], 32);
  EXPECT_EQ(p.name, "Desk");
  EXPECT_EQ(p.address, "192.168.1.20:47321");
  EXPECT_EQ(p.areas, (pim::PVector<uint8_t>{1, 13}));
  EXPECT_EQ(p.lastSession, kT0);
  EXPECT_EQ(p.peerOwnHighest, version(3));
  EXPECT_EQ(pim::vectorGet(p.peerVector, kHub), version(9));
  ASSERT_EQ(peers.vector().size(), 2u);
  EXPECT_EQ(pim::vectorGet(peers.vector(), kPhone), version(4));
  // Ascending as unsigned bytes: 55.. before 99..
  EXPECT_EQ(peers.vector()[0].copy, kPhone);
}

TEST(SyncPeers, RewritePast16KBAndCutRewrite) {
  Device d;
  {
    Device::Session s(d);
    pim::SyncPeers& peers = s.store.syncPeers();
    ASSERT_TRUE(peers.savePairing(pairing(1, kHub)));
    KnowledgeVector v;
    for (int i = 0; peers.generation() == 1; ++i) {
      pim::vectorRaise(v, kHub, version(i));
      ASSERT_TRUE(peers.saveVector(v));
      ASSERT_LT(i, 1000);
    }
    EXPECT_EQ(peers.generation(), 2u);
  }
  {
    Device::Session s(d);
    EXPECT_FALSE(d.card.exists("/CrossPDA/sync-peers-1.log"));  // deleted at the next open
    EXPECT_EQ(s.store.syncPeers().generation(), 2u);
    EXPECT_EQ(s.store.syncPeers().pairings().size(), 1u);
    EXPECT_GT(pim::vectorGet(s.store.syncPeers().vector(), kHub), 0u);
  }
  // A rewrite cut before its "complete" entry: the old file stays in use.
  std::vector<uint8_t> cut = d.card.contents("/CrossPDA/sync-peers-2.log");
  cut.resize(cut.size() - 30);
  d.card.putFile("/CrossPDA/sync-peers-3.log", cut);
  // A torn append at the end of the live one is dropped.
  std::vector<uint8_t>& live = d.card.mutableContents("/CrossPDA/sync-peers-2.log");
  live.insert(live.end(), {0xD7, 0x3A, 0x50, 0, 0});
  Device::Session s(d);
  EXPECT_FALSE(d.card.exists("/CrossPDA/sync-peers-3.log"));
  EXPECT_EQ(s.store.syncPeers().generation(), 2u);
  EXPECT_EQ(s.store.syncPeers().pairings().size(), 1u);
  ASSERT_TRUE(s.store.syncPeers().savePairing(pairing(2, kPhone)));
  Device::Session again(d);
  EXPECT_EQ(again.store.syncPeers().pairings().size(), 2u);
}

TEST(Sync, MarkersKeptWithoutPairings) {
  Device d;
  Device::Session s(d);
  const RecordId gone = addNote(s.store, "Gone");
  ASSERT_TRUE(s.store.deleteItem(gone));
  d.clock.now += 31 * kDay;
  ASSERT_TRUE(s.store.compactNow());
  EXPECT_NE(s.store.recordSize(gone), 0u);
}

TEST(Sync, MarkersDroppedOnlyWhenEveryPeerCoversThem) {
  Device d;
  Device::Session s(d);
  const RecordId gone = addNote(s.store, "Gone");
  ASSERT_TRUE(s.store.deleteItem(gone));
  const uint64_t at = headerOf(stored(s.store, gone)).version;
  pim::Pairing a = pairing(1, kHub);
  pim::Pairing b = pairing(2, kPhone);
  pim::vectorRaise(a.peerVector, s.store.copyId(), at);
  pim::vectorRaise(b.peerVector, s.store.copyId(), at - 1);  // one behind
  ASSERT_TRUE(s.store.syncPeers().savePairing(a));
  ASSERT_TRUE(s.store.syncPeers().savePairing(b));
  d.clock.now += 31 * kDay;
  ASSERT_TRUE(s.store.compactNow());
  EXPECT_NE(s.store.recordSize(gone), 0u);
  pim::vectorRaise(b.peerVector, s.store.copyId(), at);
  ASSERT_TRUE(s.store.syncPeers().savePairing(b));
  d.clock.now -= 2 * kDay;  // 29 days: still kept
  ASSERT_TRUE(s.store.compactNow());
  EXPECT_NE(s.store.recordSize(gone), 0u);
  d.clock.now += 2 * kDay;
  ASSERT_TRUE(s.store.compactNow());
  EXPECT_EQ(s.store.recordSize(gone), 0u);
  Device::Session again(d);
  EXPECT_EQ(again.store.recordSize(gone), 0u);
}

TEST(SyncFixtures, IdList) {
  const Json doc = loadJson("idlist/cases.json");
  const auto all = entriesOf(doc["store"]);
  FixtureDevice f(all);
  pim::PVector<RecordId> listed;
  for (const Json& id : doc["hubIds"].items) {
    const std::vector<uint8_t> b = unhex(id.text);
    RecordId r;
    std::copy(b.begin(), b.end(), r.begin());
    listed.push_back(r);
  }
  ASSERT_TRUE(f.store->dropUnlisted(listed, vectorOf(doc["hubVector"]), areasOf(doc["sharedAreas"])));
  std::vector<std::string> gone;
  for (const Json& id : doc["expectDeleted"].items) gone.push_back(id.text);
  ASSERT_FALSE(gone.empty());
  for (int pass = 0; pass < 2; ++pass) {
    for (const auto& e : all) {
      const RecordId id = idOf(e);
      const bool dropped = std::find(gone.begin(), gone.end(), hex(id.data(), 16)) != gone.end();
      EXPECT_EQ(f.store->recordSize(id) == 0, dropped) << hex(id.data(), 16);
      if (dropped) EXPECT_EQ(f.store->summary(id), nullptr);
    }
    f.reopen();
  }
}

// --- 2.7 Reset sync identity ---

TEST(Sync, ResetSyncIdentity) {
  Device d;
  RecordId note;
  CopyId oldCopy = 0, newCopy = 0;
  {
    Device::Session s(d);
    note = addNote(s.store, "Kept");
    oldCopy = s.store.copyId();
    ASSERT_TRUE(s.store.syncPeers().savePairing(pairing(1, kHub)));
    KnowledgeVector v;
    pim::vectorRaise(v, kHub, version(1));
    ASSERT_TRUE(s.store.syncPeers().saveVector(v));
    ASSERT_TRUE(s.store.resetSyncIdentity());
    newCopy = s.store.copyId();
    EXPECT_NE(newCopy, oldCopy);
    EXPECT_TRUE(s.store.syncPeers().pairings().empty());
    EXPECT_EQ(headerOf(stored(s.store, note)).origin, oldCopy);  // records keep their origins
  }
  Device::Session s(d);
  EXPECT_EQ(s.store.copyId(), newCopy);
  EXPECT_EQ(s.store.summary(note)->title, "Kept");
  EXPECT_EQ(headerOf(stored(s.store, note)).origin, oldCopy);
  EXPECT_TRUE(s.store.syncPeers().pairings().empty());
  EXPECT_TRUE(s.store.syncPeers().vector().empty());
  // New edits carry the new ID.
  Item edit = fetch(s.store, note);
  edit.title = "Kept, edited";
  ASSERT_TRUE(s.store.saveItem(edit));
  EXPECT_EQ(headerOf(stored(s.store, note)).origin, newCopy);
}

// --- 2.2 The PIN in area 13 ---

TEST(Pin, AreaSevenPinMovesToAreaThirteenAtOpen) {
  Device d;
  const std::vector<uint8_t> pin(52, 5);
  {
    Device::Session s(d);
    pim::PVector<pim::RawField> fields(2);
    fields[0].tag = 2;
    fields[0].value = {0};
    fields[1].tag = 4;
    fields[1].value.assign(pin.begin(), pin.end());
    ASSERT_TRUE(s.store.writeSettings(7, fields));
  }
  Device::Session s(d);
  pim::PVector<pim::RawField> shared, security;
  ASSERT_TRUE(s.store.readSettings(13, shared));
  ASSERT_EQ(shared.size(), 1u);
  EXPECT_EQ(shared[0].tag, 1);
  EXPECT_EQ(std::vector<uint8_t>(shared[0].value.begin(), shared[0].value.end()), pin);
  ASSERT_TRUE(s.store.readSettings(7, security));
  ASSERT_EQ(security.size(), 1u);
  EXPECT_EQ(security[0].tag, 2);
  // Nothing more at the next open.
  const uint64_t at = headerOf(stored(s.store, pim::settingsId(13))).version;
  Device::Session again(d);
  EXPECT_EQ(headerOf(stored(again.store, pim::settingsId(13))).version, at);
}

TEST(Pin, NoPinWritesNoAreaThirteen) {
  Device d;
  {
    Device::Session s(d);
    pim::PVector<pim::RawField> fields(1);
    fields[0].tag = 2;
    fields[0].value = {0};
    ASSERT_TRUE(s.store.writeSettings(7, fields));
  }
  Device::Session s(d);
  pim::PVector<pim::RawField> shared;
  EXPECT_FALSE(s.store.readSettings(13, shared));
}

// --- 2.8 Restore, against the shared merge cases' device side ---

TEST(SyncFixtures, RestoreFromBackupStampsTheBody) {
  for (const char* name : {"restore-from-backup-keeps-other-text", "restore-from-backup-replaces-own-text",
                           "restore-from-backup-rolls-back-edited-other-text"}) {
    SCOPED_TRACE(name);
    const Json doc = loadJson(std::string("merge/") + name + ".json");
    const auto held = entriesOf(doc["hub"]);
    FixtureDevice f(held, kT0 + 100 * 1000);
    f.card.putFile("/CrossPDA/backups/2027-01-01-120000.log", logWith(kDev, 0, {held[0]}, true));
    ASSERT_EQ(f.store->restoreBackup("2027-01-01-120000.log", 20270102, kNoon), PimStore::RestoreStatus::Done);
    EXPECT_EQ(f.store->copyId(), kDev);
    const std::vector<uint8_t> expected = entriesOf(doc["batches"].items[0])[0];
    const std::vector<uint8_t> got = f.record(idOf(expected));
    const EntryHeader h = headerOf(got);
    EXPECT_EQ(h.origin, kDev);
    EXPECT_GE(h.version >> 16, static_cast<uint64_t>(kT0 + 100 * 1000));
    EXPECT_EQ(fieldsOf(got), fieldsOf(expected));
    const Stamps want = stampsOf(expected);
    const Stamps st = stampsOf(got);
    EXPECT_EQ(st.base, h.version);
    EXPECT_TRUE(st.fields.empty());
    EXPECT_EQ(st.body.version, h.version);
    EXPECT_EQ(st.body.origin, kDev);
    EXPECT_EQ(st.body.basedVersion, want.body.basedVersion);
    EXPECT_EQ(st.body.basedOrigin, want.body.basedOrigin);
  }
}

// --- Review follow-ups ---

// A settings record for an area the session doesn't share, or with a
// non-standard settings ID, damages the batch; so does one that would take
// the vector past 256 origins.
TEST(Sync, ApplyRefusesUnsharedSettingsAndAFullVector) {
  FixtureDevice f({});
  Entry e;
  e.type = pim::kTypeSettings;
  e.id = pim::settingsId(2);
  e.origin = kHub;
  e.version = version(5);
  e.fields.push_back(field(1, std::vector<uint8_t>{1}));
  std::vector<uint8_t> bytes = encode(e);
  KnowledgeVector v;
  EXPECT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v), PimStore::ApplyStatus::Damaged);
  e.id = pim::settingsId(1);
  e.id[0] = 1;
  bytes = encode(e);
  EXPECT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v), PimStore::ApplyStatus::Damaged);
  EXPECT_TRUE(v.empty());
  e.id = pim::settingsId(1);
  bytes = encode(e);
  for (CopyId c = 1; c <= 256; ++c) pim::vectorRaise(v, c, 1);
  EXPECT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v), PimStore::ApplyStatus::Damaged);
  EXPECT_EQ(f.store->recordSize(pim::settingsId(1)), 0u);
  v.pop_back();
  EXPECT_EQ(f.store->applyBatch(bytes.data(), bytes.size(), kT0, kAreas, v), PimStore::ApplyStatus::Ok);
  EXPECT_EQ(v.size(), 256u);
}

// The label goes before any field with a higher tag, so fields stay in
// ascending tag order.
TEST(Sync, LabelKeepsTagOrder) {
  Device d;
  Device::Session s(d);
  const RecordId a = addNote(s.store, "A");
  const RecordId b = addNote(s.store, "B");
  ASSERT_TRUE(s.store.attach(a, b));
  const RecordId link = s.store.linksOf(a)[0].link;
  Entry e;
  const std::vector<uint8_t> held = stored(s.store, link);
  ASSERT_EQ(pim::decodeEntry(held.data(), held.size(), e), pim::DecodeResult::Ok);
  e.fields.push_back(field(65530, std::vector<uint8_t>{7}));
  e.origin = kHub;
  e.version = headerOf(held).version + (1 << 16);
  const std::vector<uint8_t> bytes = encode(e);
  KnowledgeVector v;
  ASSERT_EQ(s.store.applyBatch(bytes.data(), bytes.size(), 0, kAreas, v), PimStore::ApplyStatus::Ok);
  ASSERT_TRUE(s.store.deleteItem(a));
  Entry marker;
  const std::vector<uint8_t> gone = stored(s.store, link);
  ASSERT_EQ(pim::decodeEntry(gone.data(), gone.size(), marker), pim::DecodeResult::Ok);
  ASSERT_GE(marker.fields.size(), 2u);
  EXPECT_EQ(marker.fields[marker.fields.size() - 2].tag, pim::kDeletedWithTag);
  EXPECT_EQ(marker.fields.back().tag, 65530);
}

// A failed first-session drop keeps every record, in memory and on the card.
TEST(Sync, FailedDropKeepsTheRecords) {
  Device d;
  Device::Session s(d);
  const RecordId note = addNote(s.store, "Unlisted");
  KnowledgeVector hub;
  pim::vectorRaise(hub, s.store.copyId(), s.store.ownVersion());
  pim::PVector<RecordId> none;
  d.card.failAppendsTo("/CrossPDA/records-2.log");
  EXPECT_FALSE(s.store.dropUnlisted(none, hub, kAreas));
  d.card.failAppendsTo("");
  EXPECT_NE(s.store.summary(note), nullptr);
  EXPECT_NE(s.store.recordSize(note), 0u);
  ASSERT_TRUE(s.store.dropUnlisted(none, hub, kAreas));
  EXPECT_EQ(s.store.summary(note), nullptr);
  EXPECT_EQ(s.store.recordSize(note), 0u);
}

// Reset whose new sync file can't be written: the old file, written under
// the old copy ID, is not used at the next open (the same as a cut between
// the compaction and the sync file).
TEST(SyncPeers, FileOfAnotherCopyIdIsDiscarded) {
  Device d;
  CopyId newCopy = 0;
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.syncPeers().savePairing(pairing(1, kHub)));
    KnowledgeVector v;
    pim::vectorRaise(v, kHub, version(1));
    ASSERT_TRUE(s.store.syncPeers().saveVector(v));
    d.card.failAppendsTo("/CrossPDA/sync-peers-2.log");
    EXPECT_FALSE(s.store.resetSyncIdentity());
    d.card.failAppendsTo("");
    newCopy = s.store.copyId();
    EXPECT_TRUE(s.store.syncPeers().pairings().empty());
    EXPECT_FALSE(s.store.syncPeers().savePairing(pairing(2, kPhone)));  // refused until reopened
  }
  {
    Device::Session s(d);
    EXPECT_EQ(s.store.copyId(), newCopy);
    EXPECT_TRUE(s.store.syncPeers().pairings().empty());
    EXPECT_TRUE(s.store.syncPeers().vector().empty());
    ASSERT_TRUE(s.store.syncPeers().savePairing(pairing(2, kPhone)));
  }
  Device::Session s(d);
  ASSERT_EQ(s.store.syncPeers().pairings().size(), 1u);
  EXPECT_EQ(s.store.syncPeers().pairings()[0].peer, kPhone);
}

// A sync file whose size can't be read is kept, and saves are refused.
TEST(SyncPeers, UnreadableSizeKeepsTheFile) {
  Device d;
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.syncPeers().savePairing(pairing(1, kHub)));
  }
  d.card.failFileSizeOf("/CrossPDA/sync-peers-1.log");
  {
    Device::Session s(d);
    EXPECT_TRUE(s.store.syncPeers().pairings().empty());
    EXPECT_FALSE(s.store.syncPeers().savePairing(pairing(2, kPhone)));
  }
  d.card.failFileSizeOf("");
  EXPECT_TRUE(d.card.exists("/CrossPDA/sync-peers-1.log"));
  Device::Session s(d);
  EXPECT_EQ(s.store.syncPeers().pairings().size(), 1u);
}

// Task 4.6: the device writes test/pim_fixtures/sync-file/device-written.log
// (the Kotlin SyncFileTest reads it) and reads the Kotlin-written
// hub-written.log. PIM_FIXTURES_REGENERATE=1 rewrites device-written.log.
TEST(SyncPeers, SharedSyncFileFixtures) {
  const std::string deviceFile = kDir + "/sync-file/device-written.log";
  {
    MemoryFileSystem card;
    SetClock wall;
    wall.now = kT0;
    pim::VersionClock clock(wall);
    pim::SyncPeers peers(card, clock, "/CrossPDA");
    ASSERT_TRUE(card.makeDirs("/CrossPDA"));
    ASSERT_TRUE(peers.open(kDev));
    pim::Pairing hub = pairing(1, kHub);
    pim::vectorRaise(hub.peerVector, kHub, version(9));
    pim::vectorRaise(hub.peerVector, kDev, version(5));
    ASSERT_TRUE(peers.savePairing(hub));
    ASSERT_TRUE(peers.savePairing(pairing(2, kPhone)));
    ASSERT_TRUE(peers.removePairing(pairing(2, kPhone).id));
    KnowledgeVector v;
    pim::vectorRaise(v, kHub, version(9));
    pim::vectorRaise(v, kPhone, version(4, 2));
    ASSERT_TRUE(peers.saveVector(v));
    const std::vector<uint8_t>& written = card.contents("/CrossPDA/sync-peers-1.log");
    if (std::getenv("PIM_FIXTURES_REGENERATE") != nullptr)
      std::ofstream(deviceFile, std::ios::binary)
          .write(reinterpret_cast<const char*>(written.data()), static_cast<std::streamsize>(written.size()));
    std::ifstream in(deviceFile, std::ios::binary);
    ASSERT_TRUE(in.good()) << deviceFile << " missing; run with PIM_FIXTURES_REGENERATE=1";
    const std::vector<uint8_t> stored((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(hex(stored.data(), stored.size()), hex(written.data(), written.size()))
        << "the C++ sync file writer changed; regenerate only after a deliberate format change";
  }

  std::ifstream in(kDir + "/sync-file/hub-written.log", std::ios::binary);
  std::vector<uint8_t> hubFile((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  ASSERT_FALSE(hubFile.empty());
  MemoryFileSystem card;
  ASSERT_TRUE(card.makeDirs("/CrossPDA"));
  card.putFile("/CrossPDA/sync-peers-1.log", hubFile);
  SetClock wall;
  pim::VersionClock clock(wall);
  pim::SyncPeers peers(card, clock, "/CrossPDA");
  ASSERT_TRUE(peers.open(kHub));
  EXPECT_EQ(peers.generation(), 1u);
  ASSERT_EQ(peers.pairings().size(), 1u);  // "X4 Pro 1" was removed again
  const pim::Pairing& p = peers.pairings()[0];
  RecordId id;
  for (uint8_t i = 0; i < 16; ++i) id[i] = static_cast<uint8_t>(2 + i);
  EXPECT_EQ(p.id, id);
  for (uint8_t b : p.key) EXPECT_EQ(b, 2);
  EXPECT_EQ(p.peer, kDev);
  EXPECT_EQ(p.name, "X4 Pro 2");
  EXPECT_EQ(p.address, "192.168.1.20:47321");
  EXPECT_TRUE(p.areas.empty());
  EXPECT_EQ(p.lastSession, 0);
  EXPECT_EQ(p.peerOwnHighest, 0u);
  ASSERT_EQ(p.peerVector.size(), 1u);
  EXPECT_EQ(pim::vectorGet(p.peerVector, kDev), 1002u);
  ASSERT_EQ(peers.vector().size(), 2u);
  EXPECT_EQ(pim::vectorGet(peers.vector(), kDev), 117841173413888000u);
  EXPECT_EQ(pim::vectorGet(peers.vector(), kPhone), 117841174265856000u);
  // It stays writable: a save appends to the Kotlin-written generation.
  ASSERT_TRUE(peers.savePairing(pairing(3, kDev)));
  pim::SyncPeers again(card, clock, "/CrossPDA");
  ASSERT_TRUE(again.open(kHub));
  EXPECT_EQ(again.pairings().size(), 2u);
}

// A PIN older firmware set in area 7 after area 13 was written (a downgrade
// and back) is newer, so it replaces area 13's; an older one is dropped.
TEST(Pin, NewerAreaSevenPinReplacesAreaThirteen) {
  Device d;
  const std::vector<uint8_t> older(52, 1), newer(52, 2);
  auto pinField = [](uint16_t tag, const std::vector<uint8_t>& pin) {
    pim::PVector<pim::RawField> fields(1);
    fields[0].tag = tag;
    fields[0].value.assign(pin.begin(), pin.end());
    return fields;
  };
  auto sharedPin = [&]() {
    Device::Session s(d);
    pim::PVector<pim::RawField> shared, security;
    EXPECT_TRUE(s.store.readSettings(13, shared));
    EXPECT_FALSE(s.store.readSettings(7, security) && !security.empty());
    return shared.empty() ? std::vector<uint8_t>{}
                          : std::vector<uint8_t>(shared[0].value.begin(), shared[0].value.end());
  };
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.writeSettings(13, pinField(1, older)));
    ASSERT_TRUE(s.store.writeSettings(7, pinField(4, newer)));
  }
  EXPECT_EQ(sharedPin(), newer);
  {
    Device::Session s(d);
    ASSERT_TRUE(s.store.writeSettings(7, pinField(4, older)));
    ASSERT_TRUE(s.store.writeSettings(13, pinField(1, newer)));
  }
  EXPECT_EQ(sharedPin(), newer);
}
