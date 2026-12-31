#pragma once

// Shared fixtures for the PimStore tests.
#include <gtest/gtest.h>

#include <algorithm>
#include <random>

#include "MemoryFileSystem.h"
#include "PimStore.h"
#include "PimSync.h"

using pim::Item;
using pim::PimStore;
using pim::PString;
using pim::RecordId;

namespace store_test {

class SeededRandom final : public pim::RandomSource {
 public:
  void fill(uint8_t* buf, size_t len) override {
    for (size_t i = 0; i < len; ++i) buf[i] = static_cast<uint8_t>(engine());
  }

 private:
  std::mt19937_64 engine{7};
};

// A clock the test sets; 0 means the time is unknown.
class SetClock final : public pim::WallClock {
 public:
  int64_t nowMs() override { return now; }
  int64_t now = 1798804800000;  // 2027-01-01 00:00 UTC
};

constexpr int64_t kDay = 24LL * 60 * 60 * 1000;

// One device; each Session is the store as after a restart.
struct Device {
  MemoryFileSystem card;
  SetClock clock;
  SeededRandom random;

  struct Session {
    PimStore store;
    PimStore::OpenResult opened;
    explicit Session(Device& d, size_t budget = PimStore::kDefaultTextBudget) : store(d.card, d.clock, d.random) {
      store.setTextBudget(budget);
      opened = store.open();
      store.ensureDefaultNotebook("Inbox");
    }
  };
};

inline Item withRoles(const char* title, uint8_t roles) {
  Item item;
  item.title = title;
  item.roles = roles;
  return item;
}

inline bool contains(const pim::PVector<RecordId>& ids, const RecordId& id) {
  return std::find(ids.begin(), ids.end(), id) != ids.end();
}

inline Item fetch(PimStore& store, const RecordId& id) {
  Item out;
  EXPECT_TRUE(store.getItem(id, out));
  return out;
}

// Writes `item` as a received record, unchecked and unnormalised, as older
// firmware or a sync could leave it: a note and task, or a task with a
// notebook (tasks-without-notebooks). A zero ID gets a new one.
inline void writeAsReceived(PimStore& store, pim::RandomSource& random, int64_t nowMs, Item& item) {
  if (pim::isZeroId(item.id)) item.id = pim::newRecordId(random);
  if (item.created == 0) item.created = item.changed = nowMs;
  pim::Entry entry;
  ASSERT_TRUE(pim::encodeItem(item, entry));
  entry.origin = store.copyId();
  entry.version = std::max(static_cast<uint64_t>(nowMs) << 16, store.ownVersion() + 1);
  pim::stampEntry(entry, nullptr, nullptr);
  std::vector<uint8_t> bytes;
  ASSERT_TRUE(pim::encodeEntry(entry, bytes));
  pim::KnowledgeVector vector;
  ASSERT_EQ(store.applyBatch(bytes.data(), bytes.size(), nowMs, pim::PVector<uint8_t>{1, 13}, vector),
            PimStore::ApplyStatus::Ok);
}

}  // namespace store_test

using namespace store_test;
