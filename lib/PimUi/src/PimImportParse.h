#pragma once

// Shared parts of the importers (PimImport.h): saving with matching by
// source reference, and the content lines of vCard and iCalendar
// (RFC 6350, RFC 5545).
#include <PimStore.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <unordered_map>

#include "PimImport.h"
#include "PimTimeline.h"

namespace pim::ui::import_detail {

struct PStringHash {
  size_t operator()(const PString& s) const { return std::hash<std::string_view>{}(std::string_view(s)); }
};
template <typename V>
using PStringMap =
    std::unordered_map<PString, V, PStringHash, std::equal_to<PString>, PsramAllocator<std::pair<const PString, V>>>;

// Source field tag 36 (docs/pim-record-format.md): a hash of the item as
// last read from its file, kept as a field the store passes through.
constexpr uint16_t kSourceHashTag = 36;

// Saves parsed items. An item with the same source reference as one
// imported before (and not trashed) is matched: if the file says the same
// as last time it is left alone, so edits made on the device stay;
// otherwise it is updated from the file.
class Sink {
 public:
  Sink(PimStore& store, uint8_t roleMask, ImportCounts& counts);
  // `parsed` is filled from the file, with its source set. An update keeps
  // the item's ID, notebook, Private flag, note position, custom fields and
  // fields this version doesn't know; the rest comes from the file. Tags
  // are added, never removed. Returns the item's ID, or zero.
  RecordId save(Item& parsed, const PVector<PString>& tags);
  void skip() { ++counts.skipped; }
  PimStore& store;
  ImportCounts& counts;

 private:
  // PSRAM: one entry per item imported before (D17). A split note and its
  // task carry the same source (tasks-without-notebooks D4), so tasks are
  // matched only with tasks and other items only with other items.
  PStringMap<RecordId> refs;
  PStringMap<RecordId> taskRefs;
};

// One format's reader, fed whole lines. `truncated`: the line was longer
// than kImportMaxLine and only its start is given.
class Parser {
 public:
  virtual ~Parser() = default;
  virtual void beginFile(const char* path) = 0;
  virtual void line(std::string_view text, bool truncated) = 0;
  virtual void endFile() = 0;
};

std::unique_ptr<Parser> makeVCardParser(Sink& sink, const ImportOptions& options);
std::unique_ptr<Parser> makeICalendarParser(Sink& sink, const LocalTime& local, const ImportOptions& options);
std::unique_ptr<Parser> makeJoplinParser(Sink& sink, const LocalTime& local, const ImportOptions& options);

// Joins quoted-printable soft breaks (vCard 2.1: a line ending in '='
// continues on the next as is) and folded lines (one starting with a space
// or tab continues the one before), then passes each whole line on, cut at
// kImportMaxLine.
class Unfolder {
 public:
  template <typename Emit>
  void push(std::string_view physical, const bool truncated, Emit emit) {
    if (softBreak()) {
      pending.pop_back();
      append(physical, truncated);
      return;
    }
    if (!physical.empty() && (physical[0] == ' ' || physical[0] == '\t') && !pending.empty()) {
      append(physical.substr(1), truncated);
      return;
    }
    flush(emit);
    pending.clear();
    pendingTruncated = false;
    append(physical, truncated);
  }
  template <typename Emit>
  void flush(Emit emit) {
    if (!pending.empty()) emit(std::string_view(pending), pendingTruncated);
    reset();
  }
  void reset() {
    pending.clear();
    pendingTruncated = false;
  }

 private:
  bool softBreak() const;
  void append(std::string_view text, bool truncated);
  PString pending;
  bool pendingTruncated = false;
};

// Names items without a UID: the file's path and the item's name, with
// "#2", "#3"... only for repeated names in one file, so adding an item to
// the file doesn't rename the others.
class NameKeys {
 public:
  void reset() { seen.clear(); }
  PString key(const PString& path, const PString& name);

 private:
  PStringMap<uint32_t> seen;  // PSRAM: names in the current file
};

// A content line: "group.NAME;PARAM=a,b;PARAM2=c:value".
struct ContentLine {
  std::string_view group;   // "item1" of Apple's "item1.TEL"; empty if none
  std::string_view name;    // without the group
  std::string_view params;  // after the first ';', up to the ':'
  std::string_view value;
};
bool splitContentLine(std::string_view line, ContentLine& out);
bool sameName(std::string_view a, const char* b);  // ignoring ASCII case
// Whether a parameter has a value: "TYPE=work,cell", "TYPE=work;TYPE=cell"
// and vCard 2.1's bare "WORK;CELL" all count. Ignores case and quotes.
bool hasParam(std::string_view params, const char* key, const char* value);
// The first value of a parameter, without quotes; empty if absent.
std::string_view paramValue(std::string_view params, const char* key);
// Text with "\n", "\,", "\;" and "\\" turned back into what they stand for.
void unescapeText(std::string_view in, PString& out);
// Decodes quoted-printable ("=C3=A9").
void decodeQuotedPrintable(std::string_view in, PString& out);
// The n-th part of a structured value split on unescaped `sep`, unescaped.
PString valuePart(std::string_view value, size_t index, char sep = ';');
// Splits a value on unescaped `sep`, unescaping each part.
PVector<PString> valueParts(std::string_view value, char sep);

// A date or date-time value: "20261206", "2026-12-06", "20261206T143000Z".
struct DateValue {
  bool present = false;
  bool isDate = false;  // no time part
  bool utc = false;     // ends in Z
  uint32_t date = 0;    // YYYYMMDD
  uint16_t minute = 0;  // since midnight
};
bool parseDateValue(std::string_view text, DateValue& out);
// Milliseconds since 1970 for a UTC date and minute.
int64_t utcMs(uint32_t date, uint16_t minute);
// Adds minutes, moving the date on as needed.
void addMinutes(uint32_t& date, uint16_t& minute, int64_t minutes);
// An iCalendar duration ("-PT15M", "P1DT2H", "P1W") in minutes; false if
// it isn't one.
bool parseDuration(std::string_view text, int64_t& minutes);

// Appends "label: text" as a line of `body`.
void appendBodyLine(PString& body, std::string_view label, std::string_view text);
// `format` with its first "%s" replaced by `text`.
PString substitute(const char* format, std::string_view text);

}  // namespace pim::ui::import_detail
