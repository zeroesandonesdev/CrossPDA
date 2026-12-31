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

SeriesShift seriesShift(const Item& event, const uint32_t shown, const uint32_t to) {
  SeriesShift shift;
  const int fromYear = static_cast<int>(shown / 10000);
  const int toYear = static_cast<int>(to / 10000);
  switch (eventRepeat(event)) {
    case RepeatChoice::Monthly:
      shift.kind = SeriesShift::Kind::Months;
      shift.count =
          (toYear * 12 + static_cast<int>(to / 100 % 100)) - (fromYear * 12 + static_cast<int>(shown / 100 % 100));
      shift.day = static_cast<uint8_t>(to % 100);
      break;
    case RepeatChoice::Yearly:
      shift.kind = SeriesShift::Kind::Years;
      shift.count = toYear - fromYear;
      shift.month = static_cast<uint8_t>(to / 100 % 100);
      shift.day = static_cast<uint8_t>(to % 100);
      break;
    default:
      shift.count = dayNumber(to) - dayNumber(shown);
      break;
  }
  return shift;
}

uint32_t shiftDate(const uint32_t date, const SeriesShift& shift) {
  if (shift.kind == SeriesShift::Kind::Days) return addDays(date, shift.count);
  int year = static_cast<int>(date / 10000);
  int month = static_cast<int>(date / 100 % 100);
  if (shift.kind == SeriesShift::Kind::Months) {
    const int index = year * 12 + (month - 1) + shift.count;
    year = index / 12;
    month = index % 12 + 1;
  } else {
    year += shift.count;
    month = shift.month;
  }
  const int day = std::min<int>(shift.day, daysInMonth(year, month));
  return static_cast<uint32_t>(year * 10000 + month * 100 + day);
}

void moveSeries(Item& event, const SeriesShift& shift) {
  for (uint32_t& excluded : event.excludedDates) excluded = shiftDate(excluded, shift);
  // A simple rule may name the old weekday or day (an import); written
  // again it names none, so it follows the new start.
  const RepeatChoice choice = eventRepeat(event);
  const uint32_t start = shiftDate(event.startDate, shift);
  PString rule;
  if (choice == RepeatChoice::Weekdays) {
    // Every X day: the ticked days move with it (always a Days shift, see seriesShift).
    const uint8_t days = repeatWeekdays(event.repeatRule, event.startDate);
    if (weekdaysRuleText(rotateWeekdays(days, shift.count), start, rule)) event.repeatRule = rule;
  } else if (choice != RepeatChoice::Other && repeatRuleText(choice, rule)) {
    event.repeatRule = rule;
  }
  setEventDate(event, start);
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

void startAllDayEvent(Item& item, const uint32_t date) {
  item.roles = static_cast<uint8_t>(item.roles | kRoleEvent);
  item.startDate = date;
  item.endDate.reset();
  setAllDay(item);
}

void removeEventTime(Item& item) {
  // The start is the date the user has been seeing: a repeat's anchor, or
  // the item's only date.
  if (!item.repeatRule.empty() || !item.dueDate) item.dueDate = item.startDate;
  item.excludedDates.clear();  // changed dates stay as one-off events, as with Repeat > None
  removeRole(item, kRoleEvent);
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

bool setEventRepeatWeekdays(Item& event, const uint8_t weekdays) {
  const uint32_t start = firstWeekdayFrom(event.startDate, weekdays);
  PString text;
  if (!weekdaysRuleText(weekdays, start, text)) return false;
  event.repeatRule = text;
  // The start must be one of the days, or the event leaves its own day.
  if (start != event.startDate) setEventDate(event, start);
  return true;
}

uint32_t occurrenceEnd(const Item& event, const uint32_t start) {
  if (start == 0 || start == event.startDate) return lastDay(event);
  return addDays(start, dayNumber(lastDay(event)) - dayNumber(event.startDate));
}

size_t formatEventSpan(char* out, const size_t size, const bool allDay, const uint32_t start, const uint32_t end,
                       const uint16_t startTime, const uint16_t endTime, const DateOrder order, const bool clock24h,
                       const DateNames& names, const char* allDayText) {
  if (size == 0) return 0;
  const bool timed = !allDay && startTime != ItemSummary::kNoTime;
  const bool ends = endTime != ItemSummary::kNoTime;
  char from[kDateTextSize] = "";
  char to[kDateTextSize] = "";
  if (timed) {
    formatTime(from, sizeof(from), startTime, clock24h, names);
    formatTime(to, sizeof(to), ends ? endTime : startTime, clock24h, names);
  }
  int written = 0;
  if (end == start) {
    if (!timed) {
      written = snprintf(out, size, "%s", allDayText);
    } else if (!ends || endTime == startTime) {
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

size_t formatEventTime(char* out, const size_t size, const Item& event, uint32_t start, const DateOrder order,
                       const bool clock24h, const DateNames& names, const char* allDay) {
  if (start == 0) start = event.startDate;
  return formatEventSpan(out, size, event.allDay, start, occurrenceEnd(event, start),
                         event.startTime.value_or(ItemSummary::kNoTime), event.endTime.value_or(ItemSummary::kNoTime),
                         order, clock24h, names, allDay);
}

}  // namespace pim::ui
