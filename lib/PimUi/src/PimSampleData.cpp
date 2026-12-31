// Only the serial test hooks use it, and the PC tests; release builds leave it out.
#if !defined(ARDUINO) || defined(CROSSPOINT_SERIAL_TEST_HOOKS)

#include "PimSampleData.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>

namespace pim::ui {

namespace {

constexpr int64_t kDayMs = 24LL * 60 * 60 * 1000;
constexpr uint32_t kProgressEvery = 16;
constexpr uint32_t kNotebookFanOut = 4;  // children per notebook, so 112 are 4 levels deep

const char* const kWords[] = {
    "match",  "training", "drill",   "parents", "kit",    "pitch",   "weekend", "garden", "boiler", "invoice",
    "school", "meeting",  "budget",  "review",  "travel", "holiday", "doctor",  "car",    "repair", "shopping",
    "milk",   "bread",    "coffee",  "plan",    "notes",  "idea",    "list",    "draft",  "letter", "call",
    "email",  "book",     "chapter", "summary", "goal",   "habit",   "run",     "walk",   "swim",   "bike",
    "team",   "session",  "warm-up", "passing", "cones",  "bibs",    "ball",    "net",    "coach",  "league"};
constexpr uint32_t kWordCount = sizeof(kWords) / sizeof(kWords[0]);
const char* const kFirst[] = {"Alex", "Sam", "Jo", "Chris", "Pat", "Robin", "Kim", "Lee", "Max", "Ruth"};
const char* const kLast[] = {"Smith", "Jones", "Taylor", "Brown", "Wilson", "Evans", "Thomas", "Roberts"};

// xorshift32: the same sample on every run.
struct Random {
  uint32_t state;
  explicit Random(uint32_t seed) : state(seed * 2654435761u + 1) {}
  uint32_t next() {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
  }
  uint32_t below(uint32_t n) { return n == 0 ? 0 : next() % n; }
};

// Words until `length` bytes, a paragraph break now and then.
void fillText(PString& out, uint32_t length, Random& random) {
  out.clear();
  out.reserve(length);
  uint32_t words = 0;
  while (out.size() < length) {
    const char* word = kWords[random.below(kWordCount)];
    if (!out.empty()) out += (++words % 40 == 0) ? "\n\n" : " ";
    out += word;
  }
  out.resize(length);  // ASCII, so any cut is between characters
}

void setTitle(PString& title, const char* kind, uint32_t index, Random& random) {
  char text[80];
  std::snprintf(text, sizeof(text), "%s %u %s %s", kind, static_cast<unsigned>(index + 1),
                kWords[random.below(kWordCount)], kWords[random.below(kWordCount)]);
  title = text;
}

}  // namespace

SampleCounts createSampleData(PimStore& store, const SampleSpec& spec, const SampleProgress& progress) {
  SampleCounts counts;
  if (spec.items == 0 || spec.today == 0) return counts;
  const uint32_t notebookCount =
      std::min({spec.notebooks > 0 ? spec.notebooks : (spec.items + 29) / 30, spec.items, kSampleMaxNotebooks});
  const uint64_t textBytes = spec.textBytes > 0 ? spec.textBytes : uint64_t{spec.items} * 400;

  PVector<RecordId> notebooks;
  notebooks.reserve(notebookCount + 1);
  RecordId root{};
  if (!store.createNotebook(PString(kSampleRootName), RecordId{}, root)) return counts;
  notebooks.push_back(root);
  for (uint32_t k = 1; k <= notebookCount; ++k) {
    char name[24];
    std::snprintf(name, sizeof(name), "Sample %u", static_cast<unsigned>(k));
    RecordId id{};
    if (!store.createNotebook(PString(name), notebooks[(k - 1) / kNotebookFanOut], id)) break;
    notebooks.push_back(id);
    ++counts.notebooks;
    if (progress && k % kProgressEvery == 0) progress(0);
  }

  // Roles in turn, out of 20: 8 notes, 5 tasks, 4 events, 3 contacts. Notes
  // hold the body text, each around the average.
  const uint32_t notes = spec.items / 20 * 8 + std::min<uint32_t>(spec.items % 20, 8);
  const uint64_t averageBody = notes > 0 ? textBytes / notes : 0;
  const int64_t todayMs = int64_t{dayNumber(spec.today)} * kDayMs;
  for (uint32_t i = 0; i < spec.items; ++i) {
    Random random(i + 1);
    Item item;
    item.notebook = notebooks.size() > 1 ? notebooks[1 + i % (notebooks.size() - 1)] : root;
    item.sourceKind = static_cast<uint8_t>(SourceKind::Other);
    item.sourceReference = kSampleReference;
    const uint32_t slot = i % 20;
    if (slot < 8) {
      addRole(item, kRoleNote);
      setTitle(item.title, "Note", i, random);
      // Half to one and a half times the average.
      const uint64_t length = averageBody / 2 + (averageBody > 0 ? random.next() % (averageBody + 1) : 0);
      fillText(item.body, static_cast<uint32_t>(std::min<uint64_t>(length, kSampleMaxBody)), random);
    } else if (slot < 13) {
      addRole(item, kRoleTask);
      setTitle(item.title, "Task", i, random);
      item.priority = static_cast<uint8_t>(1 + random.below(5));
      if (random.below(10) < 7) item.dueDate = addDays(spec.today, static_cast<int32_t>(random.below(60)) - 20);
      item.floating = random.below(10) == 0;
      if (random.below(10) < 3) setDone(item, true, todayMs - kDayMs);
    } else if (slot < 17) {
      addRole(item, kRoleEvent);
      setTitle(item.title, "Event", i, random);
      item.startDate = addDays(spec.today, static_cast<int32_t>(random.below(120)) - 30);
      if (random.below(100) < 15) {
        item.allDay = true;
      } else {
        const uint16_t start = static_cast<uint16_t>(8 * 60 + 30 * random.below(20));
        item.startTime = start;
        item.endTime = static_cast<uint16_t>(start + 60);
      }
      if (random.below(100) < 20) item.repeatRule = "FREQ=WEEKLY";
      if (random.below(100) < 30) item.alarms.push_back(15);
      if (random.below(2) == 0) item.location = "Club ground";
    } else {
      addRole(item, kRoleContact);
      item.firstName = kFirst[random.below(sizeof(kFirst) / sizeof(kFirst[0]))];
      item.lastName = kLast[random.below(sizeof(kLast) / sizeof(kLast[0]))];
      char number[16];
      std::snprintf(number, sizeof(number), "07700 %06u", static_cast<unsigned>(i % 1000000));
      item.title = item.firstName + " " + item.lastName;
      LabelledText phone;
      phone.label = static_cast<uint8_t>(PhoneLabel::Mobile);
      phone.text = number;
      item.phones.push_back(phone);
      if (random.below(10) == 0) item.birthday = 19800000 + (1 + random.below(12)) * 100 + 1 + random.below(28);
    }
    const uint64_t bodyLength = item.body.size();
    if (store.createItem(item)) {
      ++counts.items;
      counts.textBytes += bodyLength;
    } else {
      ++counts.failed;
    }
    if (progress && (i + 1) % kProgressEvery == 0) progress(i + 1);
  }
  return counts;
}

SampleClearCounts clearSampleData(PimStore& store, const SampleProgress& progress) {
  SampleClearCounts counts;
  // Every sample root, then every notebook below it, parents first.
  PVector<RecordId> tree;
  for (const RecordId& id : store.childNotebooks(RecordId{})) {
    const Notebook* notebook = store.notebook(id);
    if (notebook != nullptr && notebook->name == kSampleRootName) tree.push_back(id);
  }
  for (size_t at = 0; at < tree.size(); ++at) {
    for (const RecordId& child : store.childNotebooks(tree[at])) tree.push_back(child);
  }

  // Tasks are in no notebook (tasks-without-notebooks D1): found by their
  // source, after the notebooks' items.
  PVector<RecordId> loose;
  store.forEachItem(
      [&](const ItemSummary& s) {
        if (!inNotebook(s.roles)) loose.push_back(s.id);
      },
      PimStore::Hidden::Include);
  uint32_t done = 0;
  for (size_t at = 0; at <= tree.size(); ++at) {
    const PVector<RecordId> items =
        at < tree.size() ? store.itemsInNotebook(tree[at], 0xFF, /*onlyThis=*/true, PimStore::Hidden::Include) : loose;
    for (const RecordId& id : items) {
      Item item;
      const bool sample = store.getItem(id, item) && item.sourceKind == static_cast<uint8_t>(SourceKind::Other) &&
                          item.sourceReference == kSampleReference;
      if (!sample) {
        if (at < tree.size()) ++counts.kept;  // the user's own tasks aren't counted
      } else if (store.deleteItem(id)) {
        ++counts.items;
      } else {
        ++counts.failed;
      }
      if (progress && ++done % kProgressEvery == 0) progress(done);
    }
  }
  // Children before parents; a notebook still holding kept items stays.
  for (size_t at = tree.size(); at-- > 0;) {
    if (store.deleteNotebook(tree[at])) ++counts.notebooks;
    if (progress && at % kProgressEvery == 0) progress(done);
  }
  return counts;
}

}  // namespace pim::ui

#endif
