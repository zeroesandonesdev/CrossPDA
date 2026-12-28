#include "PimItem.h"

#include <algorithm>
#include <type_traits>

#include "PimRecurrence.h"
#include "PimSync.h"

namespace pim {

namespace {

// Tag numbers from docs/pim-record-format.md, "0x10 Item".
enum ItemTag : uint16_t {
  kTitle = 1,
  kBody = 2,
  kCreated = 3,
  kChanged = 4,
  kRoles = 5,
  kNotebook = 6,
  kPrivate = 7,
  kTrashedAt = 8,
  kRepeatRule = 9,
  kExcludedDate = 10,
  kSourceKind = 32,
  kSourceFrom = 33,
  kSourceDate = 34,
  kSourceReference = 35,
  kNotePosition = 256,
  kDueDate = 512,
  kPriority = 513,
  kDone = 514,
  kCompletedAt = 515,
  kFloating = 516,
  kLastHandled = 517,
  kAllDay = 768,
  kStartDate = 769,
  kStartTime = 770,
  kEndDate = 771,
  kEndTime = 772,
  kTimeZone = 773,
  kLocation = 774,
  kAlarm = 775,
  kFirstName = 1024,
  kLastName = 1025,
  kCompany = 1026,
  kJobTitle = 1027,
  kPhone = 1028,
  kEmail = 1029,
  kStreet = 1030,
  kCity = 1031,
  kRegion = 1032,
  kPostcode = 1033,
  kCountry = 1034,
  kBirthday = 1035,
  kAnniversary = 1036,
  kCustom1 = 1037,  // to kCustom1 + 3
  kProjectStatus = 1280,
  kProjectPriority = 1281,
  kProjectStart = 1282,
  kProjectTarget = 1283,
  kFinishedAt = 1284,
};

struct RoleRange {
  Role role;
  uint16_t first;
  uint16_t last;
};
constexpr RoleRange kRoleRanges[] = {{kRoleNote, 256, 511},      {kRoleTask, 512, 767},      {kRoleEvent, 768, 1023},
                                     {kRoleContact, 1024, 1279}, {kRoleProject, 1280, 1535}, {kRoleFile, 1536, 1791}};

struct Writer {
  std::vector<Field>& fields;

  void bytes(uint16_t tag, const uint8_t* data, size_t len) {
    Field f;
    f.tag = tag;
    f.value.assign(data, data + len);
    fields.push_back(std::move(f));
  }
  void text(uint16_t tag, const PString& s) {
    if (!s.empty()) bytes(tag, reinterpret_cast<const uint8_t*>(s.data()), s.size());
  }
  void uint(uint16_t tag, uint64_t v, int width) {
    uint8_t buf[8];
    for (int i = 0; i < width; ++i) buf[i] = static_cast<uint8_t>(v >> (8 * i));
    bytes(tag, buf, static_cast<size_t>(width));
  }
  void flag(uint16_t tag, bool v) {
    if (v) uint(tag, 1, 1);
  }
  void labelled(uint16_t tag, const LabelledText& t) {
    Field f;
    f.tag = tag;
    f.value.push_back(t.label);
    f.value.insert(f.value.end(), t.text.begin(), t.text.end());
    fields.push_back(std::move(f));
  }
};

uint64_t readUint(const uint8_t* p, uint32_t width) {
  uint64_t v = 0;
  for (uint32_t i = 0; i < width; ++i) v |= static_cast<uint64_t>(p[i]) << (8 * i);
  return v;
}

bool isLeap(uint32_t y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

}  // namespace

bool isValidDate(uint32_t yyyymmdd, bool yearOptional) {
  const uint32_t y = yyyymmdd / 10000;
  const uint32_t m = yyyymmdd / 100 % 100;
  const uint32_t d = yyyymmdd % 100;
  if (y == 0 && !yearOptional) return false;
  if (y > 9999 || m < 1 || m > 12 || d < 1) return false;
  static constexpr uint8_t kDays[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (d > kDays[m - 1]) return false;
  return !(m == 2 && d == 29 && y != 0 && !isLeap(y));
}

namespace {

void clearRoleFields(Item& item, Role role) {
  switch (role) {
    case kRoleNote:
      item.notePosition = 0;
      break;
    case kRoleTask:
      item.dueDate.reset();
      item.priority = 1;
      item.done = false;
      item.completedAt.reset();
      item.floating = false;
      item.lastHandled.reset();
      break;
    case kRoleEvent:
      item.allDay = false;
      item.startDate = 0;
      item.startTime.reset();
      item.endDate.reset();
      item.endTime.reset();
      item.timeZone.clear();
      item.location.clear();
      item.alarms.clear();
      break;
    case kRoleContact:
      item.firstName.clear();
      item.lastName.clear();
      item.company.clear();
      item.jobTitle.clear();
      item.phones.clear();
      item.emails.clear();
      item.street.clear();
      item.city.clear();
      item.region.clear();
      item.postcode.clear();
      item.country.clear();
      item.birthday.reset();
      item.anniversary.reset();
      for (PString& c : item.custom) c.clear();
      break;
    case kRoleProject:
      item.projectStatus.reset();
      item.projectPriority.reset();
      item.projectStart.reset();
      item.projectTarget.reset();
      item.projectFinishedAt.reset();
      break;
    case kRoleFile:  // only raw fields, cleared below
      break;
  }
  for (const RoleRange& r : kRoleRanges) {
    if (r.role != role) continue;
    item.unknown.erase(std::remove_if(item.unknown.begin(), item.unknown.end(),
                                      [&](const RawField& f) { return f.tag >= r.first && f.tag <= r.last; }),
                       item.unknown.end());
  }
}

}  // namespace

void addRole(Item& item, Role role) {
  if (item.has(role)) return;
  clearRoleFields(item, role);
  item.roles |= role;
}

void removeRole(Item& item, Role role) {
  item.roles &= static_cast<uint8_t>(~role);
  normaliseItem(item);
}

void normaliseItem(Item& item) {
  for (const RoleRange& r : kRoleRanges) {
    if (!item.has(r.role)) clearRoleFields(item, r.role);
  }
  if (item.allDay) {
    item.startTime.reset();
    item.endTime.reset();
  }
  // The repeat rule belongs to the task and event roles together.
  if (!item.has(kRoleTask) && !item.has(kRoleEvent)) {
    item.repeatRule.clear();
    item.excludedDates.clear();
  }
  if ((item.roles & kNoNotebookRoles) != 0) item.notebook = RecordId{};
}

void setDone(Item& item, bool done, int64_t now) {
  item.done = done;
  if (done) {
    item.completedAt = now;
  } else {
    item.completedAt.reset();
  }
}

void setProjectStatus(Item& item, ProjectStatus status, int64_t now) {
  const bool wasDone = item.shownProjectStatus() == ProjectStatus::Done;
  item.projectStatus = static_cast<uint8_t>(status);
  if (status != ProjectStatus::Done) {
    item.projectFinishedAt.reset();
  } else if (!wasDone) {
    item.projectFinishedAt = now;
  }
}

const RawField* rawField(const Item& item, uint16_t tag) {
  const RawField* found = nullptr;
  for (const RawField& f : item.unknown) {
    if (f.tag == tag) found = &f;
  }
  return found;
}

ItemError validateItem(const Item& item) {
  for (uint32_t d : item.excludedDates) {
    if (!isValidDate(d)) return ItemError::BadDate;
  }
  // A rule repeats from the event start, or else from the task due date.
  if (!item.repeatRule.empty()) {
    if (!item.has(kRoleEvent) && !(item.has(kRoleTask) && item.dueDate)) return ItemError::RepeatWithoutStart;
    RepeatRule rule;
    if (!parseRule(item.repeatRule.data(), item.repeatRule.size(), rule)) return ItemError::BadRepeatRule;
  }
  if (item.has(kRoleTask)) {
    if (item.priority < 1 || item.priority > 5) return ItemError::BadPriority;
    if (item.dueDate && !isValidDate(*item.dueDate)) return ItemError::BadDate;
    if (item.lastHandled && !isValidDate(*item.lastHandled)) return ItemError::BadDate;
  }
  if (item.has(kRoleEvent)) {
    if (item.startDate == 0) return ItemError::EventWithoutStart;
    if (!isValidDate(item.startDate)) return ItemError::BadDate;
    if (item.endDate && !isValidDate(*item.endDate)) return ItemError::BadDate;
    if (!item.allDay) {
      if (!item.startTime) return ItemError::EventWithoutStart;
      if (*item.startTime >= 1440 || (item.endTime && *item.endTime >= 1440)) return ItemError::BadDate;
    }
    const uint32_t endDate = item.endDate.value_or(item.startDate);
    if (endDate < item.startDate) return ItemError::EndBeforeStart;
    if (!item.allDay && endDate == item.startDate && item.endTime.value_or(*item.startTime) < *item.startTime) {
      return ItemError::EndBeforeStart;
    }
  }
  if (item.has(kRoleContact)) {
    if (item.birthday && !isValidDate(*item.birthday, true)) return ItemError::BadDate;
    if (item.anniversary && !isValidDate(*item.anniversary, true)) return ItemError::BadDate;
  }
  if (item.has(kRoleProject)) {
    if ((item.projectStart && !isValidDate(*item.projectStart)) ||
        (item.projectTarget && !isValidDate(*item.projectTarget))) {
      return ItemError::BadDate;
    }
    if (item.projectStart && item.projectTarget && *item.projectTarget < *item.projectStart) {
      return ItemError::TargetBeforeStart;
    }
  }
  return ItemError::None;
}

bool encodeItem(const Item& item, Entry& out) {
  out.type = kTypeItem;
  out.flags = 0;
  out.id = item.id;
  out.fields.clear();
  Writer w{out.fields};

  w.text(kTitle, item.title);
  w.text(kBody, item.body);
  w.uint(kCreated, static_cast<uint64_t>(item.created), 8);
  w.uint(kChanged, static_cast<uint64_t>(item.changed), 8);
  if (item.roles != 0) w.uint(kRoles, item.roles, 1);
  w.bytes(kNotebook, item.notebook.data(), item.notebook.size());
  w.flag(kPrivate, item.isPrivate);
  if (item.trashedAt) w.uint(kTrashedAt, static_cast<uint64_t>(*item.trashedAt), 8);
  if (item.has(kRoleTask) || item.has(kRoleEvent)) {
    w.text(kRepeatRule, item.repeatRule);
    for (uint32_t d : item.excludedDates) w.uint(kExcludedDate, d, 4);
  }
  if (item.sourceKind) w.uint(kSourceKind, *item.sourceKind, 1);
  w.text(kSourceFrom, item.sourceFrom);
  if (item.sourceDate) w.uint(kSourceDate, static_cast<uint64_t>(*item.sourceDate), 8);
  w.text(kSourceReference, item.sourceReference);

  if (item.has(kRoleNote)) w.uint(kNotePosition, static_cast<uint64_t>(item.notePosition), 8);
  if (item.has(kRoleTask)) {
    if (item.dueDate) w.uint(kDueDate, *item.dueDate, 4);
    if (item.priority != 1) w.uint(kPriority, item.priority, 1);
    w.flag(kDone, item.done);
    if (item.completedAt) w.uint(kCompletedAt, static_cast<uint64_t>(*item.completedAt), 8);
    w.flag(kFloating, item.floating);
    if (item.lastHandled) w.uint(kLastHandled, *item.lastHandled, 4);
  }
  if (item.has(kRoleEvent)) {
    w.flag(kAllDay, item.allDay);
    w.uint(kStartDate, item.startDate, 4);
    if (!item.allDay && item.startTime) w.uint(kStartTime, *item.startTime, 2);
    if (item.endDate) w.uint(kEndDate, *item.endDate, 4);
    if (!item.allDay && item.endTime) w.uint(kEndTime, *item.endTime, 2);
    w.text(kTimeZone, item.timeZone);
    w.text(kLocation, item.location);
    for (uint32_t a : item.alarms) w.uint(kAlarm, a, 4);
  }
  if (item.has(kRoleContact)) {
    w.text(kFirstName, item.firstName);
    w.text(kLastName, item.lastName);
    w.text(kCompany, item.company);
    w.text(kJobTitle, item.jobTitle);
    for (const LabelledText& p : item.phones) w.labelled(kPhone, p);
    for (const LabelledText& e : item.emails) w.labelled(kEmail, e);
    w.text(kStreet, item.street);
    w.text(kCity, item.city);
    w.text(kRegion, item.region);
    w.text(kPostcode, item.postcode);
    w.text(kCountry, item.country);
    if (item.birthday) w.uint(kBirthday, *item.birthday, 4);
    if (item.anniversary) w.uint(kAnniversary, *item.anniversary, 4);
    for (int i = 0; i < 4; ++i) w.text(static_cast<uint16_t>(kCustom1 + i), item.custom[i]);
  }
  if (item.has(kRoleProject)) {
    if (item.projectStatus) w.uint(kProjectStatus, *item.projectStatus, 1);
    if (item.projectPriority) w.uint(kProjectPriority, *item.projectPriority, 1);
    if (item.projectStart) w.uint(kProjectStart, *item.projectStart, 4);
    if (item.projectTarget) w.uint(kProjectTarget, *item.projectTarget, 4);
    if (item.projectFinishedAt) w.uint(kFinishedAt, static_cast<uint64_t>(*item.projectFinishedAt), 8);
  }
  for (const RawField& f : item.unknown) w.bytes(f.tag, f.value.data(), f.value.size());

  // Tag order; repeated and unknown fields keep their order.
  std::stable_sort(out.fields.begin(), out.fields.end(), [](const Field& a, const Field& b) { return a.tag < b.tag; });

  uint64_t size = kEntryMinSize;
  for (const Field& f : out.fields) size += kFieldHeaderSize + f.value.size();
  return size <= kEntryMaxSize;
}

uint32_t bodyLength(const uint8_t* entry, const EntryHeader& header) {
  FieldReader reader(entry, header.size);
  FieldRef ref;
  uint32_t len = 0;
  while (reader.next(ref)) {
    if (ref.tag == kBody) len = ref.length;
  }
  return len;
}

uint32_t decodeItem(const uint8_t* entry, const EntryHeader& header, bool withBody, Item& out) {
  out = Item{};
  out.id = header.id;
  uint32_t wrongSize = 0;
  FieldReader reader(entry, header.size);
  FieldRef ref;
  while (reader.next(ref)) {
    const uint8_t* v = entry + ref.offset;
    const uint32_t len = ref.length;
    auto text = [&](PString& s) { s.assign(reinterpret_cast<const char*>(v), len); };
    // Reads a fixed-size value; a wrong size is counted and the field dropped.
    auto fixed = [&](uint32_t width, auto& target) {
      if (len != width) {
        ++wrongSize;
        return false;
      }
      using T = std::decay_t<decltype(target)>;
      target = static_cast<T>(readUint(v, width));
      return true;
    };
    auto optional = [&](uint32_t width, auto& target) {
      typename std::decay_t<decltype(target)>::value_type value{};
      if (fixed(width, value)) target = value;
    };
    auto labelled = [&](PVector<LabelledText>& list) {
      if (len < 1) {
        ++wrongSize;
        return;
      }
      LabelledText t;
      t.label = v[0];
      t.text.assign(reinterpret_cast<const char*>(v + 1), len - 1);
      list.push_back(std::move(t));
    };
    bool flag = false;
    uint32_t u32 = 0;
    switch (ref.tag) {
      case kTitle:
        text(out.title);
        break;
      case kBody:
        if (withBody) text(out.body);
        break;
      case kCreated:
        fixed(8, out.created);
        break;
      case kChanged:
        fixed(8, out.changed);
        break;
      case kRoles:
        fixed(1, out.roles);
        break;
      case kNotebook:
        if (len == out.notebook.size()) {
          std::copy(v, v + len, out.notebook.begin());
        } else {
          ++wrongSize;
        }
        break;
      case kPrivate:
        if (fixed(1, flag)) out.isPrivate = flag;
        break;
      case kTrashedAt:
        optional(8, out.trashedAt);
        break;
      case kRepeatRule:
        text(out.repeatRule);
        break;
      case kExcludedDate:
        if (fixed(4, u32)) out.excludedDates.push_back(u32);
        break;
      case kSourceKind:
        optional(1, out.sourceKind);
        break;
      case kSourceFrom:
        text(out.sourceFrom);
        break;
      case kSourceDate:
        optional(8, out.sourceDate);
        break;
      case kSourceReference:
        text(out.sourceReference);
        break;
      case kNotePosition:
        fixed(8, out.notePosition);
        break;
      case kDueDate:
        optional(4, out.dueDate);
        break;
      case kPriority:
        fixed(1, out.priority);
        break;
      case kDone:
        if (fixed(1, flag)) out.done = flag;
        break;
      case kCompletedAt:
        optional(8, out.completedAt);
        break;
      case kFloating:
        if (fixed(1, flag)) out.floating = flag;
        break;
      case kLastHandled:
        optional(4, out.lastHandled);
        break;
      case kAllDay:
        if (fixed(1, flag)) out.allDay = flag;
        break;
      case kStartDate:
        fixed(4, out.startDate);
        break;
      case kStartTime:
        optional(2, out.startTime);
        break;
      case kEndDate:
        optional(4, out.endDate);
        break;
      case kEndTime:
        optional(2, out.endTime);
        break;
      case kTimeZone:
        text(out.timeZone);
        break;
      case kLocation:
        text(out.location);
        break;
      case kAlarm:
        if (fixed(4, u32)) out.alarms.push_back(u32);
        break;
      case kFirstName:
        text(out.firstName);
        break;
      case kLastName:
        text(out.lastName);
        break;
      case kCompany:
        text(out.company);
        break;
      case kJobTitle:
        text(out.jobTitle);
        break;
      case kPhone:
        labelled(out.phones);
        break;
      case kEmail:
        labelled(out.emails);
        break;
      case kStreet:
        text(out.street);
        break;
      case kCity:
        text(out.city);
        break;
      case kRegion:
        text(out.region);
        break;
      case kPostcode:
        text(out.postcode);
        break;
      case kCountry:
        text(out.country);
        break;
      case kBirthday:
        optional(4, out.birthday);
        break;
      case kAnniversary:
        optional(4, out.anniversary);
        break;
      case kProjectStatus:
        optional(1, out.projectStatus);
        break;
      case kProjectPriority:
        optional(1, out.projectPriority);
        break;
      case kProjectStart:
        optional(4, out.projectStart);
        break;
      case kProjectTarget:
        optional(4, out.projectTarget);
        break;
      case kFinishedAt:
        optional(8, out.projectFinishedAt);
        break;
      default:
        if (ref.tag >= kCustom1 && ref.tag < kCustom1 + 4) {
          text(out.custom[ref.tag - kCustom1]);
        } else if (ref.tag != kStampsTag) {  // the store writes them on save
          RawField raw;
          raw.tag = ref.tag;
          raw.value.assign(v, v + len);
          out.unknown.push_back(std::move(raw));
        }
        break;
    }
  }
  if (out.priority < 1 || out.priority > 5) out.priority = 1;
  return wrongSize;
}

}  // namespace pim
