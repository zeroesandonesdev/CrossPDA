#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>

#include "PimFileSystem.h"
#include "PimIds.h"
#include "PimItem.h"
#include "PimLog.h"

namespace pim {

// What the store keeps in memory for each item (design D4): enough for lists
// and queries. The full item is read from the card by getItem().
struct ItemSummary {
  enum Flag : uint8_t {
    kDone = 1,
    kFloating = 2,
    kAllDay = 4,
    kPrivate = 8,
    kRepeats = 16,
    kTrashed = 32,
  };
  static constexpr uint16_t kNoTime = 0xFFFF;

  RecordId id{};
  RecordId notebook{};
  PString title;
  int64_t created = 0;
  int64_t changed = 0;
  int64_t trashedAt = 0;  // valid when kTrashed is set; 0 = time unknown
  int64_t notePosition = 0;
  int64_t completedAt = 0;  // 0 = not done or not known
  uint32_t dueDate = 0;     // 0 = none
  uint32_t startDate = 0;   // 0 = no event role
  uint32_t endDate = 0;     // inclusive; equals startDate for one day
  uint32_t bodyLength = 0;
  uint16_t startTime = kNoTime;
  uint8_t roles = 0;
  uint8_t priority = 1;
  uint8_t flags = 0;

  bool has(Role role) const { return (roles & role) != 0; }
  bool is(Flag flag) const { return (flags & flag) != 0; }
};

// The CrossPDA organiser store (openspec/changes/core-data-model): items,
// settings, the trash and queries, over the append-only log. Use it from one
// task only.
class PimStore {
 public:
  static constexpr size_t kDefaultTextBudget = 4u * 1024 * 1024;  // design D4
  static constexpr int64_t kTrashKeepMs = 30LL * 24 * 60 * 60 * 1000;

  struct OpenResult {
    Log::OpenReport log;
    uint32_t damagedFields = 0;  // known fields with a wrong-sized value
    uint32_t purged = 0;         // items deleted for good after 30 days in the trash
    bool compacted = false;
    int64_t compactMs = 0;  // how long compaction took; the caller logs it
  };

  PimStore(FileSystem& fs, WallClock& clock, RandomSource& random, std::string dir = "/CrossPDA");
  PimStore(const PimStore&) = delete;
  PimStore& operator=(const PimStore&) = delete;

  // Loads the store, purges old trash and compacts when worthwhile (D2, D13).
  OpenResult open();
  bool writable() const { return log.writable(); }
  CopyId copyId() const { return log.copyId(); }
  const Log& storeLog() const { return log; }

  // Bodies are cached in memory, for search, up to this many bytes in total.
  void setTextBudget(size_t bytes) { textBudget = bytes; }
  size_t cachedBodyBytes() const { return bodyBytes; }
  bool bodyIsCached(const RecordId& id) const { return bodies.count(id) != 0; }

  // Creating sets the ID, the times and (if unset) the default notebook.
  // Saving keeps the created time and sets the changed time; edit an item
  // read with getItem(), since every field is written. Both normalise the
  // item (normaliseItem) and validate it; lastError() says why a save failed.
  // Both change the caller's item in place; a failed create clears its ID.
  bool createItem(Item& item);
  bool saveItem(Item& item);
  // Reads the full item, body included, from the card.
  bool getItem(const RecordId& id, Item& out);
  // The item's summary, or null. Valid until the next change to the store.
  const ItemSummary* summary(const RecordId& id) const;
  // The body text, from the cache or the card.
  bool getBody(const RecordId& id, PString& out);
  ItemError lastError() const { return error; }

  // The trash (design D13). Trashed items are hidden from every query except
  // trash(). Deleting writes a deletion marker and is permanent.
  bool trashItem(const RecordId& id);
  bool restoreItem(const RecordId& id);
  bool deleteItem(const RecordId& id);
  uint32_t emptyTrash();
  uint32_t purgeTrash();  // items trashed 30 days ago or more

  // Queries; none include trashed items except trash().
  PVector<RecordId> itemsWithRole(uint8_t roleMask) const;
  PVector<RecordId> trash() const;
  // Tasks due on `date`, including floating tasks not done and due earlier.
  PVector<RecordId> tasksDueOn(uint32_t date) const;
  // Events (without repeats) that cover `date`.
  PVector<RecordId> eventsOn(uint32_t date) const;
  // Notes in one notebook in manual order.
  PVector<RecordId> notesInNotebook(const RecordId& notebook) const;
  // Moves a note just before `before` in its notebook, or to the end if
  // `before` is all zeros. Trashed notes can't be moved. If a write fails while
  // the notebook is being spaced out, the order may be left partly changed.
  bool moveNoteBefore(const RecordId& id, const RecordId& before);
  // `visit` must not change the store.
  void forEachItem(const std::function<void(const ItemSummary&)>& visit) const;

  // Settings records (docs/pim-record-format.md, "0x14 Settings"): one per
  // area, fields kept as raw tagged values.
  bool readSettings(uint8_t area, PVector<RawField>& out) const;
  bool writeSettings(uint8_t area, const PVector<RawField>& fields);
  // The stored label, or empty: the screens then show their own default.
  PString customLabel(int index) const;  // index 0-3
  bool setCustomLabel(int index, const PString& label);
  RecordId defaultNotebook() const;
  bool setDefaultNotebook(const RecordId& notebook);

  // Compacts if the log's thresholds say so (D2). Returns true if it ran.
  bool compactIfNeeded(int64_t* tookMs = nullptr);

 private:
  struct Loader;
  friend struct Loader;

  template <typename V>
  using IdMap = std::unordered_map<RecordId, V, RecordIdHash, std::equal_to<RecordId>,
                                   PsramAllocator<std::pair<const RecordId, V>>>;
  using SettingsMap = std::unordered_map<uint8_t, PVector<RawField>, std::hash<uint8_t>, std::equal_to<uint8_t>,
                                         PsramAllocator<std::pair<const uint8_t, PVector<RawField>>>>;

  bool readItem(const RecordId& id, bool withBody, Item& out);
  bool writeItem(Item& item, bool validate);
  void remember(const Item& item);
  void forgetItem(const RecordId& id);
  void forgetBody(const RecordId& id);
  bool deleteRecord(uint8_t type, const RecordId& id);
  bool setTrashed(const RecordId& id, bool trashed, int64_t at);
  int64_t now() { return clock.nowMs(); }
  int64_t nextNotePosition(const RecordId& notebook) const;

  VersionClock versions;
  Log log;
  WallClock& clock;
  RandomSource& random;
  IdMap<ItemSummary> items;
  IdMap<PString> bodies;  // within textBudget
  SettingsMap settings;
  size_t textBudget = kDefaultTextBudget;
  size_t bodyBytes = 0;
  ItemError error = ItemError::None;
};

RecordId settingsId(uint8_t area);

}  // namespace pim
