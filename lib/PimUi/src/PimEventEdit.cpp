#include "PimEventEdit.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <cstdio>

namespace pim::ui {

namespace {

uint32_t lastDay(const Item& event) { return event.endDate ? *event.endDate : event.startDate; }

}  // namespace

void startEvent(Item& event, const uint32_t date, const uint16_t start) {
  event.roles = static_cast<uint8_t>(event.roles | kRoleEvent);
  event.allDay = false;
  event.startDate = date;
  event.endDate.reset();
  event.startTime = std::min(start, kLastMinute);
  event.endTime = static_cast<uint16_t>(std::min<int>(*event.startTime + kNewEventMinutes, kLastMinute));
}

void setEventDate(Item& event, const uint32_t date) {
  const int32_t span = dayNumber(lastDay(event)) - dayNumber(event.startDate);
  event.startDate = date;
  if (span > 0) {
    event.endDate = addDays(date, span);
  } else {
    event.endDate.reset();
  }
}

void setEventStart(Item& event, const uint16_t start) {
  const uint16_t at = std::min(start, kLastMinute);
  if (lastDay(event) != event.startDate) {  // over several days: the end stays
    event.allDay = false;
    event.startTime = at;
    if (!event.endTime) event.endTime = at;
    return;
  }
  int length = kNewEventMinutes;
  if (!event.allDay && event.startTime) length = (event.endTime ? *event.endTime : *event.startTime) - *event.startTime;
  event.allDay = false;
  event.startTime = at;
  event.endTime = static_cast<uint16_t>(std::min<int>(at + std::max(length, 0), kLastMinute));
}

bool setEventEnd(Item& event, const uint16_t end) {
  if (event.allDay || !event.startTime || end > kLastMinute) return false;
  if (lastDay(event) == event.startDate && end <= *event.startTime) return false;
  event.endTime = end;
  return true;
}

void setAllDay(Item& event) {
  event.allDay = true;
  event.startTime.reset();
  event.endTime.reset();
}

RepeatChoice eventRepeat(const Item& event) { return repeatChoiceOf(event.repeatRule, event.startDate); }

bool setEventRepeat(Item& event, const RepeatChoice choice) {
  if (choice == RepeatChoice::None) {
    event.repeatRule.clear();
    return true;
  }
  PString text;
  if (!repeatRuleText(choice, text)) return false;
  event.repeatRule = text;
  return true;
}

uint32_t occurrenceEnd(const Item& event, const uint32_t start) {
  if (start == 0 || start == event.startDate) return lastDay(event);
  return addDays(start, dayNumber(lastDay(event)) - dayNumber(event.startDate));
}

size_t formatEventTime(char* out, const size_t size, const Item& event, uint32_t start, const DateOrder order,
                       const bool clock24h, const DateNames& names, const char* allDay) {
  if (size == 0) return 0;
  if (start == 0) start = event.startDate;
  const bool timed = !event.allDay && event.startTime;
  char from[kDateTextSize] = "";
  char to[kDateTextSize] = "";
  if (timed) {
    formatTime(from, sizeof(from), *event.startTime, clock24h, names);
    formatTime(to, sizeof(to), event.endTime ? *event.endTime : *event.startTime, clock24h, names);
  }
  int written = 0;
  const uint32_t end = occurrenceEnd(event, start);
  if (end == start) {
    if (!timed) {
      written = snprintf(out, size, "%s", allDay);
    } else if (!event.endTime || *event.endTime == *event.startTime) {
      written = snprintf(out, size, "%s", from);  // no end (an import)
    } else {
      written = snprintf(out, size, "%s-%s", from, to);
    }
  } else {
    char first[kDateTextSize];
    char last[kDateTextSize];
    formatDate(first, sizeof(first), start, DateStyle::Short, order, names);
    formatDate(last, sizeof(last), end, DateStyle::Short, order, names);
    written = timed ? snprintf(out, size, "%s %s - %s %s", first, from, last, to)
                    : snprintf(out, size, "%s - %s", first, last);
  }
  return written < 0 ? 0 : std::min(static_cast<size_t>(written), size - 1);
}

}  // namespace pim::ui
