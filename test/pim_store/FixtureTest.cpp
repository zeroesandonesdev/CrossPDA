// The shared fixtures in test/pim_fixtures/ (design D12, task 7.3): example
// logs with their expected contents, and RRULE cases. The Kotlin apps will
// check the same files. Set PIM_FIXTURES_REGENERATE=1 to rewrite the logs and
// their JSON after a deliberate format change, then review the diff.
#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>

#include "FixtureJson.h"
#include "PimRecurrence.h"
#include "StoreFixture.h"

using fixture::Json;

namespace {

const std::string kDir = PIM_FIXTURES_DIR;
const char* const kLogPath = "/CrossPDA/records-1.log";
constexpr int64_t kLoadTime = 1799323200000;  // 2027-01-07 00:00 UTC, before any trash expires

std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

// --- Writing JSON in one fixed layout ---

Json num(int64_t n) {
  Json j;
  j.kind = Json::Kind::Number;
  j.number = n;
  return j;
}
Json str(const std::string& t) {
  Json j;
  j.kind = Json::Kind::String;
  j.text = t;
  return j;
}
Json boolean(bool b) {
  Json j;
  j.kind = Json::Kind::Bool;
  j.boolean = b;
  return j;
}
Json array() {
  Json j;
  j.kind = Json::Kind::Array;
  return j;
}
Json object() {
  Json j;
  j.kind = Json::Kind::Object;
  return j;
}
std::string hex(const RecordId& id) { return pim::toHex(id).data(); }

void quote(const std::string& t, std::string& out) {
  out += '"';
  for (char c : t) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else {
      out += c;
    }
  }
  out += '"';
}

void write(const Json& j, int indent, std::string& out) {
  const std::string pad(indent + 1, ' ');
  switch (j.kind) {
    case Json::Kind::Null:
      out += "null";
      break;
    case Json::Kind::Bool:
      out += j.boolean ? "true" : "false";
      break;
    case Json::Kind::Number:
      out += std::to_string(j.number);
      break;
    case Json::Kind::String:
      quote(j.text, out);
      break;
    case Json::Kind::Array: {
      const bool flat = std::all_of(j.items.begin(), j.items.end(), [](const Json& v) {
        return v.kind != Json::Kind::Array && v.kind != Json::Kind::Object;
      });
      out += '[';
      for (size_t i = 0; i < j.items.size(); ++i) {
        if (i) out += flat ? ", " : ",";
        if (!flat) out += "\n" + pad;
        write(j.items[i], indent + 1, out);
      }
      if (!flat && !j.items.empty()) out += "\n" + std::string(indent, ' ');
      out += ']';
      break;
    }
    case Json::Kind::Object: {
      out += '{';
      bool first = true;
      for (const auto& [key, value] : j.fields) {
        out += first ? "\n" : ",\n";
        first = false;
        out += pad;
        quote(key, out);
        out += ": ";
        write(value, indent + 1, out);
      }
      if (!first) out += "\n" + std::string(indent, ' ');
      out += '}';
      break;
    }
  }
}

bool same(const Json& a, const Json& b) {
  if (a.kind != b.kind) return false;
  switch (a.kind) {
    case Json::Kind::Null:
      return true;
    case Json::Kind::Bool:
      return a.boolean == b.boolean;
    case Json::Kind::Number:
      return a.number == b.number;
    case Json::Kind::String:
      return a.text == b.text;
    case Json::Kind::Array:
      if (a.items.size() != b.items.size()) return false;
      for (size_t i = 0; i < a.items.size(); ++i) {
        if (!same(a.items[i], b.items[i])) return false;
      }
      return true;
    case Json::Kind::Object:
      if (a.fields.size() != b.fields.size()) return false;
      for (const auto& [key, value] : a.fields) {
        if (!b.has(key) || !same(value, b[key])) return false;
      }
      return true;
  }
  return false;
}

// --- What a reader should see in a log ---

Json dumpItem(const Item& item) {
  Json j = object();
  j.fields["id"] = str(hex(item.id));
  j.fields["title"] = str(item.title.c_str());
  Json roles = array();
  const char* names[4] = {"note", "task", "event", "contact"};
  for (int b = 0; b < 4; ++b) {
    if (item.roles & (1 << b)) roles.items.push_back(str(names[b]));
  }
  j.fields["roles"] = roles;
  j.fields["notebook"] = str(hex(item.notebook));
  j.fields["created"] = num(item.created);
  j.fields["changed"] = num(item.changed);
  if (!item.body.empty()) j.fields["body"] = str(item.body.c_str());
  if (item.trashedAt) j.fields["trashedAt"] = num(*item.trashedAt);
  if (item.has(pim::kRoleTask)) {
    j.fields["priority"] = num(item.priority);
    j.fields["done"] = boolean(item.done);
    if (item.dueDate) j.fields["dueDate"] = num(*item.dueDate);
    if (item.lastHandled) j.fields["lastHandled"] = num(*item.lastHandled);
    if (item.completedAt) j.fields["completedAt"] = num(*item.completedAt);
  }
  if (item.has(pim::kRoleEvent)) {
    j.fields["startDate"] = num(item.startDate);
    j.fields["allDay"] = boolean(item.allDay);
    if (item.startTime) j.fields["startTime"] = num(*item.startTime);
    if (item.endDate) j.fields["endDate"] = num(*item.endDate);
    if (item.endTime) j.fields["endTime"] = num(*item.endTime);
    if (!item.location.empty()) j.fields["location"] = str(item.location.c_str());
  }
  if (item.has(pim::kRoleContact)) {
    j.fields["firstName"] = str(item.firstName.c_str());
    j.fields["lastName"] = str(item.lastName.c_str());
    Json phones = array();
    for (const auto& p : item.phones) {
      Json phone = object();
      phone.fields["label"] = num(p.label);
      phone.fields["text"] = str(p.text.c_str());
      phones.items.push_back(phone);
    }
    j.fields["phones"] = phones;
  }
  if (!item.repeatRule.empty()) j.fields["repeatRule"] = str(item.repeatRule.c_str());
  if (!item.excludedDates.empty()) {
    Json dates = array();
    for (uint32_t d : item.excludedDates) dates.items.push_back(num(d));
    j.fields["excludedDates"] = dates;
  }
  if (!item.unknown.empty()) {
    Json unknown = array();
    for (const auto& f : item.unknown) {
      Json field = object();
      field.fields["tag"] = num(f.tag);
      Json bytes = array();
      for (uint8_t b : f.value) bytes.items.push_back(num(b));
      field.fields["bytes"] = bytes;
      unknown.items.push_back(field);
    }
    j.fields["unknownFields"] = unknown;
  }
  return j;
}

Json dumpStore(PimStore& store, const PimStore::OpenResult& opened) {
  Json j = object();
  Json open = object();
  const char* status[] = {"ok", "created", "readOnlyNewer", "failed"};
  open.fields["status"] = str(status[static_cast<int>(opened.log.status)]);
  open.fields["tornTail"] = boolean(opened.log.tornTail);
  open.fields["damagedRegions"] = num(opened.log.damagedRegions);
  open.fields["writable"] = boolean(store.writable());
  j.fields["open"] = open;

  Json notebooks = array();
  std::function<void(const RecordId&)> walk = [&](const RecordId& parent) {
    for (const RecordId& id : store.childNotebooks(parent)) {
      const pim::Notebook* n = store.notebook(id);
      Json nb = object();
      nb.fields["id"] = str(hex(id));
      nb.fields["name"] = str(n->name.c_str());
      nb.fields["parent"] = str(hex(n->parent));
      notebooks.items.push_back(nb);
      walk(id);
    }
  };
  walk(RecordId{});
  j.fields["notebooks"] = notebooks;

  std::vector<RecordId> ids;
  store.forEachItem([&](const pim::ItemSummary& s) { ids.push_back(s.id); });
  for (const auto& t : store.trash()) ids.push_back(t);
  std::sort(ids.begin(), ids.end());
  Json items = array(), links = array(), tags = array();
  std::vector<RecordId> tagIds;
  const char* linkTypes[] = {"", "attached", "subtaskOf", "occurrenceOf", "hasTag"};
  for (const RecordId& id : ids) {
    Item item;
    EXPECT_TRUE(store.getItem(id, item));
    items.items.push_back(dumpItem(item));
    for (const auto& l : store.linksOf(id)) {
      if (!l.outgoing) continue;
      Json link = object();
      link.fields["id"] = str(hex(l.link));
      link.fields["type"] = str(linkTypes[static_cast<int>(l.type)]);
      link.fields["from"] = str(hex(id));
      link.fields["to"] = str(hex(l.other));
      if (l.originalDate != 0) link.fields["originalDate"] = num(l.originalDate);
      links.items.push_back(link);
    }
    for (const RecordId& t : store.tagsOf(id)) {
      if (std::find(tagIds.begin(), tagIds.end(), t) == tagIds.end()) tagIds.push_back(t);
    }
  }
  std::sort(tagIds.begin(), tagIds.end());
  for (const RecordId& t : tagIds) {
    Json tag = object();
    tag.fields["id"] = str(hex(t));
    tag.fields["name"] = str(store.tag(t)->name.c_str());
    tags.items.push_back(tag);
  }
  std::sort(links.items.begin(), links.items.end(),
            [](const Json& a, const Json& b) { return a["id"].text < b["id"].text; });
  j.fields["items"] = items;
  j.fields["links"] = links;
  j.fields["tags"] = tags;
  return j;
}

// --- The fixtures, and how each log is made ---

RecordId addItem(PimStore& store, Item item) {
  EXPECT_TRUE(store.createItem(item));
  return item.id;
}

void makeBasic(Device& d) {
  Device::Session s(d);
  PimStore& st = s.store;
  RecordId garden, fence;
  ASSERT_TRUE(st.createNotebook("Garden", RecordId{}, garden));
  ASSERT_TRUE(st.createNotebook("Fence", garden, fence));
  Item note = withRoles("Fence posts", pim::kRoleNote);
  note.notebook = fence;
  note.body = "Need 12 posts.\nTreated, 2.4 m.";
  RecordId noteId = addItem(st, note);
  Item task = withRoles("Order gravel", pim::kRoleTask);
  task.dueDate = 20270112;
  task.priority = 2;
  RecordId taskId = addItem(st, task);
  Item sub = withRoles("Measure the path", pim::kRoleTask);
  RecordId subId = addItem(st, sub);
  Item event = withRoles("Builders' merchant", pim::kRoleEvent);
  event.startDate = 20270109;
  event.startTime = 9 * 60 + 30;
  event.endTime = 10 * 60 + 30;
  event.location = "High Street";
  addItem(st, event);
  Item contact = withRoles("Sam Field", pim::kRoleContact);
  contact.firstName = "Sam";
  contact.lastName = "Field";
  contact.phones.push_back({1, "+44 20 7946 0000"});
  addItem(st, contact);
  Item both = withRoles("Plan the shed", pim::kRoleNote | pim::kRoleTask);
  both.body = "Ask about a base.";
  addItem(st, both);
  ASSERT_TRUE(st.attach(taskId, noteId));
  ASSERT_TRUE(st.addSubtask(taskId, subId, RecordId{}));
  ASSERT_TRUE(st.tagItem(noteId, "garden"));
  ASSERT_TRUE(st.tagItem(taskId, "Garden"));  // the same tag: names ignore ASCII case
}

void makeEdits(Device& d) {
  Device::Session s(d);
  PimStore& st = s.store;
  RecordId a = addItem(st, withRoles("Draft", pim::kRoleNote));
  d.clock.now += 60000;
  Item edit;
  ASSERT_TRUE(st.getItem(a, edit));
  edit.title = "Final";
  edit.body = "Second version";
  ASSERT_TRUE(st.saveItem(edit));
  RecordId gone = addItem(st, withRoles("Deleted", pim::kRoleNote));
  ASSERT_TRUE(st.deleteItem(gone));
  RecordId trashed = addItem(st, withRoles("In the trash", pim::kRoleTask));
  ASSERT_TRUE(st.trashItem(trashed));
  Item done = withRoles("Done task", pim::kRoleTask);
  pim::setDone(done, true, d.clock.now);
  addItem(st, done);
  Item newer = withRoles("From a newer version", pim::kRoleNote);
  newer.unknown.push_back({60, {9, 8, 7}});
  addItem(st, newer);
}

// hub-sync: field stamps after edits on one copy, labelled markers from a
// deleted series, and settings in area 13.
void makeStamps(Device& d) {
  Device::Session s(d);
  PimStore& st = s.store;
  Item note = withRoles("Fence", pim::kRoleNote);
  note.body = "Posts";
  const RecordId a = addItem(st, note);
  d.clock.now += 60000;
  Item edit;
  ASSERT_TRUE(st.getItem(a, edit));
  edit.title = "Fence, north";
  ASSERT_TRUE(st.saveItem(edit));
  d.clock.now += 60000;
  ASSERT_TRUE(st.getItem(a, edit));
  edit.body = "Posts every 2 m";
  ASSERT_TRUE(st.saveItem(edit));
  Item training = withRoles("Training", pim::kRoleEvent);
  training.startDate = 20270105;
  training.startTime = 18 * 60;
  training.repeatRule = "FREQ=WEEKLY;BYDAY=TU";
  const RecordId series = addItem(st, training);
  Item changed;
  ASSERT_TRUE(st.occurrenceTemplate(series, 20270112, changed));
  changed.startTime = 19 * 60;
  ASSERT_TRUE(st.changeOccurrence(series, 20270112, changed));
  ASSERT_TRUE(st.attach(series, a));
  ASSERT_TRUE(st.deleteItem(series));
  pim::PVector<pim::RawField> pin(1);
  pin[0].tag = 1;
  pin[0].value.assign(52, 7);
  ASSERT_TRUE(st.writeSettings(13, pin));
}

void makeRepeats(Device& d) {
  Device::Session s(d);
  PimStore& st = s.store;
  Item training = withRoles("Training", pim::kRoleEvent);
  training.startDate = 20270105;
  training.startTime = 18 * 60;
  training.endTime = 19 * 60;
  training.repeatRule = "FREQ=WEEKLY;BYDAY=TU,TH";
  RecordId series = addItem(st, training);
  ASSERT_TRUE(st.deleteOccurrence(series, 20270107));
  Item moved;
  ASSERT_TRUE(st.occurrenceTemplate(series, 20270112, moved));
  moved.startTime = 17 * 60;
  ASSERT_TRUE(st.changeOccurrence(series, 20270112, moved));
  Item bins = withRoles("Bins out", pim::kRoleTask);
  bins.dueDate = 20270105;
  bins.repeatRule = "FREQ=WEEKLY";
  RecordId binsId = addItem(st, bins);
  ASSERT_TRUE(st.handleTaskOccurrence(binsId, 20270105, true));
}

void makeTornTail(Device& d) {
  {
    Device::Session s(d);
    addItem(s.store, withRoles("Saved", pim::kRoleNote));
    addItem(s.store, withRoles("Cut off by a power cut", pim::kRoleNote));
  }
  std::vector<uint8_t>& bytes = d.card.mutableContents(kLogPath);
  bytes.resize(bytes.size() - 7);
}

void makeNewerFormat(Device& d) {
  {
    Device::Session s(d);
    addItem(s.store, withRoles("Written by a newer version", pim::kRoleNote));
  }
  // Format version 2: byte 46 is the header's first field value (tag 1, u16), after the 40-byte entry header and 6-byte
  // field header.
  std::vector<uint8_t>& bytes = d.card.mutableContents(kLogPath);
  bytes[46] = 2;
  const uint32_t size = bytes[2] | bytes[3] << 8 | bytes[4] << 16 | bytes[5] << 24;
  const uint32_t crc = pim::crc32(bytes.data(), size - 4);
  for (int i = 0; i < 4; ++i) bytes[size - 4 + i] = static_cast<uint8_t>(crc >> (8 * i));
}

struct LogFixture {
  const char* name;
  const char* about;
  void (*make)(Device&);
};

const LogFixture kLogs[] = {
    {"basic", "Notebooks, one item of each role, a note-and-task, an attachment, a subtask and a tag.", makeBasic},
    {"edits", "An edited item, a deleted one, a trashed one, a done task and an unknown field.", makeEdits},
    {"repeats", "A weekly event with a deleted and a changed occurrence, and a handled repeating task.", makeRepeats},
    {"stamps",
     "Field stamps after a title and a body edit, labelled markers from a deleted series with a changed occurrence "
     "and an attachment, and the area 13 PIN.",
     makeStamps},
    {"torn-tail", "The last save was cut short: it is dropped and the rest loads.", makeTornTail},
    {"newer-format", "A header from format version 2: readable, saves refused.", makeNewerFormat},
};

Json load(const std::vector<uint8_t>& log) {
  Device d;
  d.clock.now = kLoadTime;
  EXPECT_TRUE(d.card.makeDirs("/CrossPDA"));
  EXPECT_TRUE(d.card.append(kLogPath, log.data(), log.size()));
  PimStore store(d.card, d.clock, d.random);
  const PimStore::OpenResult opened = store.open();
  return dumpStore(store, opened);
}

}  // namespace

TEST(Fixtures, Logs) {
  const bool regenerate = std::getenv("PIM_FIXTURES_REGENERATE") != nullptr;
  for (const LogFixture& f : kLogs) {
    SCOPED_TRACE(f.name);
    const std::string base = kDir + "/logs/" + f.name;
    std::vector<uint8_t> log;
    if (regenerate || !std::ifstream(base + ".log").good()) {  // a new fixture is written once
      Device d;
      f.make(d);
      log = d.card.mutableContents(kLogPath);
      std::ofstream(base + ".log", std::ios::binary).write(reinterpret_cast<const char*>(log.data()), log.size());
      Json expected = load(log);
      expected.fields["about"] = str(f.about);
      std::string text;
      write(expected, 0, text);
      std::ofstream(base + ".json") << text << "\n";
    }
    const std::string bytes = readFile(base + ".log");
    ASSERT_FALSE(bytes.empty());
    log.assign(bytes.begin(), bytes.end());
    Json expected;
    ASSERT_TRUE(fixture::parseJson(readFile(base + ".json"), expected));
    expected.fields.erase("about");
    const Json actual = load(log);
    std::string text;
    write(actual, 0, text);
    EXPECT_TRUE(same(expected, actual)) << "store now reads:\n" << text;
  }
}

TEST(Fixtures, RruleCases) {
  Json doc;
  ASSERT_TRUE(fixture::parseJson(readFile(kDir + "/rrule/cases.json"), doc));
  ASSERT_GE(doc["cases"].items.size(), 20u);
  for (const Json& c : doc["cases"].items) {
    SCOPED_TRACE(c["name"].text);
    pim::RepeatRule rule;
    const std::string& text = c["rule"].text;
    ASSERT_TRUE(pim::parseRule(text.data(), text.size(), rule));
    char formatted[pim::kMaxRuleText];
    ASSERT_GT(pim::formatRule(rule, formatted, sizeof(formatted)), 0u);
    EXPECT_EQ(text, formatted);  // the fixtures are in writer order
    std::vector<uint32_t> excluded;
    for (const Json& e : c["excluded"].items) excluded.push_back(static_cast<uint32_t>(e.number));
    std::vector<uint32_t> got;
    pim::forEachOccurrence(rule, static_cast<uint32_t>(c["start"].number), static_cast<uint32_t>(c["spanDays"].number),
                           static_cast<uint32_t>(c["from"].number), static_cast<uint32_t>(c["to"].number),
                           excluded.data(), excluded.size(), [&](uint32_t date) {
                             got.push_back(date);
                             return true;
                           });
    std::vector<uint32_t> want;
    for (const Json& e : c["occurrences"].items) want.push_back(static_cast<uint32_t>(e.number));
    EXPECT_EQ(got, want);
  }
  ASSERT_GE(doc["invalid"].items.size(), 10u);
  for (const Json& c : doc["invalid"].items) {
    pim::RepeatRule rule;
    EXPECT_FALSE(pim::parseRule(c["rule"].text.data(), c["rule"].text.size(), rule)) << c["why"].text;
  }
}
