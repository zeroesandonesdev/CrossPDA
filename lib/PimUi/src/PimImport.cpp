#include "PimImport.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "PimImportParse.h"

namespace pim::ui {

namespace import_detail {

namespace {

uint8_t rolesOf(const ImportFormat format) {
  switch (format) {
    case ImportFormat::VCard:
      return kRoleContact;
    case ImportFormat::ICalendar:
      return kRoleEvent | kRoleTask;
    case ImportFormat::Joplin:
      return kRoleNote | kRoleTask;  // to-dos are plain tasks (tasks-without-notebooks D7)
  }
  return 0;
}

char lower(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

int hexDigit(const char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

bool digitsAt(std::string_view text, const size_t at, const size_t count, uint32_t& out) {
  if (at + count > text.size()) return false;
  out = 0;
  for (size_t i = at; i < at + count; ++i) {
    if (text[i] < '0' || text[i] > '9') return false;
    out = out * 10 + static_cast<uint32_t>(text[i] - '0');
  }
  return true;
}

// Splits on `sep` where it isn't escaped by a backslash.
template <typename Visit>
void forEachPart(std::string_view value, const char sep, Visit visit) {
  size_t start = 0;
  for (size_t i = 0; i <= value.size(); ++i) {
    if (i < value.size() && value[i] == '\\') {
      ++i;
      continue;
    }
    if (i == value.size() || value[i] == sep) {
      if (!visit(value.substr(start, i - start))) return;
      start = i + 1;
    }
  }
}

// FNV-1a, 64 bits.
void mix(uint64_t& hash, const void* data, const size_t length) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < length; ++i) {
    hash ^= bytes[i];
    hash *= 1099511628211ULL;
  }
}

// A hash of what the file says about an item: its fields as stored, with
// the ID, times and notebook (which the device decides) left out, and tags.
uint64_t fileHash(Item& parsed, const PVector<PString>& tags) {
  normaliseItem(parsed);
  const RecordId notebook = parsed.notebook;
  parsed.notebook = RecordId{};
  Entry entry;
  const bool encoded = encodeItem(parsed, entry);
  parsed.notebook = notebook;
  uint64_t hash = 14695981039346656037ULL;
  if (encoded) {
    for (const Field& f : entry.fields) {
      const uint32_t length = static_cast<uint32_t>(f.value.size());
      mix(hash, &f.tag, sizeof(f.tag));
      mix(hash, &length, sizeof(length));
      mix(hash, f.value.data(), f.value.size());
    }
  }
  for (const PString& tag : tags) {
    mix(hash, tag.data(), tag.size());
    mix(hash, "", 1);
  }
  return hash;
}

// Little-endian, as every integer in the record format.
bool storedHash(const PVector<RawField>& fields, uint64_t& out) {
  for (const RawField& f : fields) {
    if (f.tag != kSourceHashTag || f.value.size() != 8) continue;
    out = 0;
    for (int i = 7; i >= 0; --i) out = (out << 8) | f.value[i];
    return true;
  }
  return false;
}

void setStoredHash(PVector<RawField>& fields, const uint64_t hash) {
  RawField* field = nullptr;
  for (RawField& f : fields) {
    if (f.tag == kSourceHashTag) field = &f;
  }
  if (field == nullptr) {
    fields.push_back(RawField{});
    field = &fields.back();
    field->tag = kSourceHashTag;
  }
  field->value.resize(8);
  for (int i = 0; i < 8; ++i) field->value[i] = static_cast<uint8_t>(hash >> (8 * i));
}

}  // namespace

Sink::Sink(PimStore& store, const uint8_t roleMask, ImportCounts& counts) : store(store), counts(counts) {
  // The in-memory index (ItemSummary) has no source fields, so each
  // candidate is read from the card once here rather than once per item.
  PVector<RecordId> candidates;
  store.forEachItem(
      [&](const ItemSummary& s) {
        if ((s.roles & roleMask) != 0) candidates.push_back(s.id);
      },
      PimStore::Hidden::Include);
  for (const RecordId& id : candidates) {
    Item item;
    if (!store.getItem(id, item)) continue;
    if (item.sourceKind != static_cast<uint8_t>(SourceKind::Import) || item.sourceReference.empty()) continue;
    (item.has(kRoleTask) ? taskRefs : refs).emplace(std::move(item.sourceReference), id);
  }
}

RecordId Sink::save(Item& parsed, const PVector<PString>& tags) {
  const uint64_t hash = fileHash(parsed, tags);
  PStringMap<RecordId>& known = parsed.has(kRoleTask) ? taskRefs : refs;
  const auto found = known.find(parsed.sourceReference);
  const ItemSummary* s = found == known.end() ? nullptr : store.summary(found->second);
  Item existing;
  RecordId id{};
  if (s != nullptr && !s->is(ItemSummary::kTrashed) && store.getItem(found->second, existing)) {
    uint64_t before = 0;
    if (storedHash(existing.unknown, before) && before == hash) {
      ++counts.unchanged;
      return existing.id;
    }
    parsed.id = existing.id;
    parsed.notebook = existing.notebook;
    parsed.isPrivate = existing.isPrivate;
    parsed.notePosition = existing.notePosition;
    for (int i = 0; i < 4; ++i) parsed.custom[i] = existing.custom[i];
    parsed.unknown = existing.unknown;
    if (parsed.repeatRule == existing.repeatRule) parsed.lastHandled = existing.lastHandled;
    if (parsed.has(kRoleTask) && existing.has(kRoleTask) && parsed.done == existing.done && !parsed.completedAt) {
      parsed.completedAt = existing.completedAt;
    }
    setStoredHash(parsed.unknown, hash);
    if (!store.saveItem(parsed)) {
      ++counts.failed;
      return RecordId{};
    }
    ++counts.updated;
    id = parsed.id;
  } else {
    setStoredHash(parsed.unknown, hash);
    if (!store.createItem(parsed)) {
      ++counts.failed;
      return RecordId{};
    }
    ++counts.added;
    id = parsed.id;
    known[parsed.sourceReference] = id;
  }
  for (const PString& tag : tags) store.tagItem(id, tag);
  return id;
}

bool Unfolder::softBreak() const {
  if (pending.empty() || pending.back() != '=') return false;
  const size_t colon = pending.find(':');
  if (colon == PString::npos) return false;
  // Only a quoted-printable value continues after '='.
  static constexpr char kQp[] = "quoted-printable";
  const size_t n = sizeof(kQp) - 1;
  for (size_t i = 0; i + n <= colon; ++i) {
    size_t k = 0;
    while (k < n && lower(pending[i + k]) == kQp[k]) ++k;
    if (k == n) return true;
  }
  return false;
}

void Unfolder::append(std::string_view text, const bool truncated) {
  pendingTruncated = pendingTruncated || truncated;
  const size_t room = kImportMaxLine - std::min(pending.size(), kImportMaxLine);
  if (text.size() > room) {
    text = text.substr(0, room);
    pendingTruncated = true;
  }
  pending.append(text.data(), text.size());
}

PString NameKeys::key(const PString& path, const PString& name) {
  const uint32_t n = ++seen[name];
  PString out = path;
  out.push_back('#');
  out += name;
  if (n > 1) {
    char number[16];
    std::snprintf(number, sizeof(number), "#%lu", static_cast<unsigned long>(n));
    out += number;
  }
  return out;
}

bool sameName(std::string_view a, const char* b) {
  const size_t n = std::strlen(b);
  if (a.size() != n) return false;
  for (size_t i = 0; i < n; ++i) {
    if (lower(a[i]) != lower(b[i])) return false;
  }
  return true;
}

bool splitContentLine(std::string_view line, ContentLine& out) {
  // The name ends at ';' or ':'; a quoted parameter value may hold either.
  size_t nameEnd = 0;
  while (nameEnd < line.size() && line[nameEnd] != ';' && line[nameEnd] != ':') ++nameEnd;
  if (nameEnd == 0 || nameEnd == line.size()) return false;
  size_t colon = nameEnd;
  bool quoted = false;
  while (colon < line.size() && (quoted || line[colon] != ':')) {
    if (line[colon] == '"') quoted = !quoted;
    ++colon;
  }
  if (colon == line.size()) return false;
  std::string_view name = line.substr(0, nameEnd);
  out.group = std::string_view();
  const size_t dot = name.find('.');
  if (dot != std::string_view::npos) {
    out.group = name.substr(0, dot);
    name = name.substr(dot + 1);
  }
  out.name = name;
  out.params = nameEnd < colon ? line.substr(nameEnd + 1, colon - nameEnd - 1) : std::string_view();
  out.value = line.substr(colon + 1);
  return !out.name.empty();
}

namespace {

std::string_view unquote(std::string_view v) {
  if (v.size() >= 2 && v.front() == '"' && v.back() == '"') return v.substr(1, v.size() - 2);
  return v;
}

// Calls visit(key, value) for each parameter; a bare one has an empty key.
template <typename Visit>
void forEachParam(std::string_view params, Visit visit) {
  size_t start = 0;
  bool quoted = false;
  for (size_t i = 0; i <= params.size(); ++i) {
    if (i < params.size() && params[i] == '"') quoted = !quoted;
    if (i < params.size() && (quoted || params[i] != ';')) continue;
    const std::string_view part = params.substr(start, i - start);
    start = i + 1;
    if (part.empty()) continue;
    const size_t eq = part.find('=');
    if (eq == std::string_view::npos) {
      if (!visit(std::string_view(), part)) return;
    } else if (!visit(part.substr(0, eq), part.substr(eq + 1))) {
      return;
    }
  }
}

}  // namespace

bool hasParam(std::string_view params, const char* key, const char* value) {
  bool found = false;
  forEachParam(params, [&](std::string_view k, std::string_view v) {
    if (!k.empty() && !sameName(k, key)) return true;
    forEachPart(unquote(v), ',', [&](std::string_view one) {
      found = sameName(unquote(one), value);
      return !found;
    });
    return !found;
  });
  return found;
}

std::string_view paramValue(std::string_view params, const char* key) {
  std::string_view out;
  forEachParam(params, [&](std::string_view k, std::string_view v) {
    if (k.empty() || !sameName(k, key)) return true;
    out = unquote(v);
    return false;
  });
  return out;
}

void unescapeText(std::string_view in, PString& out) {
  out.clear();
  out.reserve(in.size());
  for (size_t i = 0; i < in.size(); ++i) {
    char c = in[i];
    if (c == '\\' && i + 1 < in.size()) {
      c = in[++i];
      if (c == 'n' || c == 'N') c = '\n';
    }
    out.push_back(c);
  }
}

void decodeQuotedPrintable(std::string_view in, PString& out) {
  out.clear();
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '=' && i + 2 < in.size() && hexDigit(in[i + 1]) >= 0 && hexDigit(in[i + 2]) >= 0) {
      const char c = static_cast<char>(hexDigit(in[i + 1]) * 16 + hexDigit(in[i + 2]));
      i += 2;
      if (c != '\r') out.push_back(c);  // line ends become plain LF
    } else {
      out.push_back(in[i]);
    }
  }
}

PString valuePart(std::string_view value, const size_t index, const char sep) {
  PString out;
  size_t n = 0;
  forEachPart(value, sep, [&](std::string_view part) {
    if (n++ != index) return true;
    unescapeText(part, out);
    return false;
  });
  return out;
}

PVector<PString> valueParts(std::string_view value, const char sep) {
  PVector<PString> out;
  forEachPart(value, sep, [&](std::string_view part) {
    PString text;
    unescapeText(part, text);
    out.push_back(std::move(text));
    return true;
  });
  return out;
}

bool parseDateValue(std::string_view text, DateValue& out) {
  out = DateValue{};
  uint32_t y = 0, m = 0, d = 0;
  size_t at = 0;
  if (digitsAt(text, 0, 4, y) && text.size() >= 10 && text[4] == '-' && digitsAt(text, 5, 2, m) && text[7] == '-' &&
      digitsAt(text, 8, 2, d)) {
    at = 10;
  } else if (digitsAt(text, 0, 4, y) && digitsAt(text, 4, 2, m) && digitsAt(text, 6, 2, d)) {
    at = 8;
  } else {
    return false;
  }
  out.date = y * 10000 + m * 100 + d;
  if (!isValidDate(out.date)) return false;
  out.present = true;
  if (at == text.size()) {
    out.isDate = true;
    return true;
  }
  if (text[at] != 'T' && text[at] != ' ') return false;
  ++at;
  uint32_t hh = 0, mm = 0;
  if (!digitsAt(text, at, 2, hh)) return false;
  at += 2;
  if (at < text.size() && text[at] == ':') ++at;
  if (!digitsAt(text, at, 2, mm)) return false;
  at += 2;
  if (hh > 23 || mm > 59) return false;
  out.minute = static_cast<uint16_t>(hh * 60 + mm);
  // Seconds and fractions are dropped.
  while (at < text.size() && ((text[at] >= '0' && text[at] <= '9') || text[at] == ':' || text[at] == '.')) ++at;
  if (at < text.size() && (text[at] == 'Z' || text[at] == 'z')) {
    out.utc = true;
  } else if (at < text.size() && (text[at] == '+' || text[at] == '-')) {
    // An offset: moved to UTC.
    const int sign = text[at] == '-' ? -1 : 1;
    uint32_t oh = 0, om = 0;
    ++at;
    if (!digitsAt(text, at, 2, oh)) return false;
    at += 2;
    if (at < text.size() && text[at] == ':') ++at;
    digitsAt(text, at, 2, om);
    addMinutes(out.date, out.minute, -sign * static_cast<int64_t>(oh * 60 + om));
    out.utc = true;
  }
  return true;
}

int64_t utcMs(const uint32_t date, const uint16_t minute) {
  return (static_cast<int64_t>(dayNumber(date)) * 1440 + minute) * 60000;
}

void addMinutes(uint32_t& date, uint16_t& minute, const int64_t minutes) {
  int64_t total = static_cast<int64_t>(minute) + minutes;
  int64_t days = total / 1440;
  total %= 1440;
  if (total < 0) {
    total += 1440;
    --days;
  }
  date = addDays(date, static_cast<int32_t>(days));
  minute = static_cast<uint16_t>(total);
}

bool parseDuration(std::string_view text, int64_t& minutes) {
  size_t at = 0;
  int sign = 1;
  if (at < text.size() && (text[at] == '+' || text[at] == '-')) sign = text[at++] == '-' ? -1 : 1;
  if (at >= text.size() || (text[at] != 'P' && text[at] != 'p')) return false;
  ++at;
  bool time = false;
  bool any = false;
  int64_t total = 0;
  while (at < text.size()) {
    if (text[at] == 'T' || text[at] == 't') {
      time = true;
      ++at;
      continue;
    }
    int64_t n = 0;
    size_t digits = 0;
    while (at < text.size() && text[at] >= '0' && text[at] <= '9' && digits < 9) {
      n = n * 10 + (text[at++] - '0');
      ++digits;
    }
    if (digits == 0 || at >= text.size()) return false;
    switch (text[at++]) {
      case 'W':
        total += n * 7 * 1440;
        break;
      case 'D':
        total += n * 1440;
        break;
      case 'H':
        if (!time) return false;
        total += n * 60;
        break;
      case 'M':
        if (!time) return false;
        total += n;
        break;
      case 'S':
        if (!time) return false;
        total += n / 60;
        break;
      default:
        return false;
    }
    any = true;
  }
  if (!any) return false;
  minutes = sign * total;
  return true;
}

void appendBodyLine(PString& body, std::string_view label, std::string_view text) {
  if (!body.empty()) body.push_back('\n');
  body.append(label.data(), label.size());
  body += ": ";
  body.append(text.data(), text.size());
}

PString substitute(const char* format, std::string_view text) {
  PString out;
  const char* at = format ? std::strstr(format, "%s") : nullptr;
  if (at == nullptr) {
    if (format) out = format;
    if (!out.empty()) out.push_back(' ');
    out.append(text.data(), text.size());
    return out;
  }
  out.assign(format, static_cast<size_t>(at - format));
  out.append(text.data(), text.size());
  out += at + 2;
  return out;
}

// The sink lives with the parser, so one allocation holds the whole run's
// state; the parsers keep a reference to it.
class SinkOwner final : public Parser {
 public:
  SinkOwner(PimStore& store, const ImportFormat format, const LocalTime& local, const ImportOptions& options,
            ImportCounts& counts)
      : sink(store, rolesOf(format), counts) {
    switch (format) {
      case ImportFormat::VCard:
        inner = makeVCardParser(sink, options);
        break;
      case ImportFormat::ICalendar:
        inner = makeICalendarParser(sink, local, options);
        break;
      case ImportFormat::Joplin:
        inner = makeJoplinParser(sink, local, options);
        break;
    }
  }
  void beginFile(const char* path) override { inner->beginFile(path); }
  void line(std::string_view text, const bool truncated) override { inner->line(text, truncated); }
  void endFile() override { inner->endFile(); }

 private:
  Sink sink;
  std::unique_ptr<Parser> inner;
};

}  // namespace import_detail

bool importFormatOf(const char* path, ImportFormat& out) {
  if (path == nullptr) return false;
  const char* dot = std::strrchr(path, '.');
  if (dot == nullptr) return false;
  const std::string_view ext(dot + 1);
  if (import_detail::sameName(ext, "vcf") || import_detail::sameName(ext, "vcard")) {
    out = ImportFormat::VCard;
  } else if (import_detail::sameName(ext, "ics")) {
    out = ImportFormat::ICalendar;
  } else if (import_detail::sameName(ext, "md")) {
    out = ImportFormat::Joplin;
  } else {
    return false;
  }
  return true;
}

// One allocation for the run: the parser and the reference map it owns.
Importer::Importer(PimStore& store, const ImportFormat format, const LocalTime& local, const ImportOptions& options)
    : parser(std::make_unique<import_detail::SinkOwner>(store, format, local, options, tally)) {}

Importer::~Importer() = default;

void Importer::beginFile(const char* path) {
  partial.clear();
  partialTruncated = false;
  firstLine = true;
  parser->beginFile(path ? path : "");
}

void Importer::feed(const char* data, const size_t length) {
  size_t start = 0;
  for (size_t i = 0; i <= length; ++i) {
    const bool end = i < length && data[i] == '\n';
    if (!end && i < length) continue;
    // Keep at most kImportMaxLine bytes of the line.
    const size_t room = kImportMaxLine - partial.size();
    size_t take = i - start;
    if (take > room) {
      take = room;
      partialTruncated = true;
    }
    if (end && partial.empty() && !partialTruncated) {
      deliver(data + start, take, false);
    } else {
      partial.append(data + start, take);
      if (end) {
        deliver(partial.data(), partial.size(), partialTruncated);
        partial.clear();
        partialTruncated = false;
      }
    }
    start = i + 1;
  }
}

void Importer::line(const char* text, size_t length) {
  const bool truncated = length > kImportMaxLine;
  deliver(text, truncated ? kImportMaxLine : length, truncated);
}

void Importer::deliver(const char* text, size_t length, const bool truncated) {
  if (length > 0 && text[length - 1] == '\r') --length;
  if (firstLine) {
    firstLine = false;
    // A UTF-8 byte order mark.
    if (length >= 3 && static_cast<uint8_t>(text[0]) == 0xEF && static_cast<uint8_t>(text[1]) == 0xBB &&
        static_cast<uint8_t>(text[2]) == 0xBF) {
      text += 3;
      length -= 3;
    }
  }
  parser->line(std::string_view(text, length), truncated);
}

void Importer::endFile() {
  if (!partial.empty() || partialTruncated) {
    const PString last = std::move(partial);
    partial.clear();
    deliver(last.data(), last.size(), partialTruncated);
    partialTruncated = false;
  }
  parser->endFile();
}

}  // namespace pim::ui
