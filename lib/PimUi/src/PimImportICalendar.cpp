// iCalendar events and to-dos (spec pim-import "iCalendar events and tasks").
#include <cstdio>
#include <cstring>

#include "PimImportParse.h"
#include "PimTimeZone.h"

namespace pim::ui::import_detail {

namespace {

bool parseCount(std::string_view text, uint32_t& out) {
  if (text.empty() || text.size() > 6) return false;
  out = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return false;
    out = out * 10 + static_cast<uint32_t>(c - '0');
  }
  return true;
}

// The RRULE as CrossPDA's subset (spec pim-recurrence), or false. Parts that
// say nothing new are dropped (WKST; a yearly BYMONTH or BYMONTHDAY that is
// the start's), UNTIL becomes the date of the last occurrence it allows
// (`untilDate`), and COUNT the date of the last occurrence it counts, the
// start being the first (RFC 5545).
template <typename UntilDate>
bool importRule(std::string_view raw, const uint32_t start, const UntilDate& untilDate, PString& out) {
  bool yearly = false;
  size_t at = 0;
  while (at <= raw.size()) {
    size_t end = raw.find(';', at);
    if (end == std::string_view::npos) end = raw.size();
    const std::string_view part = raw.substr(at, end - at);
    if (part.size() > 5 && sameName(part.substr(0, 5), "FREQ=")) yearly = sameName(part.substr(5), "YEARLY");
    at = end + 1;
  }
  PString kept;
  uint32_t count = 0;
  at = 0;
  while (at <= raw.size()) {
    size_t end = raw.find(';', at);
    if (end == std::string_view::npos) end = raw.size();
    const std::string_view part = raw.substr(at, end - at);
    at = end + 1;
    if (part.empty()) continue;
    const size_t eq = part.find('=');
    if (eq == std::string_view::npos) return false;
    const std::string_view key = part.substr(0, eq);
    const std::string_view value = part.substr(eq + 1);
    uint32_t n = 0;
    if (sameName(key, "WKST")) continue;
    if (sameName(key, "COUNT")) {
      if (!parseCount(value, count) || count == 0) return false;
      continue;
    }
    if (yearly && sameName(key, "BYMONTH") && parseCount(value, n) && n == start / 100 % 100) continue;
    if (yearly && sameName(key, "BYMONTHDAY") && parseCount(value, n) && n == start % 100) continue;
    if (!kept.empty()) kept.push_back(';');
    if (sameName(key, "UNTIL")) {
      DateValue until;
      if (!parseDateValue(value, until)) return false;
      const uint32_t last = untilDate(until);
      if (last < start) return false;
      char text[24];
      std::snprintf(text, sizeof(text), "UNTIL=%08lu", static_cast<unsigned long>(last));
      kept += text;
      continue;
    }
    for (const char c : part) kept.push_back((c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c);
  }
  RepeatRule rule;
  if (!parseRule(kept.data(), kept.size(), rule)) return false;
  if (count > 0 && rule.until == 0) {
    uint32_t date = start;
    for (uint32_t i = 1; i < count; ++i) {
      const uint32_t following = nextOccurrence(rule, start, addDays(date, 1));
      if (following == 0) break;
      date = following;
    }
    rule.until = date;
  }
  char text[kMaxRuleText];
  if (formatRule(rule, text, sizeof(text)) == 0) return false;
  out = text;
  return true;
}

// iCalendar priority 1-9 (1 highest, 0 none) as CrossPDA's 1-5.
uint8_t taskPriority(const uint32_t ical) {
  if (ical <= 2) return 1;
  if (ical <= 4) return 2;
  if (ical == 5) return 3;
  if (ical <= 7) return 4;
  return 5;
}

class ICalendarParser final : public Parser {
 public:
  ICalendarParser(Sink& sink, const LocalTime& local, const ImportOptions& options)
      : sink(sink), local(local), options(options) {}

  void beginFile(const char* path) override {
    filePath = path;
    const char* slash = std::strrchr(path, '/');
    fileName = slash ? slash + 1 : path;
    kind = Kind::None;
    ignoreDepth = 0;
    inAlarm = false;
    unfolder.reset();
    keys.reset();
  }

  void line(std::string_view text, const bool truncated) override {
    unfolder.push(text, truncated, [this](std::string_view whole, bool cut) { contentLine(whole, cut); });
  }

  void endFile() override {
    unfolder.flush([this](std::string_view whole, bool cut) { contentLine(whole, cut); });
    if (kind != Kind::None) {
      // Cut off without END:VEVENT or END:VTODO.
      kind = Kind::None;
      sink.skip();
    }
  }

 private:
  enum class Kind : uint8_t { None, Event, Todo };

  struct Component {
    PString uid, summary, description, location, url, rrule, startZone, startText;
    DateValue start, end, due;
    std::optional<int64_t> duration;
    std::optional<int64_t> completedAt;
    PVector<uint32_t> alarms;
    PVector<DateValue> exdates;
    PVector<PString> tags;
    uint32_t priority = 0;
    bool completed = false;
    bool changedOccurrence = false;
    bool broken = false;  // a needed line was cut off
  };

  static bool isItem(std::string_view value) { return sameName(value, "VEVENT") || sameName(value, "VTODO"); }

  void contentLine(std::string_view whole, const bool truncated) {
    ContentLine cl;
    if (!splitContentLine(whole, cl)) {
      if (truncated && kind != Kind::None && ignoreDepth == 0) item.broken = true;
      return;
    }
    if (sameName(cl.name, "BEGIN")) {
      if (ignoreDepth == 0 && !inAlarm && kind != Kind::None && isItem(cl.value)) {
        finish();  // no END before it
        kind = Kind::None;
      }
      if (ignoreDepth > 0 || inAlarm || (kind != Kind::None && !sameName(cl.value, "VALARM"))) {
        ++ignoreDepth;
      } else if (kind != Kind::None) {
        inAlarm = true;
        alarmTrigger.clear();
        alarmParams.clear();
      } else if (isItem(cl.value)) {
        kind = sameName(cl.value, "VEVENT") ? Kind::Event : Kind::Todo;
        item = Component{};
      } else if (!sameName(cl.value, "VCALENDAR")) {
        ++ignoreDepth;  // VTIMEZONE, VJOURNAL and the like
      }
      return;
    }
    if (sameName(cl.name, "END")) {
      if (ignoreDepth > 0) {
        --ignoreDepth;
      } else if (inAlarm) {
        inAlarm = false;
        alarm();
      } else if (kind != Kind::None && isItem(cl.value)) {
        finish();
        kind = Kind::None;
      }
      return;
    }
    if (ignoreDepth > 0 || kind == Kind::None) return;
    if (truncated) {
      // An attachment is never imported; other cut text would be wrong.
      if (!sameName(cl.name, "ATTACH")) item.broken = true;
      return;
    }
    if (inAlarm) {
      if (sameName(cl.name, "TRIGGER")) {
        alarmTrigger.assign(cl.value.data(), cl.value.size());
        alarmParams.assign(cl.params.data(), cl.params.size());
      }
      return;
    }
    property(cl);
  }

  // Only a trigger before the start, relative to it, fits the event's
  // "minutes before" alarms.
  void alarm() {
    if (sameName(paramValue(alarmParams, "RELATED"), "END")) return;
    int64_t minutes = 0;
    if (!parseDuration(alarmTrigger, minutes) || minutes > 0) return;
    item.alarms.push_back(static_cast<uint32_t>(-minutes));
  }

  void dateProperty(const ContentLine& cl, DateValue& out, PString* zone) {
    PString text;
    unescapeText(cl.value, text);
    if (!parseDateValue(text, out)) return;
    const std::string_view tzid = paramValue(cl.params, "TZID");
    if (zone != nullptr && !out.utc && !out.isDate && !tzid.empty()) zone->assign(tzid.data(), tzid.size());
  }

  void property(const ContentLine& cl) {
    if (sameName(cl.name, "UID")) {
      unescapeText(cl.value, item.uid);
    } else if (sameName(cl.name, "SUMMARY")) {
      unescapeText(cl.value, item.summary);
    } else if (sameName(cl.name, "DESCRIPTION")) {
      unescapeText(cl.value, item.description);
    } else if (sameName(cl.name, "LOCATION")) {
      unescapeText(cl.value, item.location);
    } else if (sameName(cl.name, "URL")) {
      unescapeText(cl.value, item.url);
    } else if (sameName(cl.name, "RRULE")) {
      item.rrule.assign(cl.value.data(), cl.value.size());
    } else if (sameName(cl.name, "RECURRENCE-ID")) {
      item.changedOccurrence = true;
    } else if (sameName(cl.name, "DTSTART")) {
      item.startText.assign(cl.value.data(), cl.value.size());
      dateProperty(cl, item.start, &item.startZone);
    } else if (sameName(cl.name, "DTEND")) {
      dateProperty(cl, item.end, nullptr);
    } else if (sameName(cl.name, "DUE")) {
      dateProperty(cl, item.due, nullptr);
    } else if (sameName(cl.name, "DURATION")) {
      int64_t minutes = 0;
      if (parseDuration(cl.value, minutes) && minutes >= 0) item.duration = minutes;
    } else if (sameName(cl.name, "EXDATE")) {
      for (const PString& one : valueParts(cl.value, ',')) {
        DateValue date;
        if (parseDateValue(one, date)) item.exdates.push_back(date);
      }
    } else if (sameName(cl.name, "CATEGORIES")) {
      for (PString& tag : valueParts(cl.value, ',')) {
        if (!tag.empty()) item.tags.push_back(std::move(tag));
      }
    } else if (sameName(cl.name, "STATUS")) {
      if (sameName(cl.value, "COMPLETED")) item.completed = true;
    } else if (sameName(cl.name, "COMPLETED")) {
      DateValue when;
      if (parseDateValue(cl.value, when)) {
        item.completed = true;
        item.completedAt = when.utc ? utcMs(when.date, when.minute) : local.join(when.date, when.minute);
      }
    } else if (sameName(cl.name, "PRIORITY")) {
      parseCount(cl.value, item.priority);
    }
  }

  // A UTC time as the date and minute in the item's own zone: the event's
  // zone when the table knows it, UTC for an event stored in UTC, else the
  // device's zone. Other times are already in it.
  void ownTime(const DateValue& value, uint32_t& date, uint16_t& minute) const {
    date = value.date;
    minute = value.minute;
    if (!value.utc || value.isDate) return;
    if (kind == Kind::Event && item.start.utc) return;
    const int64_t ms = utcMs(value.date, value.minute);
    if (kind == Kind::Event && !item.startZone.empty() && options.rules != nullptr) {
      const int index = ianaZoneIndex(item.startZone.data(), item.startZone.size());
      const char* rule = index >= 0 ? options.rules(static_cast<uint8_t>(index)) : nullptr;
      PosixZone zone;
      if (rule != nullptr && parsePosixZone(rule, zone)) {
        ZoneTime(zone).split(ms, date, minute);
        return;
      }
    }
    local.split(ms, date, minute);
  }

  void event(Item& out) {
    out.roles = kRoleEvent;
    const DateValue& start = item.start;
    if (start.isDate) {
      out.allDay = true;
      out.startDate = start.date;
      // DTEND of an all-day event is the day after its last.
      uint32_t last = start.date;
      if (item.end.present && item.end.date > start.date) {
        last = addDays(item.end.date, -1);
      } else if (item.duration && *item.duration >= 1440) {
        last = addDays(start.date, static_cast<int32_t>(*item.duration / 1440 - 1));
      }
      if (last != start.date) out.endDate = last;
    } else {
      out.startDate = start.date;
      out.startTime = start.minute;
      out.timeZone = start.utc ? PString("UTC") : item.startZone;
      uint32_t endDate = start.date;
      uint16_t endTime = start.minute;
      if (item.end.present && !item.end.isDate) {
        endDate = item.end.date;
        endTime = item.end.minute;
      } else if (item.duration) {
        addMinutes(endDate, endTime, *item.duration);
      }
      if (endDate > start.date || (endDate == start.date && endTime > start.minute)) {
        if (endDate != start.date) out.endDate = endDate;
        out.endTime = endTime;
      }
    }
    for (const uint32_t minutes : item.alarms) out.alarms.push_back(minutes);
  }

  void todo(Item& out) {
    out.roles = kRoleTask;
    if (item.due.present) {
      uint32_t date = 0;
      uint16_t minute = 0;
      ownTime(item.due, date, minute);
      out.dueDate = date;
    }
    if (item.priority != 0) out.priority = taskPriority(item.priority);
    if (item.completed) {
      out.done = true;
      out.completedAt = item.completedAt;
    }
  }

  void repeat(Item& out) {
    const bool isEvent = kind == Kind::Event;
    const uint32_t from = isEvent ? out.startDate : out.dueDate.value_or(0);
    // A timed event's last occurrence is on the UNTIL date only if it
    // starts by the UNTIL time.
    const bool timed = isEvent && !out.allDay;
    const uint16_t startMinute = timed ? item.start.minute : 0;
    auto untilDate = [&](const DateValue& until) {
      uint32_t date = 0;
      uint16_t minute = 0;
      ownTime(until, date, minute);
      if (timed && !until.isDate && minute < startMinute) date = addDays(date, -1);
      return date;
    };
    if (from != 0 && importRule(item.rrule, from, untilDate, out.repeatRule)) {
      for (const DateValue& excluded : item.exdates) {
        uint32_t date = 0;
        uint16_t minute = 0;
        ownTime(excluded, date, minute);
        out.excludedDates.push_back(date);
      }
      return;
    }
    // Imported as the first occurrence only, with the rule kept (spec).
    out.repeatRule.clear();
    if (!out.body.empty()) out.body += "\n\n";
    out.body += substitute(options.repeatNotImported, item.rrule);
  }

  void finish() {
    if (item.broken || item.changedOccurrence || (kind == Kind::Event && !item.start.present)) {
      // A changed occurrence of a series isn't imported (the series is).
      sink.skip();
      return;
    }
    Item out;
    out.title = item.summary;
    out.body = item.description;
    if (kind == Kind::Event) {
      event(out);
      out.location = item.location;
    } else {
      todo(out);
      if (!item.location.empty()) appendBodyLine(out.body, "Location", item.location);
    }
    if (!item.url.empty()) appendBodyLine(out.body, "URL", item.url);
    if (!item.rrule.empty()) repeat(out);
    if (kind == Kind::Event) out.notebook = options.notebook;  // tasks are in no notebook
    out.sourceKind = static_cast<uint8_t>(SourceKind::Import);
    out.sourceFrom = fileName.c_str();
    if (item.uid.empty()) {
      PString name = item.summary;
      name.push_back('@');
      name += item.startText;
      out.sourceReference = keys.key(filePath, name);
    } else {
      out.sourceReference = item.uid;
    }
    sink.save(out, item.tags);
  }

  Sink& sink;
  const LocalTime& local;
  ImportOptions options;  // a copy: the caller's may be a temporary
  Unfolder unfolder;
  NameKeys keys;
  PString filePath;
  PString fileName;
  Kind kind = Kind::None;
  int ignoreDepth = 0;
  bool inAlarm = false;
  PString alarmTrigger;
  PString alarmParams;
  Component item;
};

}  // namespace

std::unique_ptr<Parser> makeICalendarParser(Sink& sink, const LocalTime& local, const ImportOptions& options) {
  return std::make_unique<ICalendarParser>(sink, local, options);
}

}  // namespace pim::ui::import_detail
