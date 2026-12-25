package org.crosspda.hub.desktop

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.RepeatRule
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays
import org.crosspda.hub.store.dayNumber
import org.crosspda.hub.store.daysInMonth
import org.crosspda.hub.store.weekdayOf

// Event editing as the device does it: a port of lib/PimUi PimEventEdit.cpp
// and the repeat choices of PimTaskEdit.cpp. Times are minutes from
// midnight; an edited event ends by 23:59 on its last day.

const val LAST_MINUTE = 23 * 60 + 59
const val NEW_EVENT_MINUTES = 60

/** The device's repeat picker (PimTaskEdit.h). */
enum class RepeatChoice(val label: String) {
    None("None"), Daily("Every day"), Weekly("Every week"), Fortnightly("Every 2 weeks"), Monthly("Every month"),
    Yearly("Every year"), Weekdays("On days"), Other("Other"),
}

/** [start] is the rule's start: a weekly rule on its weekday, or a monthly one on its day, is still the simple choice. */
fun repeatChoiceOf(text: String, start: Int): RepeatChoice {
    if (text.isEmpty()) return RepeatChoice.None
    var rule = RepeatRule.parse(text) ?: return RepeatChoice.Other
    if (rule.ordinal != 0 || rule.until != 0) return RepeatChoice.Other
    if (start != 0 && rule.weekdays == (1 shl weekdayOf(start))) rule = rule.copy(weekdays = 0)
    if (start != 0 && rule.monthDay == start % 100) rule = rule.copy(monthDay = 0)
    if (rule.weekdays != 0 && rule.monthDay == 0 && rule.freq == RepeatRule.Freq.Weekly && rule.interval == 1) return RepeatChoice.Weekdays
    if (rule.weekdays != 0 || rule.monthDay != 0) return RepeatChoice.Other
    if (rule.interval == 1) {
        return when (rule.freq) {
            RepeatRule.Freq.Daily -> RepeatChoice.Daily
            RepeatRule.Freq.Weekly -> RepeatChoice.Weekly
            RepeatRule.Freq.Monthly -> RepeatChoice.Monthly
            RepeatRule.Freq.Yearly -> RepeatChoice.Yearly
        }
    }
    return if (rule.freq == RepeatRule.Freq.Weekly && rule.interval == 2) RepeatChoice.Fortnightly else RepeatChoice.Other
}

/** The rule for a simple choice, counted from the item's date; null for None, Weekdays and Other. */
fun repeatRuleText(choice: RepeatChoice): String? = when (choice) {
    RepeatChoice.Daily -> RepeatRule(RepeatRule.Freq.Daily)
    RepeatChoice.Weekly -> RepeatRule(RepeatRule.Freq.Weekly)
    RepeatChoice.Fortnightly -> RepeatRule(RepeatRule.Freq.Weekly, interval = 2)
    RepeatChoice.Monthly -> RepeatRule(RepeatRule.Freq.Monthly)
    RepeatChoice.Yearly -> RepeatRule(RepeatRule.Freq.Yearly)
    else -> null
}?.format()

/** The days of a Weekdays rule (bit 0 = Monday), 0 for any other rule. */
fun repeatWeekdays(text: String, start: Int): Int =
    if (repeatChoiceOf(text, start) != RepeatChoice.Weekdays) 0 else RepeatRule.parse(text)?.weekdays ?: 0

fun rotateWeekdays(weekdays: Int, days: Int): Int {
    val n = ((days % 7) + 7) % 7
    val mask = weekdays and 0x7F
    return ((mask shl n) or (mask shr (7 - n))) and 0x7F
}

fun firstWeekdayFrom(date: Int, weekdays: Int): Int {
    if (date == 0 || weekdays and 0x7F == 0) return date
    var day = date
    var i = 0
    while (i < 7 && weekdays and (1 shl weekdayOf(day)) == 0) {
        day = addDays(day, 1)
        i++
    }
    return day
}

/** Every X day: weekly on the ticked days; only the start's own weekday is plain Every week. */
fun weekdaysRuleText(weekdays: Int, start: Int): String? {
    if (weekdays and 0x7F == 0) return null
    if (start != 0 && weekdays and 0x7F == (1 shl weekdayOf(start))) return repeatRuleText(RepeatChoice.Weekly)
    return RepeatRule(RepeatRule.Freq.Weekly, weekdays = weekdays and 0x7F).format()
}

private fun lastDay(event: Item): Int = event.endDate ?: event.startDate

/** Makes [event] an appointment on [date] from [start], an hour long (or to 23:59). */
fun startEvent(event: Item, date: Int, start: Int) {
    event.roles = event.roles or Role.EVENT
    event.allDay = false
    event.startDate = date
    event.endDate = null
    event.startTime = minOf(start, LAST_MINUTE)
    event.endTime = minOf(event.startTime!! + NEW_EVENT_MINUTES, LAST_MINUTE)
}

/** Moves a single event (or an occurrence's copy) to [date], keeping how many days it spans. */
fun setEventDate(event: Item, date: Int) {
    val span = dayNumber(lastDay(event)) - dayNumber(event.startDate)
    event.startDate = date
    event.endDate = if (span > 0) addDays(date, span) else null
}

/** A one-day event keeps its length (an all-day one gets an hour), ending by 23:59; over several days only the start changes. */
fun setEventStart(event: Item, start: Int) {
    val at = minOf(start, LAST_MINUTE)
    if (lastDay(event) != event.startDate) {
        event.allDay = false
        event.startTime = at
        if (event.endTime == null) event.endTime = at
        return
    }
    var length = NEW_EVENT_MINUTES
    val s = event.startTime
    if (!event.allDay && s != null) length = (event.endTime ?: s) - s
    event.allDay = false
    event.startTime = at
    event.endTime = minOf(at + maxOf(length, 0), LAST_MINUTE)
}

/** False (and no change) if a one-day event would end before or at its start, or it has no start time. */
fun setEventEnd(event: Item, end: Int): Boolean {
    val s = event.startTime
    if (event.allDay || s == null || end > LAST_MINUTE) return false
    if (lastDay(event) == event.startDate && end <= s) return false
    event.endTime = end
    return true
}

fun setAllDay(event: Item) {
    event.allDay = true
    event.startTime = null
    event.endTime = null
}

fun eventRepeat(event: Item): RepeatChoice = repeatChoiceOf(event.repeatRule, event.startDate)

/** Counted from the start date; Other and Weekdays are refused. */
fun setEventRepeat(event: Item, choice: RepeatChoice): Boolean {
    if (choice == RepeatChoice.None) {
        event.repeatRule = ""
        return true
    }
    event.repeatRule = repeatRuleText(choice) ?: return false
    return true
}

/** Weekly on the ticked days; the start moves to the first of them, or the event leaves its own day. */
fun setEventRepeatWeekdays(event: Item, weekdays: Int): Boolean {
    val start = firstWeekdayFrom(event.startDate, weekdays)
    event.repeatRule = weekdaysRuleText(weekdays, start) ?: return false
    if (start != event.startDate) setEventDate(event, start)
    return true
}

/** Moving a whole series so its occurrence on the shown date falls on another: by days, or by months or years onto the new day. */
data class SeriesShift(val kind: Kind = Kind.Days, val count: Int = 0, val month: Int = 0, val day: Int = 0) {
    enum class Kind { Days, Months, Years }
}

fun seriesShift(event: Item, shown: Int, to: Int): SeriesShift {
    val fromYear = shown / 10000
    val toYear = to / 10000
    return when (eventRepeat(event)) {
        RepeatChoice.Monthly -> SeriesShift(SeriesShift.Kind.Months, (toYear * 12 + to / 100 % 100) - (fromYear * 12 + shown / 100 % 100), day = to % 100)
        RepeatChoice.Yearly -> SeriesShift(SeriesShift.Kind.Years, toYear - fromYear, month = to / 100 % 100, day = to % 100)
        else -> SeriesShift(SeriesShift.Kind.Days, dayNumber(to) - dayNumber(shown))
    }
}

fun shiftDate(date: Int, shift: SeriesShift): Int {
    if (shift.kind == SeriesShift.Kind.Days) return addDays(date, shift.count)
    var year = date / 10000
    var month = date / 100 % 100
    if (shift.kind == SeriesShift.Kind.Months) {
        val index = year * 12 + (month - 1) + shift.count
        year = index / 12
        month = index % 12 + 1
    } else {
        year += shift.count
        month = shift.month
    }
    return year * 10000 + month * 100 + minOf(shift.day, daysInMonth(year, month))
}

/** Moves the series' start, span and excluded dates, writing a simple rule again so it follows the new start. */
fun moveSeries(event: Item, shift: SeriesShift) {
    event.excludedDates = event.excludedDates.map { shiftDate(it, shift) }.toMutableList()
    val choice = eventRepeat(event)
    val start = shiftDate(event.startDate, shift)
    if (choice == RepeatChoice.Weekdays) {
        val days = repeatWeekdays(event.repeatRule, event.startDate)
        weekdaysRuleText(rotateWeekdays(days, shift.count), start)?.let { event.repeatRule = it }
    } else if (choice != RepeatChoice.Other) {
        repeatRuleText(choice)?.let { event.repeatRule = it }
    }
    setEventDate(event, start)
}

/** HH:MM (or H:MM) as minutes after midnight, or null. */
fun parseTime(text: String): Int? {
    val parts = text.trim().split(':')
    if (parts.size != 2 || parts[1].length != 2) return null
    val h = parts[0].toIntOrNull() ?: return null
    val m = parts[1].toIntOrNull() ?: return null
    return if (h in 0..23 && m in 0..59) h * 60 + m else null
}

/** A birthday or anniversary: YYYY-MM-DD, or MM-DD for no year (stored as MMDD, as the device's No year). */
fun parseContactDate(text: String): Int? {
    val t = text.trim()
    val parts = t.split('-')
    if (parts.size == 2) {
        val m = parts[0].toIntOrNull() ?: return null
        val d = parts[1].toIntOrNull() ?: return null
        val date = m * 100 + d
        return date.takeIf { org.crosspda.hub.store.isValidDate(it, true) }
    }
    return parseDate(t)
}

fun formatContactDate(date: Int): String = if (date / 10000 == 0) "%02d-%02d".format(date / 100 % 100, date % 100) else formatDate(date)

/** The device's contact title (PimContacts.cpp contactTitle): first and last name, one of them, or the company. */
fun contactTitle(c: Item): String = when {
    c.firstName.isNotEmpty() && c.lastName.isNotEmpty() -> "${c.firstName} ${c.lastName}"
    c.firstName.isNotEmpty() || c.lastName.isNotEmpty() -> c.firstName.ifEmpty { c.lastName }
    else -> c.company
}

/** A month-and-day date in [year] (29 February on the 28th in other years), or 0. */
fun yearlyDate(monthDay: Int, year: Int): Int {
    val month = monthDay / 100
    if (month < 1 || month > 12 || monthDay % 100 == 0) return 0
    return year * 10000 + month * 100 + minOf(monthDay % 100, daysInMonth(year, month))
}

/** The Monday (or [firstDay], 0 = Monday) on or before [date]. */
fun startOfWeek(date: Int, firstDay: Int = 0): Int = addDays(date, -((weekdayOf(date) - firstDay + 7) % 7))
