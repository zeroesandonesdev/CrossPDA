#pragma once

// Event editing in the Calendar (pim-apps-ui design D22, "As built (4.7)"):
// new appointments, their date, times and repeat, and the time text the
// event view shows. Times are minutes from local midnight; an edited event
// ends by 23:59 on its last day, so no end is stored as midnight.
#include <PimItem.h>

#include <cstddef>
#include <cstdint>

#include "PimDateFormat.h"
#include "PimTaskEdit.h"

namespace pim::ui {

constexpr uint16_t kLastMinute = 23 * 60 + 59;
constexpr uint16_t kNewEventMinutes = 60;  // a new appointment's length

// Makes `event` an appointment on `date` from `start`, an hour long (or to
// 23:59). Other fields are kept.
void startEvent(Item& event, uint32_t date, uint16_t start);
// Moves a single event (or an occurrence's copy) to `date`, keeping how
// many days it spans.
void setEventDate(Item& event, uint32_t date);
// Gives the event a start time. A one-day event keeps its length (an
// all-day one gets an hour), ending by 23:59. Over several days only the
// start changes.
void setEventStart(Item& event, uint16_t start);
// Sets the end time; false (and no change) if a one-day event would end
// before or at its start, or the event has no start time.
bool setEventEnd(Item& event, uint16_t end);
void setAllDay(Item& event);
// A task's Event time (tasks-without-notebooks D3): makes it an all-day
// event on `date` too (startEvent() gives a timed one).
void startAllDayEvent(Item& item, uint32_t date);
// Remove event time: the event role and its fields go, and the excluded
// dates (changed dates stay as one-off events). The start's date becomes
// the due date when the item repeats (the repeat keeps its anchor) or has
// no due date (it keeps its only date).
void removeEventTime(Item& item);

// Moving a whole series so its occurrence `shown` falls on `to`: daily,
// weekly and custom rules by days; monthly by months onto `to`'s day;
// yearly by years onto `to`'s month and day (clamped to the month's end).
struct SeriesShift {
  enum class Kind : uint8_t { Days, Months, Years };
  Kind kind = Kind::Days;
  int32_t count = 0;  // days, months or years
  uint8_t month = 0;  // Years: the new month
  uint8_t day = 0;    // Months and Years: the new day
};
SeriesShift seriesShift(const Item& event, uint32_t shown, uint32_t to);
uint32_t shiftDate(uint32_t date, const SeriesShift& shift);
// Moves the series' start, span and excluded dates by `shift`, writing a
// simple rule again so it follows the new start. Changed occurrences move
// with PimStore::shiftOccurrences() and the same shiftDate().
void moveSeries(Item& event, const SeriesShift& shift);

RepeatChoice eventRepeat(const Item& event);
// Counted from the start date. Other is refused.
bool setEventRepeat(Item& event, RepeatChoice choice);
// Every X day: weekly on the ticked days (bit 0 = Monday); false if none.
bool setEventRepeatWeekdays(Item& event, uint8_t weekdays);

// The last day of the occurrence starting `start` (0: the event's own).
uint32_t occurrenceEnd(const Item& event, uint32_t start);
// "10:00-11:00", "All day", or for an event over several days the first
// and last day of the occurrence starting `start` (0: the event's own),
// "Sat 1 Aug - Sat 8 Aug", with times if it has them.
size_t formatEventTime(char* out, size_t size, const Item& event, uint32_t start, DateOrder order, bool clock24h,
                       const DateNames& names, const char* allDay);
// The same from its parts: days `start` to `end`; kNoTime for no start
// (untimed) or no end.
size_t formatEventSpan(char* out, size_t size, bool allDay, uint32_t start, uint32_t end, uint16_t startTime,
                       uint16_t endTime, DateOrder order, bool clock24h, const DateNames& names,
                       const char* allDayText);

}  // namespace pim::ui
