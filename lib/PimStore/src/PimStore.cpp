#include "PimStore.h"

#include <algorithm>

namespace pim {

namespace {

constexpr uint8_t kStoreSettingsArea = 1;
constexpr uint16_t kDefaultNotebookTag = 1;
constexpr uint16_t kCustomLabelTag = 2;  // to 5
constexpr int64_t kNoteGap = 1024;       // room to place notes between others

constexpr int64_t kMarkerKeepMs = 30LL * 24 * 60 * 60 * 1000;  // design D8
// The PIN (record format, areas 7 and 13; hub-sync design D13).
constexpr uint8_t kSecurityArea = 7;
constexpr uint16_t kOldPinTag = 4;
constexpr uint8_t kSharedSecurityArea = 13;
constexpr uint16_t kPinTag = 1;

size_t encodedSize(const Entry& e) {
  size_t size = kEntryMinSize;
  for (const Field& f : e.fields) size += kFieldHeaderSize + f.value.size();
  return size;
}

const RawField* findField(const PVector<RawField>& fields, uint16_t tag) {
  const RawField* found = nullptr;
  for (const RawField& f : fields) {
    if (f.tag == tag) found = &f;  // the last one counts
  }
  return found;
}

void setField(PVector<RawField>& fields, uint16_t tag, const uint8_t* data, size_t len) {
  fields.erase(std::remove_if(fields.begin(), fields.end(), [&](const RawField& f) { return f.tag == tag; }),
               fields.end());
  if (len == 0) return;  // empty text is left out
  RawField f;
  f.tag = tag;
  f.value.assign(data, data + len);
  fields.push_back(std::move(f));
}

// The file role and fields 1536-1540, which never change once written (D6).
bool sameFileFields(const Item& a, const Item& b) {
  if (a.has(kRoleFile) != b.has(kRoleFile)) return false;
  const auto fileField = [](const RawField& f) { return f.tag >= kFileNameTag && f.tag <= kFileLastTag; };
  auto i = a.unknown.begin();
  auto j = b.unknown.begin();
  while (true) {
    i = std::find_if(i, a.unknown.end(), fileField);
    j = std::find_if(j, b.unknown.end(), fileField);
    if (i == a.unknown.end() || j == b.unknown.end()) return i == a.unknown.end() && j == b.unknown.end();
    if (i->tag != j->tag || i->value != j->value) return false;
    ++i;
    ++j;
  }
}

ItemSummary summarise(const Item& item, uint32_t bodyLength) {
  ItemSummary s;
  s.id = item.id;
  s.notebook = item.notebook;
  s.title = item.title;
  s.created = item.created;
  s.changed = item.changed;
  s.notePosition = item.notePosition;
  s.completedAt = item.completedAt.value_or(0);
  // A project with no task role uses the task slots (pim-projects D10).
  const bool projectOnly = item.has(kRoleProject) && !item.has(kRoleTask);
  s.dueDate = projectOnly ? item.projectTarget.value_or(0) : item.dueDate.value_or(0);
  s.startDate = item.has(kRoleEvent) ? item.startDate : 0;
  s.endDate = item.has(kRoleEvent) ? item.endDate.value_or(item.startDate) : 0;
  s.bodyLength = bodyLength;
  s.startTime = item.startTime.value_or(ItemSummary::kNoTime);
  s.endTime = item.endTime.value_or(ItemSummary::kNoTime);
  if (item.has(kRoleContact)) {
    s.birthday = item.birthday ? static_cast<uint16_t>(*item.birthday % 10000) : 0;
    s.anniversary = item.anniversary ? static_cast<uint16_t>(*item.anniversary % 10000) : 0;
    // The title is the display name (design D4): "First Last" ends with " Last".
    const size_t title = item.title.size();
    const size_t last = item.lastName.size();
    if (last > 0 && title > last + 1 && title - last <= 0xFF && item.title[title - last - 1] == ' ' &&
        std::equal(item.lastName.begin(), item.lastName.end(), item.title.begin() + (title - last))) {
      s.lastNameAt = static_cast<uint8_t>(title - last);
    }
  }
  s.roles = item.roles;
  s.priority = item.priority;
  if (item.done) s.flags |= ItemSummary::kDone;
  if (projectOnly && item.shownProjectStatus() == ProjectStatus::Done) s.flags |= ItemSummary::kDone;
  if (projectOnly && item.shownProjectStatus() == ProjectStatus::InProgress) s.flags |= ItemSummary::kStarted;
  if (item.floating) s.flags |= ItemSummary::kFloating;
  if (item.allDay) s.flags |= ItemSummary::kAllDay;
  if (item.isPrivate) s.flags |= ItemSummary::kPrivate;
  if (!item.repeatRule.empty()) s.flags |= ItemSummary::kRepeats;
  if (item.has(kRoleEvent) && !item.alarms.empty()) s.flags |= ItemSummary::kAlarms;
  if (item.trashedAt) {
    s.flags |= ItemSummary::kTrashed;
    s.trashedAt = *item.trashedAt;
  }
  return s;
}

}  // namespace

RecordId settingsId(uint8_t area) {
  RecordId id{};
  id[15] = area;
  return id;
}

// Builds the in-memory indexes from the log scan, without a second read.
struct PimStore::Loader final : RecordVisitor {
  explicit Loader(PimStore& store) : store(store) {}

  // A newer version of an ID replaces the one seen before it; a deletion
  // marker (or flags this version doesn't know) removes it.
  void onRecord(const LogSlot& slot, const RecordId& id, const uint8_t* entry) override {
    const EntryHeader header = headerOf(slot, id);
    if (slot.type == kTypeItem) {
      store.forgetItem(id);
      if (slot.flags != 0) return;
      const uint32_t length = bodyLength(entry, header);
      Item item;
      damagedFields += decodeItem(entry, header, store.bodyBytes + length <= store.textBudget, item);
      store.items[id] = store.summaryOf(item, length);
      store.rememberRepeat(item);
      if (!item.body.empty()) {
        store.bodyBytes += item.body.size();
        store.bodies[id] = std::move(item.body);
      }
    } else if (slot.type == kTypeNotebook) {
      store.notebooks.erase(id);
      if (slot.flags != 0) return;
      Notebook notebook;
      damagedFields += decodeNotebook(entry, header, notebook);
      store.notebooks[id] = std::move(notebook);
    } else if (slot.type == kTypeTag) {
      store.tags.erase(id);
      if (slot.flags != 0) return;
      Tag tag;
      damagedFields += decodeTag(entry, header, tag);
      store.tags[id] = std::move(tag);
    } else if (slot.type == kTypeLink) {
      store.forgetLink(id);
      if (slot.flags != 0) return;
      Link link;
      damagedFields += decodeLink(entry, header, link);
      store.rememberLink(link);
    } else if (slot.type == kTypeSettings && id == settingsId(id[15])) {
      store.settings.erase(id[15]);
      if (slot.flags != 0) return;
      PVector<RawField> fields;
      FieldReader reader(entry, header.size);
      FieldRef ref;
      while (reader.next(ref)) {
        RawField f;
        f.tag = ref.tag;
        f.value.assign(entry + ref.offset, entry + ref.offset + ref.length);
        fields.push_back(std::move(f));
      }
      store.settings[id[15]] = std::move(fields);
    }
  }

  PimStore& store;
  uint32_t damagedFields = 0;
};

PimStore::PimStore(FileSystem& fs, WallClock& clock, RandomSource& random, std::string dir)
    : versions(clock),
      log(fs, versions, random, std::move(dir)),
      clock(clock),
      random(random),
      fs(fs),
      peers(fs, versions, log.directory()) {}

void PimStore::loadRecord(const LogSlot& slot, const RecordId& id, const uint8_t* entry) {
  Loader loader(*this);
  loader.onRecord(slot, id, entry);
}

ItemSummary PimStore::summaryOf(const Item& item, const uint32_t bodyLength) {
  ItemSummary s = summarise(item, bodyLength);
  if (!item.has(kRoleEvent) || item.timeZone.empty()) return s;
  const auto found = std::find(zoneNames.begin(), zoneNames.end(), item.timeZone);
  if (found != zoneNames.end()) {
    s.zone = static_cast<uint8_t>(found - zoneNames.begin() + 1);
  } else if (zoneNames.size() < 0xFF) {
    zoneNames.push_back(item.timeZone);
    s.zone = static_cast<uint8_t>(zoneNames.size());
  }
  return s;
}

const PString* PimStore::zoneName(const uint8_t zone) const {
  return zone != 0 && zone <= zoneNames.size() ? &zoneNames[zone - 1] : nullptr;
}

void PimStore::clearMemory() {
  items.clear();
  zoneNames.clear();
  bodies.clear();
  repeats.clear();
  times.clear();
  notebooks.clear();
  tags.clear();
  links.clear();
  linksFrom.clear();
  linksTo.clear();
  settings.clear();
  bodyBytes = 0;
}

PimStore::OpenResult PimStore::open() {
  clearMemory();
  OpenResult result;
  Loader loader(*this);
  loading = true;
  result.log = log.open(&loader);
  loading = false;
  ++contentWrites;
  result.damagedFields = loader.damagedFields;
  if (result.log.status == Log::OpenStatus::Failed) {
    clearMemory();  // the scan may have stopped part way
    return result;
  }
  rebuildTimeIndex();
  result.restoreUnfinished = fs.exists(restoreMarkerPath().c_str());
  peers.open(log.copyId());  // on failure sync is refused, nothing else
  if (writable()) {
    movePin();
    result.purged = purgeTrash();
    result.compacted = compactIfNeeded(&result.compactMs);
  }
  return result;
}

void PimStore::forgetItem(const RecordId& id) {
  auto it = items.find(id);
  if (it != items.end() && !loading) unindexTimes(it->second);
  items.erase(id);
  repeats.erase(id);
  forgetBody(id);
}

void PimStore::forgetBody(const RecordId& id) {
  auto body = bodies.find(id);
  if (body == bodies.end()) return;
  bodyBytes -= body->second.size();
  bodies.erase(body);
}

void PimStore::remember(const Item& item) {
  forgetBody(item.id);
  auto old = items.find(item.id);
  if (old != items.end()) unindexTimes(old->second);
  ItemSummary& s = items[item.id];
  s = summaryOf(item, static_cast<uint32_t>(item.body.size()));
  indexTimes(s);
  rememberRepeat(item);
  if (!item.body.empty() && bodyBytes + item.body.size() <= textBudget) {
    bodies[item.id] = item.body;
    bodyBytes += item.body.size();
  }
}

bool PimStore::readItem(const RecordId& id, bool withBody, Item& out) {
  const LogSlot* slot = log.find(id);
  if (slot == nullptr || slot->type != kTypeItem || slot->flags != 0) return false;
  PsramBuffer bytes(slot->size);
  if (!bytes.ok() || !log.readRaw(*slot, bytes.data())) return false;
  decodeItem(bytes.data(), headerOf(*slot, id), withBody, out);
  return true;
}

bool PimStore::fileFields(const RecordId& file, PString& name, uint64_t& size) {
  name.clear();
  size = 0;
  const LogSlot* slot = log.find(file);
  if (slot == nullptr || slot->type != kTypeItem || slot->flags != 0) return false;
  PsramBuffer bytes(slot->size);
  if (!bytes.ok() || !log.readRaw(*slot, bytes.data())) return false;
  FieldReader reader(bytes.data(), slot->size);
  FieldRef ref;
  while (reader.next(ref)) {  // the last field with a tag counts, as rawField()
    const uint8_t* value = bytes.data() + ref.offset;
    if (ref.tag == kFileNameTag) {
      name.assign(reinterpret_cast<const char*>(value), ref.length);
    } else if (ref.tag == kFileSizeTag) {
      size = 0;
      if (ref.length == 8 && (value[7] & 0x80) == 0) {
        for (int i = 7; i >= 0; --i) size = size << 8 | value[i];
      }
    }
  }
  return true;
}

// Trash, restore and note moves change only fields the store manages, so they
// skip validation: an old record with a bad value can still be moved.
bool PimStore::writeItem(Item& item, bool validate) {
  error = ItemError::None;
  if (!writable()) return false;
  normaliseItem(item);
  if (validate) {
    error = validateItem(item);
    if (error != ItemError::None) return false;
  }
  {
    Entry entry;  // freed before remember() copies the body into the cache
    if (!encodeItem(item, entry)) {
      error = ItemError::TooLarge;
      return false;
    }
    if (!appendStamped(entry)) {
      if (encodedSize(entry) > kEntryMaxSize) error = ItemError::TooLarge;  // with its stamps
      return false;
    }
  }
  ++contentWrites;
  remember(item);
  return true;
}

bool PimStore::createItem(Item& item, const Item* copiedFrom) {
  item.id = newRecordId(random);
  item.created = item.changed = now();
  item.trashedAt.reset();
  if (isZeroId(item.notebook)) item.notebook = defaultNotebook();
  if (item.has(kRoleNote) && item.notePosition == 0) item.notePosition = nextNotePosition(item.notebook);
  if (writeItem(item, true)) {
    if (itemSaved) itemSaved(copiedFrom, item);
    return true;
  }
  item.id = RecordId{};
  return false;
}

bool PimStore::saveItem(Item& item) {
  const ItemSummary* current = summary(item.id);
  if (current == nullptr) return false;
  item.created = current->created;
  item.changed = now();
  // The trash state changes only through trashItem() and restoreItem().
  if (current->is(ItemSummary::kTrashed)) {
    item.trashedAt = current->trashedAt;
  } else {
    item.trashedAt.reset();
  }
  Item before;
  const bool fileInvolved = current->has(kRoleFile) || item.has(kRoleFile);
  const bool hasBefore = (itemSaved || fileInvolved) && readItem(item.id, true, before);
  if (fileInvolved && !hasBefore) {  // the read failed; nothing to compare with
    error = ItemError::None;
    return false;
  }
  if (fileInvolved && !sameFileFields(before, item)) {
    error = ItemError::FileChanged;
    return false;
  }
  if (!writeItem(item, true)) return false;
  if (itemSaved) itemSaved(hasBefore ? &before : nullptr, item);
  return true;
}

bool PimStore::getItem(const RecordId& id, Item& out) { return summary(id) != nullptr && readItem(id, true, out); }

const ItemSummary* PimStore::summary(const RecordId& id) const {
  auto it = items.find(id);
  return it == items.end() ? nullptr : &it->second;
}

bool PimStore::getBody(const RecordId& id, PString& out) {
  auto cached = bodies.find(id);
  if (cached != bodies.end()) {
    out = cached->second;
    return true;
  }
  const ItemSummary* s = summary(id);
  if (s == nullptr) return false;
  if (s->bodyLength == 0) {
    out.clear();
    return true;
  }
  Item item;
  if (!readItem(id, true, item)) return false;
  out = std::move(item.body);
  return true;
}

bool PimStore::setTrashed(const RecordId& id, bool trashed, int64_t at) {
  Item item;
  if (!readItem(id, true, item)) return false;
  if (trashed) {
    item.trashedAt = at;
  } else {
    item.trashedAt.reset();
  }
  return writeItem(item, false);
}

bool PimStore::trashItem(const RecordId& id) {
  const ItemSummary* s = summary(id);
  if (s == nullptr || s->is(ItemSummary::kTrashed)) return false;
  return setTrashed(id, true, now());  // 0 if the time is unknown; see purgeTrash
}

bool PimStore::restoreItem(const RecordId& id) {
  const ItemSummary* s = summary(id);
  if (s == nullptr || !s->is(ItemSummary::kTrashed)) return false;
  return setTrashed(id, false, 0);
}

bool PimStore::appendStamped(Entry& entry) {
  // The stored version's fields are compared (D5): an item is read from the
  // card once; a settings record is rebuilt from memory, which holds it all.
  const LogSlot* slot = log.find(entry.id);
  const bool stored = slot != nullptr && slot->flags == 0 && slot->type == entry.type;
  const EntryHeader header = stored ? headerOf(*slot, entry.id) : EntryHeader{};
  std::vector<uint8_t> kept;
  PsramBuffer bytes(stored && entry.type == kTypeItem ? slot->size : 1);
  if (!bytes.ok()) return false;
  const uint8_t* old = nullptr;
  if (stored && entry.type == kTypeItem) {
    if (!log.readRaw(*slot, bytes.data())) return false;
    old = bytes.data();
  } else if (stored) {
    Entry copy;
    copy.type = entry.type;
    copy.id = entry.id;
    copy.origin = slot->origin;
    copy.version = slot->version;
    auto it = settings.find(entry.id[15]);
    if (it != settings.end()) {
      for (const RawField& f : it->second) {
        Field field;
        field.tag = f.tag;
        field.value.assign(f.value.begin(), f.value.end());
        copy.fields.push_back(std::move(field));
      }
    }
    if (!encodeEntry(copy, kept)) return false;
    old = kept.data();
  }
  const uint64_t version = versions.next();
  entry.origin = log.copyId();
  entry.version = version;
  EntryHeader oldHeader = header;
  oldHeader.size = static_cast<uint32_t>(kept.empty() ? header.size : kept.size());
  stampEntry(entry, old, &oldHeader);
  return log.append(entry, version);
}

bool PimStore::appendRecord(Entry& entry) {
  if (!writable() || !log.append(entry)) return false;
  ++contentWrites;
  return true;
}

bool PimStore::deleteRecord(uint8_t type, const RecordId& id, const RecordId* deletedWith) {
  if (!writable()) return false;
  Entry marker;
  const LogSlot* slot = deletedWith != nullptr ? log.find(id) : nullptr;
  if (slot != nullptr && slot->flags == 0 && log.readEntry(*slot, marker)) {
    // The kept fields, then the label in tag order (record format).
    Field label;
    label.tag = kDeletedWithTag;
    label.value.assign(deletedWith->begin(), deletedWith->end());
    auto at = std::find_if(marker.fields.begin(), marker.fields.end(),
                           [](const Field& f) { return f.tag > kDeletedWithTag; });
    marker.fields.insert(at, std::move(label));
    if (encodedSize(marker) > kEntryMaxSize) marker.fields.clear();
  } else {
    marker.fields.clear();  // unreadable: a plain marker still deletes it
  }
  marker.type = type;
  marker.flags = kFlagDeleted;
  marker.id = id;
  if (!log.append(marker)) return false;
  ++contentWrites;
  return true;
}

// Links at either end go first, so a cut part way never leaves a link to a
// deleted item. Other items go only as a series' changed occurrences or a
// note's files (spec pim-links, pim-projects D6).
bool PimStore::deleteItem(const RecordId& id) { return deleteItem(id, false); }

bool PimStore::deleteItem(RecordId id, bool seriesGoing, const RecordId* takenBy) {
  if (summary(id) == nullptr || !writable()) return false;
  // A series takes its changed occurrences (spec pim-recurrence) and a note
  // its files (pim-projects D6). A taken occurrence still takes its files,
  // but takes no occurrences, and a file takes nothing: at most series,
  // occurrence, file, so links in a cycle can't recurse without end.
  const bool takesOccurrences = takenBy == nullptr;
  const bool takesFiles = summary(id)->has(kRoleNote) && !summary(id)->has(kRoleFile);
  if (takesOccurrences || takesFiles) {
    PVector<RecordId> changed;
    PVector<RecordId> files;
    auto incoming = linksTo.find(id);
    if (incoming != linksTo.end()) {
      for (const RecordId& linkId : incoming->second) {
        const Link& link = links.at(linkId);
        if (link.from == id) continue;
        const ItemSummary* from = summary(link.from);
        if (takesOccurrences && link.type == static_cast<uint8_t>(LinkType::OccurrenceOf)) {
          changed.push_back(link.from);
        } else if (takesFiles && link.type == static_cast<uint8_t>(LinkType::AttachmentOf) && from != nullptr &&
                   from->has(kRoleFile) && attachmentLink(link.from) == &link) {
          files.push_back(link.from);
        }
      }
    }
    for (const RecordId& occurrence : changed) {
      if (summary(occurrence) != nullptr && !deleteItem(occurrence, true, &id)) return false;
    }
    // seriesGoing true: a file has no series date to keep free.
    for (const RecordId& file : files) {
      if (summary(file) != nullptr && !deleteItem(file, true, &id)) return false;
    }
  }
  // A deleted changed occurrence must not bring the series' date back.
  if (!seriesGoing) {
    const Link* link = occurrenceLinkOf(id);
    if (link != nullptr && repeatOf(link->to) != nullptr) {
      Item series;
      if (!readItem(link->to, true, series)) return false;
      if (std::find(series.excludedDates.begin(), series.excludedDates.end(), link->originalDate) ==
          series.excludedDates.end()) {
        series.excludedDates.push_back(link->originalDate);
      }
      series.changed = now();
      if (!writeItem(series, false)) return false;
    }
  }
  PVector<RecordId> touching;
  for (const IdMap<PVector<RecordId>>* index : {&linksFrom, &linksTo}) {
    auto it = index->find(id);
    if (it != index->end()) touching.insert(touching.end(), it->second.begin(), it->second.end());
  }
  // Labelled, so the hub can bring them back if the item is kept (design D8).
  for (const RecordId& link : touching) {
    if (links.count(link) != 0 && !deleteLink(link, &id)) return false;
  }
  if (!deleteRecord(kTypeItem, id, takenBy)) return false;
  forgetItem(id);
  return true;
}

// Empties everything, hidden private items too: the user asked for an
// empty trash, and only a count comes back (logged), no titles.
uint32_t PimStore::emptyTrash() {
  PVector<RecordId> trashed = trash(Hidden::Include);
  uint32_t n = 0;
  for (const RecordId& id : trashed) n += deleteItem(id) ? 1 : 0;
  return n;
}

uint32_t PimStore::purgeTrash() {
  const int64_t t = now();
  if (t <= 0) return 0;  // time unknown: never purge early
  PVector<RecordId> due;
  PVector<RecordId> undated;  // trashed while the time was unknown
  for (const auto& entry : items) {
    const ItemSummary& s = entry.second;
    if (!s.is(ItemSummary::kTrashed)) continue;
    if (s.trashedAt <= 0) {
      undated.push_back(entry.first);
    } else if (s.trashedAt + kTrashKeepMs <= t) {
      due.push_back(entry.first);
    }
  }
  for (const RecordId& id : undated) setTrashed(id, true, t);  // the 30 days start now
  uint32_t n = 0;
  for (const RecordId& id : due) n += deleteItem(id) ? 1 : 0;
  return n;
}

void PimStore::forEachItem(const std::function<void(const ItemSummary&)>& visit, const Hidden hidden) const {
  for (const auto& entry : items) {
    if (listed(entry.second, hidden)) visit(entry.second);
  }
}

// A changed occurrence follows its series, so making a series private needs
// no write to each occurrence, and occurrences synced in later follow too.
bool PimStore::privateItem(const ItemSummary& s) const {
  if (s.is(ItemSummary::kPrivate)) return true;
  if (!s.has(kRoleEvent) || s.is(ItemSummary::kRepeats)) return false;
  const Link* series = occurrenceLinkOf(s.id);
  const ItemSummary* parent = series != nullptr ? summary(series->to) : nullptr;
  return parent != nullptr && parent->is(ItemSummary::kPrivate);
}

void PimStore::setPrivateShown(const bool shown) {
  if (shown == showPrivate) return;
  showPrivate = shown;
  ++contentWrites;  // what queries give has changed
}

PVector<RecordId> PimStore::itemsWithRole(uint8_t roleMask) const {
  PVector<RecordId> out;
  forEachItem([&](const ItemSummary& s) {
    if (s.roles & roleMask) out.push_back(s.id);
  });
  return out;
}

PVector<RecordId> PimStore::trash(const Hidden hidden) const {
  PVector<RecordId> out;
  for (const auto& entry : items) {
    const ItemSummary& s = entry.second;
    if (s.is(ItemSummary::kTrashed) && (hidden == Hidden::Include || !hiddenPrivate(s))) out.push_back(entry.first);
  }
  return out;
}

PVector<RecordId> PimStore::tasksDueOn(uint32_t date) const {
  PVector<RecordId> out;
  forEachItem([&](const ItemSummary& s) {
    const uint32_t due = s.taskDueDate();
    if (due == 0) return;
    const RepeatInfo* repeat = repeatOf(s.id);
    if (repeat != nullptr) {
      // A repeating task is due on each date its rule gives, until handled.
      if (date > repeat->lastHandled && nextOccurrence(repeat->rule, repeat->start, date) == date) out.push_back(s.id);
      return;
    }
    const bool carried = s.is(ItemSummary::kFloating) && !s.is(ItemSummary::kDone) && due <= date;
    if (carried || due == date) out.push_back(s.id);
  });
  return out;
}

PVector<PimStore::TargetMarker> PimStore::targetsBetween(uint32_t from, uint32_t to) const {
  PVector<TargetMarker> out;
  if (from == 0 || to < from) return out;
  forEachItem([&](const ItemSummary& s) {
    const uint32_t date = s.targetDate();
    if (date != 0 && date >= from && date <= to && !s.is(ItemSummary::kDone)) out.push_back(TargetMarker{s.id, date});
  });
  return out;
}

PVector<RecordId> PimStore::eventsOn(uint32_t date) const {
  PVector<RecordId> out;
  for (const Occurrence& o : eventOccurrences(date, date)) {
    if (std::find(out.begin(), out.end(), o.item) == out.end()) out.push_back(o.item);
  }
  return out;
}

PVector<RecordId> PimStore::notesInNotebook(const RecordId& notebook, const Hidden hidden) const {
  const RecordId fallback = defaultNotebook();
  PVector<const ItemSummary*> notes;
  forEachItem(
      [&](const ItemSummary& s) {
        if (s.has(kRoleNote) && notebookOf(s, fallback) == notebook) notes.push_back(&s);
      },
      hidden);
  std::sort(notes.begin(), notes.end(), [](const ItemSummary* a, const ItemSummary* b) {
    if (a->notePosition != b->notePosition) return a->notePosition < b->notePosition;
    return a->created != b->created ? a->created < b->created : a->id < b->id;
  });
  PVector<RecordId> out;
  for (const ItemSummary* n : notes) out.push_back(n->id);
  return out;
}

int64_t PimStore::nextNotePosition(const RecordId& notebook) const {
  const RecordId fallback = defaultNotebook();
  int64_t highest = 0;
  forEachItem(
      [&](const ItemSummary& s) {
        if (s.has(kRoleNote) && notebookOf(s, fallback) == notebook) highest = std::max(highest, s.notePosition);
      },
      Hidden::Include);
  return highest + kNoteGap;
}

bool PimStore::moveNoteBefore(const RecordId& id, const RecordId& before) {
  const ItemSummary* moving = summary(id);
  if (moving == nullptr || !moving->has(kRoleNote) || moving->is(ItemSummary::kTrashed) || id == before) {
    return false;
  }
  PVector<RecordId> order = notesInNotebook(notebookOf(*moving), Hidden::Include);
  order.erase(std::remove(order.begin(), order.end(), id), order.end());
  auto at = isZeroId(before) ? order.end() : std::find(order.begin(), order.end(), before);
  if (!isZeroId(before) && at == order.end()) return false;

  auto setPosition = [&](const RecordId& note, int64_t position) {
    Item item;
    if (!readItem(note, true, item)) return false;
    item.notePosition = position;
    return writeItem(item, false);
  };
  const int64_t low = at == order.begin() ? 0 : summary(*(at - 1))->notePosition;
  const int64_t high = at == order.end() ? low + 2 * kNoteGap : summary(*at)->notePosition;
  if (high - low < 2) {
    // No room left between them: space the whole notebook out again.
    int64_t position = kNoteGap;
    for (const RecordId& other : order) {
      if (!setPosition(other, position)) return false;
      position += kNoteGap;
    }
    return moveNoteBefore(id, before);  // there is room now
  }
  return setPosition(id, low + (high - low) / 2);
}

bool PimStore::readSettings(uint8_t area, PVector<RawField>& out) const {
  auto it = settings.find(area);
  if (it == settings.end()) return false;
  out.clear();
  for (const RawField& f : it->second) {
    if (f.tag != kStampsTag) out.push_back(f);
  }
  return true;
}

bool PimStore::writeSettings(uint8_t area, const PVector<RawField>& fields) {
  if (!writable() || area == 0) return false;
  Entry entry;
  entry.type = kTypeSettings;
  entry.id = settingsId(area);
  for (const RawField& f : fields) {
    if (f.tag == kStampsTag) continue;  // read back as an unknown field
    Field field;
    field.tag = f.tag;
    field.value.assign(f.value.begin(), f.value.end());
    entry.fields.push_back(std::move(field));
  }
  std::stable_sort(entry.fields.begin(), entry.fields.end(),
                   [](const Field& a, const Field& b) { return a.tag < b.tag; });
  if (!appendStamped(entry)) return false;
  PVector<RawField>& kept = settings[area];
  kept.clear();
  for (const Field& f : entry.fields) {
    RawField raw;
    raw.tag = f.tag;
    raw.value.assign(f.value.begin(), f.value.end());
    kept.push_back(std::move(raw));
  }
  return true;
}

PString PimStore::customLabel(int index) const {
  if (index < 0 || index > 3) return PString();
  PVector<RawField> fields;
  if (readSettings(kStoreSettingsArea, fields)) {
    const RawField* f = findField(fields, static_cast<uint16_t>(kCustomLabelTag + index));
    if (f != nullptr) return PString(f->value.begin(), f->value.end());
  }
  return PString();
}

bool PimStore::setCustomLabel(int index, const PString& label) {
  if (index < 0 || index > 3) return false;
  PVector<RawField> fields;
  readSettings(kStoreSettingsArea, fields);
  setField(fields, static_cast<uint16_t>(kCustomLabelTag + index), reinterpret_cast<const uint8_t*>(label.data()),
           label.size());
  return writeSettings(kStoreSettingsArea, fields);
}

RecordId PimStore::defaultNotebook() const {
  RecordId id{};
  PVector<RawField> fields;
  if (readSettings(kStoreSettingsArea, fields)) {
    const RawField* f = findField(fields, kDefaultNotebookTag);
    if (f != nullptr && f->value.size() == id.size()) std::copy(f->value.begin(), f->value.end(), id.begin());
  }
  return id;
}

bool PimStore::setDefaultNotebook(const RecordId& id) {
  if (notebook(id) == nullptr) return false;
  PVector<RawField> fields;
  readSettings(kStoreSettingsArea, fields);
  setField(fields, kDefaultNotebookTag, id.data(), id.size());
  return writeSettings(kStoreSettingsArea, fields);
}

bool PimStore::pinField(PVector<uint8_t>& out) const {
  auto shared = settings.find(kSharedSecurityArea);
  auto old = settings.find(kSecurityArea);
  const RawField* f = shared != settings.end() ? findField(shared->second, kPinTag)
                      : old != settings.end()  ? findField(old->second, kOldPinTag)
                                               : nullptr;
  if (f == nullptr) return false;
  out = f->value;
  return true;
}

// A PIN in area 7 moves to area 13 so it reaches paired copies: one set
// before hub-sync, or one set by older firmware after a downgrade (its area 7
// record is then newer than area 13). Area 13 first: a cut between the two
// writes leaves area 7's copy unread.
void PimStore::movePin() {
  auto old = settings.find(kSecurityArea);
  if (old == settings.end() || findField(old->second, kOldPinTag) == nullptr) return;
  const LogSlot* oldSlot = log.find(settingsId(kSecurityArea));
  const LogSlot* sharedSlot = log.find(settingsId(kSharedSecurityArea));
  auto shared = settings.find(kSharedSecurityArea);
  if (shared == settings.end() || (oldSlot != nullptr && sharedSlot != nullptr &&
                                   wins(oldSlot->version, oldSlot->origin, sharedSlot->version, sharedSlot->origin))) {
    PVector<RawField> fields;
    readSettings(kSharedSecurityArea, fields);
    fields.erase(std::remove_if(fields.begin(), fields.end(), [](const RawField& f) { return f.tag == kPinTag; }),
                 fields.end());
    RawField pin;
    pin.tag = kPinTag;
    pin.value = findField(old->second, kOldPinTag)->value;
    fields.insert(std::find_if(fields.begin(), fields.end(), [](const RawField& f) { return f.tag > kPinTag; }),
                  std::move(pin));
    if (!writeSettings(kSharedSecurityArea, fields)) return;
  }
  PVector<RawField> kept;
  readSettings(kSecurityArea, kept);
  kept.erase(std::remove_if(kept.begin(), kept.end(), [](const RawField& f) { return f.tag == kOldPinTag; }),
             kept.end());
  writeSettings(kSecurityArea, kept);
}

bool PimStore::compactIfNeeded(int64_t* tookMs) { return log.shouldCompact() && compactNow(tookMs); }

PVector<RecordId> PimStore::expiredMarkers() const {
  PVector<RecordId> out;
  const int64_t t = clock.nowMs();
  const PVector<Pairing>& pairings = peers.pairings();
  if (pairings.empty() || t <= 0) return out;  // no pairings: markers are kept
  for (const auto& e : log.slots()) {
    const LogSlot& slot = e.second;
    if ((slot.flags & kFlagDeleted) == 0 || static_cast<int64_t>(slot.version >> 16) + kMarkerKeepMs > t) continue;
    if (std::all_of(pairings.begin(), pairings.end(),
                    [&](const Pairing& p) { return vectorGet(p.peerVector, slot.origin) >= slot.version; })) {
      out.push_back(e.first);
    }
  }
  return out;
}

bool PimStore::compactNow(int64_t* tookMs) {
  if (!writable()) return false;
  const int64_t start = now();
  const PVector<RecordId> drop = expiredMarkers();
  const bool ok = log.compact(drop.empty() ? nullptr : &drop);
  if (tookMs != nullptr) *tookMs = now() - start;
  return ok;
}

}  // namespace pim
