#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>

#include "PimFileSystem.h"
#include "PimIds.h"
#include "PimItem.h"
#include "PimLog.h"
#include "PimRecords.h"
#include "PimRecurrence.h"
#include "PimSync.h"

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
    kAlarms = 64,  // an event with at least one alarm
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
  uint32_t dueDate = 0;     // 0 = none; read it with taskDueDate() or targetDate()
  uint32_t startDate = 0;   // 0 = no event role
  uint32_t endDate = 0;     // inclusive; equals startDate for one day
  uint32_t bodyLength = 0;
  uint16_t startTime = kNoTime;
  uint16_t endTime = kNoTime;
  uint16_t birthday = 0;     // contact role: month * 100 + day; 0 = none
  uint16_t anniversary = 0;  // the same
  uint8_t roles = 0;
  uint8_t priority = 1;
  uint8_t flags = 0;
  // Contact: where the last name starts in the title ("Bob Smith": 4), so
  // the list sorts by last name without reading the card; 0 = whole title.
  uint8_t lastNameAt = 0;
  // Event: its time zone, as PimStore::zoneName(); 0 = none (floating).
  uint8_t zone = 0;

  bool has(Role role) const { return (roles & role) != 0; }
  bool is(Flag flag) const { return (flags & flag) != 0; }
  // A project with no task role keeps its target date in `dueDate`
  // (pim-projects D10), so task queries check the role.
  bool isTask() const { return has(kRoleTask); }
  uint32_t taskDueDate() const { return isTask() ? dueDate : 0; }
  uint32_t targetDate() const { return has(kRoleProject) && !isTask() ? dueDate : 0; }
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
    int64_t compactMs = 0;           // how long compaction took; the caller logs it
    bool restoreUnfinished = false;  // a restore was cut short: the store mixes old and restored records
  };

  // One end of a link, as seen from an item (spec pim-links).
  struct LinkView {
    RecordId link{};
    RecordId other{};  // the item or tag at the other end
    LinkType type = LinkType::Attached;
    bool outgoing = false;      // the item is the link's `from`
    uint32_t originalDate = 0;  // OccurrenceOf: the date this occurrence replaces
  };

  // One occurrence of an event on the calendar (spec pim-recurrence).
  struct Occurrence {
    RecordId item{};
    uint32_t date = 0;     // start date of this occurrence
    uint32_t endDate = 0;  // inclusive
    uint16_t startTime = ItemSummary::kNoTime;
    uint16_t endTime = ItemSummary::kNoTime;
    bool repeating = false;  // from a series, not a single event
    RecordId series{};       // the series of a repeat or a changed occurrence; zero for a single event
    // The start date in the event's own zone, which names the occurrence
    // (opening, editing). Equals `date` unless moved to another zone's days.
    uint32_t eventDate = 0;
  };

  // A repeating task's outstanding dates; 0 = none.
  struct TaskDue {
    uint32_t missed = 0;  // the latest due date before today not yet handled
    uint32_t next = 0;    // the first due date from today on
  };

  struct SearchHit {
    RecordId item{};
    bool titleMatch = false;  // every word is in the title
  };

  enum TimeKind : uint8_t { kCreatedTime = 1, kChangedTime = 2, kCompletedTime = 4 };
  struct TimedItem {
    RecordId item{};
    int64_t time = 0;  // the latest matching time
    uint8_t kind = 0;  // the TimeKind of `time`
  };

  struct Progress {
    uint32_t subtasks = 0;
    uint32_t done = 0;
  };

  PimStore(FileSystem& fs, WallClock& clock, RandomSource& random, std::string dir = "/CrossPDA");
  PimStore(const PimStore&) = delete;
  PimStore& operator=(const PimStore&) = delete;

  // Loads the store, purges old trash and compacts when worthwhile (D2, D13).
  OpenResult open();
  // Call after open(): makes sure the default notebook exists. If it doesn't,
  // the first top-level notebook becomes the default, or, with no notebooks
  // at all, one named `inboxName` is created (the screens pass the translated
  // "Inbox"). Returns false if there is no default notebook.
  bool ensureDefaultNotebook(const PString& inboxName);
  bool writable() const { return log.writable(); }
  CopyId copyId() const { return log.copyId(); }
  const Log& storeLog() const { return log; }

  // Bodies are cached in memory, for search, up to this many bytes in total.
  void setTextBudget(size_t bytes) { textBudget = bytes; }
  size_t cachedBodyBytes() const { return bodyBytes; }
  bool bodyIsCached(const RecordId& id) const { return bodies.count(id) != 0; }

  // Creating sets the ID, the times and (if unset) the default notebook
  // (none for a project or file).
  // Saving keeps the created time and sets the changed time; edit an item
  // read with getItem(), since every field is written. Both normalise the
  // item (normaliseItem) and validate it; lastError() says why a save failed.
  // Both change the caller's item in place; a failed create clears its ID.
  // A copy of another item passes it as `copiedFrom`, so the save hook sees
  // only the words the copy adds.
  bool createItem(Item& item, const Item* copiedFrom = nullptr);
  bool saveItem(Item& item);
  // Called after each successful createItem() or saveItem(), with the version
  // it replaced (null for a new item, or if it couldn't be read; the source
  // for a copy), and after a notebook is created or renamed (empty `before`
  // for a new one). The organiser learns the user's words from them
  // (pim-apps-ui design D12). With a hook set, saveItem() reads the old
  // version first. The hooks may write settings records, but must not change
  // items or notebooks. A bulk import should clear them and learn once after.
  using ItemSavedHook = std::function<void(const Item* before, const Item& after)>;
  using NameSavedHook = std::function<void(const PString& before, const PString& after)>;
  void setSaveHooks(ItemSavedHook onItem, NameSavedHook onNotebookName) {
    itemSaved = std::move(onItem);
    notebookNamed = std::move(onNotebookName);
  }
  // Swaps the hooks with the caller's, to pause them for bulk writes and put
  // them back after.
  void swapSaveHooks(ItemSavedHook& onItem, NameSavedHook& onNotebookName) {
    std::swap(itemSaved, onItem);
    std::swap(notebookNamed, onNotebookName);
  }
  // Reads the full item, body included, from the card.
  bool getItem(const RecordId& id, Item& out);
  // The item's summary, or null. Valid until the next change to the store.
  const ItemSummary* summary(const RecordId& id) const;
  // An event time zone name (ItemSummary::zone), or null for 0 or unknown.
  const PString* zoneName(uint8_t zone) const;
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

  // Private items (spec pim-item-screens "Private records are hidden until
  // the PIN is entered"), and changed occurrences of a private series, are
  // hidden while private records are hidden; summary() and getItem() still
  // find them by id. Hidden when the store is made; kept in RAM only.
  //
  // The rule: what the UI shows skips hidden items (Hidden::Skip, the
  // default); writes and maintenance (positions, emptiness checks, copies,
  // alarms, emptying the trash) pass Hidden::Include, so they never act on
  // part of the data.
  enum class Hidden : uint8_t { Skip, Include };
  void setPrivateShown(bool shown);
  bool privateShown() const { return showPrivate; }
  // True if `s` is private: its own flag, or its series' for a changed
  // occurrence. hiddenPrivate(): and hidden now.
  bool privateItem(const ItemSummary& s) const;
  bool hiddenPrivate(const ItemSummary& s) const { return !showPrivate && privateItem(s); }

  // Queries; none include trashed items except trash(), nor hidden private
  // items unless asked.
  PVector<RecordId> itemsWithRole(uint8_t roleMask) const;
  PVector<RecordId> trash(Hidden hidden = Hidden::Skip) const;
  // Tasks due on `date`, including floating tasks not done and due earlier.
  // A repeating task is due on each date its rule gives after the last one
  // completed or skipped; repeatingTasksDue() also gives its missed date.
  PVector<RecordId> tasksDueOn(uint32_t date) const;
  // Events, single or repeating, with an occurrence covering `date`.
  PVector<RecordId> eventsOn(uint32_t date) const;
  // Notes in one notebook in manual order.
  PVector<RecordId> notesInNotebook(const RecordId& notebook, Hidden hidden = Hidden::Skip) const;
  // Moves a note just before `before` in its notebook, or to the end if
  // `before` is all zeros; hidden notes keep their places. Trashed notes can't be moved. If a write fails while
  // the notebook is being spaced out, the order may be left partly changed.
  bool moveNoteBefore(const RecordId& id, const RecordId& before);
  // `visit` must not change the store.
  void forEachItem(const std::function<void(const ItemSummary&)>& visit, Hidden hidden = Hidden::Skip) const;
  // An item a query may give: not trashed, and not hidden unless included.
  bool listed(const ItemSummary& s, Hidden hidden = Hidden::Skip) const {
    return !s.is(ItemSummary::kTrashed) && (hidden == Hidden::Include || !hiddenPrivate(s));
  }
  size_t itemCount() const { return items.size(); }  // including deleted ones
  // Changes with every write except settings, on open, and with
  // setPrivateShown(): a cache of what
  // items, links or notebooks give is stale when this differs.
  uint32_t contentVersion() const { return contentWrites; }

  // Settings records (docs/pim-record-format.md, "0x14 Settings"): one per
  // area, fields kept as raw tagged values.
  bool readSettings(uint8_t area, PVector<RawField>& out) const;
  // Doesn't change contentVersion(): settings aren't items.
  bool writeSettings(uint8_t area, const PVector<RawField>& fields);
  // The stored label, or empty: the screens then show their own default.
  PString customLabel(int index) const;  // index 0-3
  bool setCustomLabel(int index, const PString& label);
  RecordId defaultNotebook() const;
  bool setDefaultNotebook(const RecordId& notebook);  // must exist

  // Notebooks (spec pim-organisation, design D5). An item whose notebook no
  // longer exists counts as being in the default notebook.
  bool createNotebook(const PString& name, const RecordId& parent, RecordId& outId);
  bool renameNotebook(const RecordId& id, const PString& name);
  // Moves a notebook under `parent` (all zeros = top level), just before the
  // sibling `before` or last if `before` is all zeros. Refuses a cycle. Like
  // moveNoteBefore(), a failed write while spacing out may leave order changed.
  bool moveNotebook(const RecordId& id, const RecordId& parent, const RecordId& before);
  // Only an empty notebook that is not the default can be deleted. Trashed
  // items don't count; restored, they show in the default notebook.
  bool deleteNotebook(const RecordId& id);
  const Notebook* notebook(const RecordId& id) const;
  PVector<RecordId> childNotebooks(const RecordId& parent) const;  // in order
  PVector<RecordId> notebookPath(const RecordId& id) const;        // top level first
  // Items in a notebook and, unless `onlyThis`, every notebook below it.
  PVector<RecordId> itemsInNotebook(const RecordId& id, uint8_t roleMask = 0xFF, bool onlyThis = false,
                                    Hidden hidden = Hidden::Skip) const;
  RecordId notebookOf(const ItemSummary& item) const;  // none for a project or file

  // Links (spec pim-links, design D6). Queries leave out links whose other
  // end is missing or trashed, and links of unknown types. Where synced
  // copies disagree (two parents, two tags of one name), the lowest record
  // ID wins, so every copy chooses the same.
  bool attach(const RecordId& to, const RecordId& attached);
  bool removeLink(const RecordId& link);
  PVector<LinkView> linksOf(const RecordId& id) const;
  // Whether the item has a visible Attached link; allocates nothing.
  bool hasAttached(const RecordId& id) const;
  // Makes `child` a subtask of `parent`, just before the subtask `before` or
  // last; a subtask already under another parent moves. Both must be tasks.
  // A failed write while spacing out may leave the order partly changed.
  bool addSubtask(const RecordId& parent, const RecordId& child, const RecordId& before);
  bool removeFromParent(const RecordId& child);
  PVector<RecordId> subtasks(const RecordId& parent, Hidden hidden = Hidden::Skip) const;  // in order
  RecordId parentOf(const RecordId& child) const;                                          // all zeros if none
  Progress progress(const RecordId& parent) const;

  // Projects and attachments (pim-projects D3, D6). A member is a task,
  // event, note or contact, never a project or a file; at most one
  // InProject link per pair, though synced copies may make two, which count
  // once and are removed together. A file has one AttachmentOf link to a
  // note; if synced copies made several, the lowest link ID counts. Deleting
  // a note deletes its files (deleteItem). The queries give visible items
  // in no particular order. attachFile has no device caller in v1 (the hub
  // attaches files); it keeps the format's rule and serves the tests.
  bool addToProject(const RecordId& member, const RecordId& project);
  bool removeFromProject(const RecordId& member, const RecordId& project);
  bool attachFile(const RecordId& file, const RecordId& note);
  PVector<RecordId> projectsOf(const RecordId& member) const;
  PVector<RecordId> membersOf(const RecordId& project) const;
  PVector<RecordId> attachmentsOf(const RecordId& note) const;
  // A file item's file name (field 1536) and size (1537, used only as 8
  // bytes with the top bit clear, else 0), read from its card without
  // building an Item. False if it can't be read.
  bool fileFields(const RecordId& file, PString& name, uint64_t& size);

  // Tags (spec pim-organisation): names are unique ignoring ASCII case.
  bool tagItem(const RecordId& item, const PString& name);
  bool untagItem(const RecordId& item, const RecordId& tag);
  const Tag* tag(const RecordId& id) const;
  RecordId findTag(const PString& name) const;  // all zeros if none
  PVector<RecordId> tagsOf(const RecordId& item) const;
  PVector<RecordId> itemsWithTag(const RecordId& tag) const;
  PVector<RecordId> allTags() const;  // in no particular order

  // Finds items with every word of `query` in the title or body, in any
  // order (spec pim-store). Words are split on ASCII spaces, tabs and line
  // breaks; ASCII letters ignore case, other text is compared byte for byte
  // (no Unicode case folding or normalisation). Title matches come first,
  // then body matches; each group newest change first. Bodies outside the
  // cache are read from the card, so with many of them this is slow; the
  // search screens run it on the loop task for now (pim-apps-ui D34).
  PVector<SearchHit> search(const PString& query);
  // Items with a created, changed or completed time (`kinds`, TimeKind bits)
  // in [from, to], each once, in time order. Uses a sorted index, so only
  // entries in the range are visited; `visited` reports how many, for tests.
  PVector<TimedItem> itemsByTime(uint8_t kinds, int64_t from, int64_t to, bool newestFirst,
                                 size_t* visited = nullptr) const;

  // Backups (spec pim-store, design D14): compacted copies of the log in
  // <dir>/backups/, named YYYY-MM-DD-HHMMSS.log from the caller's local date
  // and time, so names sort by time; backups taken before a firmware
  // install end in -update.log. Regular backups keep the newest kMaxBackups
  // and update backups the newest kMaxUpdateBackups, so repeated install
  // attempts can't push out regular ones.
  enum class BackupKind : uint8_t { Regular, BeforeUpdate };
  static constexpr size_t kMaxBackups = 4;
  static constexpr size_t kMaxUpdateBackups = 2;
  // Writes a backup and removes the oldest of its kind beyond the limit.
  // Fails if a backup with the same name exists. An update must not install
  // if this fails.
  bool backupNow(uint32_t localDate, uint32_t localSeconds, BackupKind kind = BackupKind::Regular);
  // Call after open(): writes a regular backup unless the newest regular one
  // is less than 7 days older than `localDate`, or dated later. False only if
  // a needed backup failed.
  bool backupIfDue(uint32_t localDate, uint32_t localSeconds);
  // File names of the complete backups of both kinds, newest first.
  PVector<PString> backups();
  // The size of backup `name` (one of backups()); false if it can't be read.
  bool backupSize(const PString& name, uint64_t& bytes);
  // Checks `name` (one of backups()) is undamaged, saves the current store as
  // a backup, then writes the backup's records into the live log as new
  // versions from this copy, streamed (hub-sync design D15): FromBackup
  // writes every record and deletes the ones the backup lacks; Latest writes
  // only records deleted or missing here. Every restored field is stamped at
  // its new version; the copy ID stays. Ends with a reopen and a compaction.
  // Call ensureDefaultNotebook() again. A file restore.unfinished marks the
  // writing until it ends; OpenResult::restoreUnfinished reports one left.
  enum class RestoreMode : uint8_t { FromBackup, Latest };
  enum class RestoreStatus : uint8_t {
    Done,
    Refused,      // nothing written: not listed, damaged, or no safety backup
    Unfinished,   // stopped part way: restore again to finish
    Uncompacted,  // all written, but the final compaction failed
  };
  RestoreStatus restoreBackup(const PString& name, uint32_t localDate, uint32_t localSeconds,
                              RestoreMode mode = RestoreMode::FromBackup);

  // Sync (hub-sync, docs/pim-sync-protocol.md). The session holds edits,
  // compaction and backups while it runs.
  // This copy's own vector entry: its clock (record format "Sync file").
  uint64_t ownVersion() const { return versions.last(); }
  SyncPeers& syncPeers() { return peers; }
  // IDs of the winning records to send to a receiver holding `vector`, in
  // ascending version order (protocol "What to send"); settings only for
  // `areas`, and once more for those not in `previousAreas`.
  PVector<RecordId> idsToSend(const KnowledgeVector& vector, const PVector<uint8_t>& areas,
                              const PVector<uint8_t>& previousAreas) const;
  // The winning entry of `id` as stored: recordSize() bytes into `dest`.
  uint32_t recordSize(const RecordId& id) const;
  bool readRecord(const RecordId& id, uint8_t* dest);
  // The winning entry's version and origin; false if `id` isn't held.
  bool recordVersion(const RecordId& id, uint64_t& version, CopyId& origin) const;
  // True if an entry's time part is more than 24 h past `trustedMs` (0:
  // unknown, never ahead).
  static bool clockAhead(const uint8_t* entries, size_t len, int64_t trustedMs);
  enum class ApplyStatus : uint8_t { Ok, ClockAhead, Damaged, Failed };
  struct ApplyReport {
    uint32_t written = 0;
    bool settingsChanged = false;  // the session reloads PimService's settings
    bool pinChanged = false;       // private items were hidden again
  };
  // Writes a received batch: each entry newer than the one held, unchanged,
  // with one card sync and one time-index rebuild; then raises `vector` for
  // every entry. Nothing is written unless it returns Ok. Damaged: a bad
  // entry, a settings record outside `areas` (or with a non-standard ID), or
  // a vector that would pass 256 origins. After any written batch the session
  // must reload PimService's settings and reset its next-event and wake
  // cursors: cached copies would write old values back at newer versions.
  ApplyStatus applyBatch(const uint8_t* entries, size_t len, int64_t trustedMs, const PVector<uint8_t>& areas,
                         KnowledgeVector& vector, ApplyReport* report = nullptr);
  // First session of a pairing (design D8): deletes, without markers, every
  // synced record covered by `hubVector` whose ID isn't in the `count` IDs
  // at `listed` (sorted here, in place). Settings count only for `areas`. On false the session must not
  // count as the pairing's first one done, so the next session repeats it.
  bool dropUnlisted(RecordId* listed, size_t count, const KnowledgeVector& hubVector, const PVector<uint8_t>& areas);
  bool dropUnlisted(PVector<RecordId>& listed, const KnowledgeVector& hubVector, const PVector<uint8_t>& areas) {
    return dropUnlisted(listed.data(), listed.size(), hubVector, areas);
  }
  // A new copy ID through a compaction, and every pairing dropped (D16).
  bool resetSyncIdentity();

  // Repeats (spec pim-recurrence, design D9). Occurrences overlapping
  // [from, to], single events included, ordered by date then time; a series
  // leaves out excluded dates and dates replaced by changed occurrences.
  // Call it once per view (a month, not each day); the result grows with
  // the range, so keep ranges to weeks or months. Alarms pass
  // Hidden::Include: private events ring while hidden (design D16).
  PVector<Occurrence> eventOccurrences(uint32_t from, uint32_t to, Hidden hidden = Hidden::Skip) const;
  // Deletes one occurrence: its date is excluded from the series (and a
  // changed occurrence on that date is deleted).
  bool deleteOccurrence(const RecordId& series, uint32_t date);
  // A copy of the series as a single event on `date`, to edit and pass to
  // changeOccurrence().
  bool occurrenceTemplate(const RecordId& series, uint32_t date, Item& out);
  // Creates `changed` as a separate event linked to the series in place of
  // its occurrence on `date`.
  bool changeOccurrence(const RecordId& series, uint32_t date, Item& changed);
  // After the whole series moved: its changed occurrences replace the moved
  // dates, `move` giving each original date's new date.
  bool shiftOccurrences(const RecordId& series, const std::function<uint32_t(uint32_t)>& move);
  TaskDue taskDue(const RecordId& task, uint32_t today) const;
  // True if `id` is a series or repeating task the repeat index holds.
  bool hasRepeat(const RecordId& id) const { return repeatOf(id) != nullptr; }
  // The occurrences of one listed event that touch [from, to], in its own
  // zone, in start order, as eventOccurrences() gives them: a series' dates
  // without excluded and replaced ones, merged with its listed changed
  // occurrences (on one date, changed ones first); a single event once,
  // unless it is a changed occurrence whose series is in the trash. A
  // changed occurrence with a rule of its own is walked as a series. Stops
  // when `visit` returns false.
  using OccurrenceVisit = bool (*)(const Occurrence& occurrence, void* context);
  void visitOccurrences(const RecordId& event, uint32_t from, uint32_t to, OccurrenceVisit visit, void* context) const;
  // Offers the same occurrences that start on or before `date`, latest first
  // (looking back as previousOccurrence() does), until `accept` returns
  // true; `out` then holds it. False if none was accepted.
  bool lastOccurrence(const RecordId& event, uint32_t date, OccurrenceVisit accept, void* context,
                      Occurrence& out) const;
  struct RepeatingTask {
    RecordId task{};
    TaskDue due;
  };
  // The calendar's tasks from `from` to `to` (inclusive), in no particular
  // order: each dated task on its due date, done or not; a repeating task on
  // each rule date after the last one handled, but before `today` only on
  // the latest missed one; an undone task due earlier, floating or not,
  // also on `today` (spec pim-item-screens "What each Calendar mode
  // shows"). `today` 0: no missed rule and no carrying.
  struct DueTask {
    RecordId task{};
    uint32_t date = 0;     // the due date
    uint32_t shownOn = 0;  // the day it is shown on: `date`, or today when carried
    bool repeating = false;
  };
  PVector<DueTask> tasksDueBetween(uint32_t from, uint32_t to, uint32_t today) const;
  // Target markers (pim-projects D10, D18): each listed project,
  // on its target date from `from` to `to` (inclusive), in no particular
  // order. No notebook filter applies: projects have no notebook.
  struct TargetMarker {
    RecordId project{};
    uint32_t date = 0;
  };
  PVector<TargetMarker> targetsBetween(uint32_t from, uint32_t to) const;
  // Every repeating task that isn't trashed, with its missed and next dates.
  PVector<RepeatingTask> repeatingTasksDue(uint32_t today) const;
  // Completes or skips the missed occurrence if there is one, else the next.
  bool handleTaskOccurrence(const RecordId& task, uint32_t today, bool completed);

  // The one-time tidy of tasks-without-notebooks (design D4; record format
  // "The one-time tidy"): splits note-and-task and task-and-contact items
  // into the item and a linked task, and zeros tag 6 of tasks, projects and
  // files. tidyWork() lists what is to do (PSRAM, 17 bytes a step; empty
  // when nothing is), over every item, trashed and hidden ones too; the
  // caller then runs tidyStep() on each, so it can take the store lock and
  // feed the watchdog per step. A step writes only what differs, its item
  // last, so a cut-off run is finished by the next. False: a write failed
  // (lastError()) and the item is left for the next run. tidyTasks() does
  // it all and returns the failed steps.
  struct TidyStep {
    enum Kind : uint8_t { Split, ClearNotebook };
    RecordId id{};
    Kind kind = Split;
  };
  PVector<TidyStep> tidyWork() const;
  bool tidyStep(const TidyStep& step);
  uint32_t tidyTasks();

  // Compacts if the log's thresholds say so (D2). Returns true if it ran.
  bool compactIfNeeded(int64_t* tookMs = nullptr);
  // Compacts now, whatever the thresholds say (the debug sample command).
  bool compactNow(int64_t* tookMs = nullptr);

 private:
  struct Loader;
  friend struct Loader;
  struct Restorer;
  friend struct Restorer;

  template <typename V>
  using IdMap = std::unordered_map<RecordId, V, RecordIdHash, std::equal_to<RecordId>,
                                   PsramAllocator<std::pair<const RecordId, V>>>;
  using SettingsMap = std::unordered_map<uint8_t, PVector<RawField>, std::hash<uint8_t>, std::equal_to<uint8_t>,
                                         PsramAllocator<std::pair<const uint8_t, PVector<RawField>>>>;

  bool readItem(const RecordId& id, bool withBody, Item& out);
  bool writeItem(Item& item, bool validate);
  void remember(const Item& item);
  void clearMemory();
  void forgetItem(const RecordId& id);
  // The summary of `item`, with its time zone named in zoneNames.
  ItemSummary summaryOf(const Item& item, uint32_t bodyLength);
  void forgetBody(const RecordId& id);
  // `deletedWith`: a labelled marker keeping the record's fields (design D8).
  bool deleteRecord(uint8_t type, const RecordId& id, const RecordId* deletedWith = nullptr);
  // Adds field stamps to an item or settings entry and appends it.
  bool appendStamped(Entry& entry);
  // Markers the sync rule lets compaction drop (design D8).
  PVector<RecordId> expiredMarkers() const;
  void movePin();
  std::string restoreMarkerPath() const { return log.directory() + "/restore.unfinished"; }
  // As at open: `slot` won for `id` (a marker forgets it; `entry` unused).
  // Set `loading` around calls and rebuild the time index after.
  void loadRecord(const LogSlot& slot, const RecordId& id, const uint8_t* entry);
  bool pinField(PVector<uint8_t>& out) const;
  bool setTrashed(const RecordId& id, bool trashed, int64_t at);
  bool appendRecord(Entry& entry);
  bool writeNotebook(const Notebook& notebook);
  bool writeLink(const Link& link);
  // The tidy's IDs: `base` with byte 0 XOR first, first + 2, ... up to 255;
  // the first that is free or holds what can be reused (a task, or a link of
  // `linkType` to `linkTo`). Zero if all are taken.
  RecordId workedOutId(const RecordId& base, unsigned first, uint8_t type, const RecordId& linkTo,
                       uint8_t linkType) const;
  // The tidy's tag 6 clear: tag 6 of the stored entry set to zero, the rest
  // kept byte for byte (design D4). True if there was nothing to do.
  bool clearNotebookField(const RecordId& id);
  // Writes `link` at its worked-out ID unless the same link is there.
  bool writeTidyLink(Link& link, const RecordId& base, unsigned first);
  void rememberLink(const Link& link);
  void forgetLink(const RecordId& id);
  bool deleteLink(const RecordId& id, const RecordId* deletedWith = nullptr);
  // True if `id` names a listed() item, or a tag. Writes pass
  // Hidden::Include: they refuse trashed items only.
  bool visible(const RecordId& id, Hidden hidden = Hidden::Skip) const;
  const Link* linkBetween(const RecordId& from, const RecordId& to, LinkType type) const;
  const Link* parentLink(const RecordId& child) const;
  // The file's AttachmentOf link that counts (lowest ID), or null.
  const Link* attachmentLink(const RecordId& file) const;
  RecordId notebookOf(const ItemSummary& item, const RecordId& fallback) const;
  // What the store keeps for a repeating item whose rule parses.
  struct RepeatInfo {
    RepeatRule rule;
    uint32_t start = 0;     // event start date, or else the task due date
    uint32_t spanDays = 0;  // an event's extra days
    uint32_t lastHandled = 0;
    PVector<uint32_t> excluded;
  };
  void rememberRepeat(const Item& item);
  // The time index: up to three entries per item, sorted by time. Built in
  // one go after open, then kept up to date item by item. Summary times must
  // change only through remember() and forgetItem(), which update it.
  struct TimeEntry {
    int64_t time;
    const ItemSummary* item;  // map nodes don't move, so the pointer is stable
    uint8_t kind;
  };
  void indexTimes(const ItemSummary& s);
  void unindexTimes(const ItemSummary& s);
  void rebuildTimeIndex();
  bool writeBackupFile(uint32_t localDate, uint32_t localSeconds, BackupKind kind, PString& name);
  // Deletes incomplete backups and the oldest of each kind beyond its limit;
  // never `keepA` or `keepB`.
  void pruneBackups(const PString& keepA, const PString& keepB);
  PVector<PString> backupFiles(bool completeOnly);
  const RepeatInfo* repeatOf(const RecordId& id) const;
  // Takes the ID by value: callers often pass a field of a link this deletes.
  // `takenBy`: the series or note whose deletion takes this item. An item
  // taken this way takes no occurrences; a taken note still takes its files.
  bool deleteItem(RecordId id, bool seriesGoing, const RecordId* takenBy = nullptr);
  const Link* occurrenceLinkOf(const RecordId& changed) const;
  bool producesDate(const RecordId& series, uint32_t date) const;
  // Appends the series' dates replaced by changed occurrences to `out`.
  void replacedDates(const RecordId& series, PVector<uint32_t>& out) const;
  // The dates a series doesn't give: excluded ones in [lower, upper], and
  // those replaced by changed occurrences (trashed or hidden ones too).
  void skipDates(const RecordId& series, PVector<uint32_t>& out, uint32_t lower = 0, uint32_t upper = UINT32_MAX) const;
  // A series' listed changed occurrences, in no order, less any with a rule
  // of its own.
  void changedOccurrences(const RecordId& series, PVector<Occurrence>& out) const;
  int64_t now() { return clock.nowMs(); }
  int64_t nextNotePosition(const RecordId& notebook) const;

  VersionClock versions;
  Log log;
  WallClock& clock;
  RandomSource& random;
  FileSystem& fs;  // for backups; the log owns the record files
  SyncPeers peers;
  IdMap<ItemSummary> items;
  // ItemSummary::zone - 1: the distinct names seen, which only grow until the
  // store reopens; past 255, further zones show as floating.
  PVector<PString> zoneNames;
  IdMap<Notebook> notebooks;
  IdMap<Tag> tags;
  IdMap<Link> links;
  IdMap<PVector<RecordId>> linksFrom;  // item or tag ID -> link IDs
  IdMap<PVector<RecordId>> linksTo;
  IdMap<PString> bodies;  // within textBudget
  IdMap<RepeatInfo> repeats;
  PVector<TimeEntry> times;
  bool loading = false;  // the time index is rebuilt after open, not per record
  uint32_t contentWrites = 0;
  bool showPrivate = false;
  SettingsMap settings;
  size_t textBudget = kDefaultTextBudget;
  size_t bodyBytes = 0;
  ItemError error = ItemError::None;
  ItemSavedHook itemSaved;
  NameSavedHook notebookNamed;
};

RecordId settingsId(uint8_t area);

}  // namespace pim
