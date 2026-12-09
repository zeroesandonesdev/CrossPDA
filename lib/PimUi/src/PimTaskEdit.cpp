#include "PimTaskEdit.h"

#include <PimRecurrence.h>

namespace pim::ui {

RepeatChoice repeatChoiceOf(const PString& text, const uint32_t due) {
  if (text.empty()) return RepeatChoice::None;
  RepeatRule rule;
  if (!parseRule(text.data(), text.size(), rule)) return RepeatChoice::Other;
  if (rule.ordinal != 0 || rule.until != 0) return RepeatChoice::Other;
  // The start's own weekday or day of the month is the same as none given.
  if (due != 0 && rule.weekdays == (1u << weekdayOf(due))) rule.weekdays = 0;
  if (due != 0 && rule.monthDay == due % 100) rule.monthDay = 0;
  if (rule.weekdays != 0 || rule.monthDay != 0) return RepeatChoice::Other;
  if (rule.interval == 1) {
    switch (rule.freq) {
      case RepeatRule::Freq::Daily:
        return RepeatChoice::Daily;
      case RepeatRule::Freq::Weekly:
        return RepeatChoice::Weekly;
      case RepeatRule::Freq::Monthly:
        return RepeatChoice::Monthly;
      default:
        return RepeatChoice::Yearly;
    }
  }
  return rule.freq == RepeatRule::Freq::Weekly && rule.interval == 2 ? RepeatChoice::Fortnightly : RepeatChoice::Other;
}

bool repeatRuleText(const RepeatChoice choice, PString& out) {
  if (choice == RepeatChoice::None || choice == RepeatChoice::Other) return false;
  RepeatRule rule;
  switch (choice) {
    case RepeatChoice::Daily:
      rule.freq = RepeatRule::Freq::Daily;
      break;
    case RepeatChoice::Weekly:
      rule.freq = RepeatRule::Freq::Weekly;
      break;
    case RepeatChoice::Fortnightly:
      rule.freq = RepeatRule::Freq::Weekly;
      rule.interval = 2;
      break;
    case RepeatChoice::Monthly:
      rule.freq = RepeatRule::Freq::Monthly;  // on the date's day
      break;
    default:
      rule.freq = RepeatRule::Freq::Yearly;
      break;
  }
  char text[kMaxRuleText];
  const size_t length = formatRule(rule, text, sizeof(text));
  if (length == 0) return false;
  out.assign(text, length);
  return true;
}

bool setRepeat(Item& task, const RepeatChoice choice, const uint32_t today) {
  if (choice == RepeatChoice::Other) return false;
  if (choice == RepeatChoice::None) {
    task.repeatRule.clear();
    task.lastHandled.reset();
    return true;
  }
  if (!task.dueDate && today == 0) return false;
  PString text;
  if (!repeatRuleText(choice, text)) return false;
  task.dueDate = task.dueDate ? *task.dueDate : today;
  task.repeatRule = text;
  restartRepeat(task, today);
  return true;
}

void restartRepeat(Item& task, const uint32_t today) {
  if (today != 0 && !task.repeatRule.empty()) task.lastHandled = addDays(today, -1);
}

uint32_t quickDueDate(const QuickDue choice, const uint32_t today) {
  if (today == 0) return 0;
  switch (choice) {
    case QuickDue::Today:
      return today;
    case QuickDue::Tomorrow:
      return addDays(today, 1);
    case QuickDue::InAWeek:
      return addDays(today, 7);
    default:
      return 0;
  }
}

bool parseTypedDate(const char* text, const size_t length, const DateOrder order, const uint32_t today,
                    uint32_t& date) {
  uint32_t numbers[3] = {};
  uint8_t digits[3] = {};
  int count = 0;
  bool inNumber = false;
  for (size_t i = 0; i < length; ++i) {
    const char c = text[i];
    if (c >= '0' && c <= '9') {
      if (!inNumber) {
        if (count == 3) return false;
        ++count;
        inNumber = true;
      }
      if (digits[count - 1] == 4) return false;
      numbers[count - 1] = numbers[count - 1] * 10 + static_cast<uint32_t>(c - '0');
      ++digits[count - 1];
    } else {
      inNumber = false;
    }
  }
  if (count < 2) return false;
  uint32_t year = 0;
  uint32_t month = 0;
  uint32_t day = 0;
  if (count == 2) {
    const bool dayFirst = order == DateOrder::DayMonthYear;
    day = dayFirst ? numbers[0] : numbers[1];
    month = dayFirst ? numbers[1] : numbers[0];
  } else if (order == DateOrder::YearMonthDay) {
    year = numbers[0];
    month = numbers[1];
    day = numbers[2];
  } else {
    const bool dayFirst = order == DateOrder::DayMonthYear;
    day = dayFirst ? numbers[0] : numbers[1];
    month = dayFirst ? numbers[1] : numbers[0];
    year = numbers[2];
  }
  if (count == 3 && digits[order == DateOrder::YearMonthDay ? 0 : 2] <= 2) year += 2000;
  if (count == 2) {
    if (today == 0) return false;  // no year typed, and this year is unknown
    year = today / 10000;
  }
  if (month < 1 || month > 12 || year < 1900 || year > 9999) return false;
  if (day < 1 || day > static_cast<uint32_t>(daysInMonth(static_cast<int>(year), static_cast<int>(month)))) {
    return false;
  }
  date = year * 10000 + month * 100 + day;
  if (count == 2 && today != 0 && date < today) {  // already passed this year: next year
    ++year;
    if (day > static_cast<uint32_t>(daysInMonth(static_cast<int>(year), static_cast<int>(month)))) return false;
    date = year * 10000 + month * 100 + day;
  }
  return true;
}

}  // namespace pim::ui
