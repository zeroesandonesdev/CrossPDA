#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "PimEntry.h"
#include "PimMemory.h"

namespace pim {

// Text and lists kept in PSRAM (see PimMemory.h).
using PString = std::basic_string<char, std::char_traits<char>, PsramAllocator<char>>;
template <typename T>
using PVector = std::vector<T, PsramAllocator<T>>;

constexpr uint8_t kTypeItem = 0x10;
constexpr uint8_t kTypeNotebook = 0x11;
constexpr uint8_t kTypeTag = 0x12;
constexpr uint8_t kTypeLink = 0x13;
constexpr uint8_t kTypeSettings = 0x14;

enum Role : uint8_t {
  kRoleNote = 1,
  kRoleTask = 2,
  kRoleEvent = 4,
  kRoleContact = 8,
  kRoleProject = 16,  // a project (pim-projects design D1)
  kRoleFile = 32,     // an attachment of a note (design D6)
};
// Items with these roles are in no notebook: tag 6 is written as zeros and
// ignored when read (design D4).
constexpr uint8_t kNoNotebookRoles = kRoleProject | kRoleFile;
// A file item's fields (tags 1536-1540) are written once by the hub and kept
// here as raw fields; the device never reads the hash, media type or added on.
constexpr uint16_t kFileNameTag = 1536;
constexpr uint16_t kFileSizeTag = 1537;
constexpr uint16_t kFileLastTag = 1540;

// docs/pim-record-format.md, "Project role": stored values; any other value
// is kept and shown as the default.
enum class ProjectStatus : uint8_t { NotStarted = 1, InProgress = 2, Done = 3 };
enum class ProjectPriority : uint8_t { High = 1, Medium = 2, Low = 3 };

// docs/pim-record-format.md, "0x10 Item": phone and email labels.
enum class PhoneLabel : uint8_t { Other = 0, Work, Home, Mobile, Main, Fax, Pager };
enum class EmailLabel : uint8_t { Other = 0, Work, Home };
enum class SourceKind : uint8_t { Other = 0, Email, WebPage, SharedText, Book, Import };

struct LabelledText {
  uint8_t label = 0;
  PString text;
};

// A field this version doesn't know, kept to be written back unchanged.
struct RawField {
  uint16_t tag = 0;
  PVector<uint8_t> value;
};

// One item: a note, task, event and/or contact (spec pim-items). Absent
// optional fields are left out of the record.
struct Item {
  RecordId id{};
  PString title;
  PString body;
  int64_t created = 0;  // ms since 1970 UTC
  int64_t changed = 0;
  uint8_t roles = 0;  // Role bits; unknown bits are kept
  RecordId notebook{};
  bool isPrivate = false;
  std::optional<int64_t> trashedAt;
  PString repeatRule;  // RRULE text without "RRULE:", or empty
  PVector<uint32_t> excludedDates;

  std::optional<uint8_t> sourceKind;
  PString sourceFrom;
  std::optional<int64_t> sourceDate;
  PString sourceReference;

  // Note role.
  int64_t notePosition = 0;

  // Task role.
  std::optional<uint32_t> dueDate;  // YYYYMMDD
  uint8_t priority = 1;             // 1 (highest) to 5
  bool done = false;
  std::optional<int64_t> completedAt;
  bool floating = false;
  std::optional<uint32_t> lastHandled;

  // Event role. Dates are YYYYMMDD; times are minutes since local midnight.
  bool allDay = false;
  uint32_t startDate = 0;
  std::optional<uint16_t> startTime;
  std::optional<uint32_t> endDate;  // absent = the start date
  std::optional<uint16_t> endTime;  // absent = the start time
  PString timeZone;                 // empty = floating
  PString location;
  PVector<uint32_t> alarms;  // minutes before the start

  // Contact role.
  PString firstName;
  PString lastName;
  PString company;
  PString jobTitle;
  PVector<LabelledText> phones;
  PVector<LabelledText> emails;
  PString street;
  PString city;
  PString region;
  PString postcode;
  PString country;
  std::optional<uint32_t> birthday;  // year 0000 = no year
  std::optional<uint32_t> anniversary;
  PString custom[4];

  // Project role. Absent status reads as not started, absent priority as
  // medium; stored values are kept as they are.
  std::optional<uint8_t> projectStatus;
  std::optional<uint8_t> projectPriority;
  std::optional<uint32_t> projectStart;      // YYYYMMDD
  std::optional<uint32_t> projectTarget;     // not before projectStart
  std::optional<int64_t> projectFinishedAt;  // set while the status is done

  PVector<RawField> unknown;

  bool has(Role role) const { return (roles & role) != 0; }
  ProjectStatus shownProjectStatus() const {
    const uint8_t v = projectStatus.value_or(1);
    return v >= 1 && v <= 3 ? static_cast<ProjectStatus>(v) : ProjectStatus::NotStarted;
  }
  ProjectPriority shownProjectPriority() const {
    const uint8_t v = projectPriority.value_or(2);
    return v >= 1 && v <= 3 ? static_cast<ProjectPriority>(v) : ProjectPriority::Medium;
  }
};

// Adds a role in place; its fields start empty.
void addRole(Item& item, Role role);
// Removes a role and every field in its tag range, known or not.
void removeRole(Item& item, Role role);
// Clears what the record would not keep: fields of roles the item lacks,
// times on an all-day event, a repeat rule without a task or event role.
void normaliseItem(Item& item);
// Marks a task done (completion time `now`) or not done (time cleared).
void setDone(Item& item, bool done, int64_t now);
// Sets a project's status; projectFinishedAt is set to `now` when it becomes done
// and cleared when it changes from done.
void setProjectStatus(Item& item, ProjectStatus status, int64_t now);
// The item's last raw field with `tag`, or null (file fields, for example).
const RawField* rawField(const Item& item, uint16_t tag);

enum class ItemError : uint8_t {
  None,
  BadPriority,
  BadDate,
  EventWithoutStart,
  EndBeforeStart,
  RepeatWithoutStart,
  BadRepeatRule,  // outside the subset of spec pim-recurrence
  TooLarge,
  TargetBeforeStart,  // a project's target date before its start date
  FileChanged,        // file items are made by the hub; fields 1536-1540 and the role never change (D6)
};
// Checks the rules a saved item must meet (spec pim-items).
ItemError validateItem(const Item& item);

bool isValidDate(uint32_t yyyymmdd, bool yearOptional = false);

// Builds the entry for an item (fields in tag order, unknown ones merged in).
// The entry's origin and version are left for Log::append.
bool encodeItem(const Item& item, Entry& out);
// Reads an item from a checked entry. `withBody` false leaves the body out.
// Returns the number of known fields with a wrong-sized value (dropped). A
// priority outside 1-5 reads as 1.
uint32_t decodeItem(const uint8_t* entry, const EntryHeader& header, bool withBody, Item& out);
// Size in bytes of the body field of a checked entry, or 0.
uint32_t bodyLength(const uint8_t* entry, const EntryHeader& header);

}  // namespace pim
