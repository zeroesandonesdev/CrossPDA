package org.crosspda.hub.desktop

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.RecordId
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

fun lastDay(event: Item): Int = event.endDate ?: event.startDate

/** The weekday names, Monday first, as the repeat row shows them. */
val WEEKDAY_SHORT = listOf("Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun")

/**
 * The event over [days] days after its start (0: one day), as the edit
 * window's end date sets it. A one-day timed event that would end at or
 * before its start ends an hour later (by 23:59). False if [days] < 0.
 */
fun setEventSpan(event: Item, days: Int): Boolean {
    if (days < 0) return false
    event.endDate = if (days == 0) null else addDays(event.startDate, days)
    val s = event.startTime
    if (days == 0 && !event.allDay && s != null && (event.endTime ?: s) <= s) event.endTime = minOf(s + NEW_EVENT_MINUTES, LAST_MINUTE)
    return true
}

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

fun formatContactDate(date: Int): String = if (date / 10000 == 0) String.format(java.util.Locale.ROOT, "%02d-%02d", date / 100 % 100, date % 100) else formatDate(date)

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

// The event edit window (design D10): what it shows, and which fields OK saves.

/** Reminder choices offered, in minutes before the start (the record keeps any number of them). */
val ALARM_CHOICES = listOf(0L, 5L, 10L, 15L, 30L, 60L, 120L, 24 * 60L)

/** "At the start", "15 min before", "2 hours before", "1 day before". */
fun alarmLabel(minutes: Long): String = when {
    minutes == 0L -> "At the start"
    minutes % (24 * 60) == 0L -> (minutes / (24 * 60)).let { "$it day${if (it == 1L) "" else "s"} before" }
    minutes % 60 == 0L -> (minutes / 60).let { "$it hour${if (it == 1L) "" else "s"} before" }
    else -> "$minutes min before"
}

/**
 * An event as the edit window shows it, every field as typed. [date] and
 * [endDate] are the shown occurrence's first and last day (YYYY-MM-DD);
 * [start] and [end] are HH:MM in the event's own zone.
 */
data class EventDraft(
    val title: String,
    val body: String,
    val allDay: Boolean,
    val date: String,
    val endDate: String,
    val start: String,
    val end: String,
    val location: String,
    val repeat: RepeatChoice,
    val weekdays: Int,
    val alarms: List<Long>,
    val isPrivate: Boolean,
    val tags: List<String>,
    /** The items linked to it (either way), in the order shown. */
    val links: List<RecordId> = emptyList(),
    val notebook: RecordId = RecordId.ZERO,
    /** The projects it is in (pim-projects 6.4). */
    val projects: List<RecordId> = emptyList(),
    /** The names of new projects Save makes for it. */
    val newProjects: List<String> = emptyList(),
)

/** The window's starting values for [event] shown on [shown] (its start date for a single event). */
fun eventDraftOf(event: Item, shown: Int, tags: List<String>, links: List<RecordId> = emptyList(), notebook: RecordId = RecordId.ZERO): EventDraft {
    val span = dayNumber(lastDay(event)) - dayNumber(event.startDate)
    return EventDraft(
        title = event.title, body = event.body, allDay = event.allDay,
        date = formatDate(shown), endDate = formatDate(addDays(shown, maxOf(span, 0))),
        start = event.startTime?.let { formatTime(it) }.orEmpty(), end = event.endTime?.let { formatTime(it) }.orEmpty(),
        location = event.location, repeat = eventRepeat(event), weekdays = repeatWeekdays(event.repeatRule, event.startDate),
        alarms = event.alarms.toList(), isPrivate = event.isPrivate, tags = tags, links = links, notebook = notebook,
    )
}

/**
 * Why a draft can't be saved: [text], shown under the [field] it is about
 * (a key such as `due`, `date`, `end` or `birthday`), whose tab the window
 * shows and puts the focus in.
 */
data class DraftProblem(val field: String, val text: String)

/** The event fields a [DraftProblem] names. */
object EventField {
    const val DATE = "date"
    const val END_DATE = "endDate"
    const val START = "start"
    const val END = "end"
}

/** Why [d] can't be saved, or null. */
fun draftProblem(d: EventDraft): DraftProblem? {
    val date = parseDate(d.date) ?: return DraftProblem(EventField.DATE, "Type the date as YYYY-MM-DD")
    val endDate = parseDate(d.endDate) ?: return DraftProblem(EventField.END_DATE, "Type the end date as YYYY-MM-DD")
    if (endDate < date) return DraftProblem(EventField.END_DATE, "The end date must not be before the start date")
    if (d.allDay) return null
    val start = parseTime(d.start) ?: return DraftProblem(EventField.START, "Type the start as HH:MM")
    if (d.end.isBlank()) return null
    val end = parseTime(d.end) ?: return DraftProblem(EventField.END, "Type the end as HH:MM")
    if (endDate == date && end <= start) return DraftProblem(EventField.END, "The end must be after the start")
    return null
}

/**
 * [d] made timed (All day unticked): it starts at 9:00 as on the device and,
 * with no end, shows the hour the store gives it, so the window shows what OK saves.
 */
fun timedDraft(d: EventDraft): EventDraft {
    val start = d.start.ifBlank { "09:00" }
    val end = d.end.ifBlank { parseTime(start)?.let { formatTime(minOf(it + NEW_EVENT_MINUTES, LAST_MINUTE)) }.orEmpty() }
    return d.copy(allDay = false, start = start, end = end)
}

/** The tags in [d] that [base] lacks, and those of [base] that [d] dropped (names compared ignoring case). */
fun tagChanges(base: List<String>, d: List<String>): Pair<List<String>, List<String>> {
    fun key(s: String) = s.trim().lowercase()
    val had = base.map(::key).toSet()
    val now = d.map(::key).toSet()
    return d.filter { key(it) !in had }.distinctBy(::key) to base.filter { key(it) !in now }
}

/** Fields that belong to the whole series (repeat, private, tags, links, notebook, projects): a change to them can't be for one date only. */
fun seriesWideChanged(base: EventDraft, d: EventDraft): Boolean =
    base.repeat != d.repeat || base.weekdays != d.weekdays || base.isPrivate != d.isPrivate || base.notebook != d.notebook ||
        tagChanges(base.tags, d.tags).let { (added, removed) -> added.isNotEmpty() || removed.isNotEmpty() } ||
        base.links.toSet() != d.links.toSet() || base.projects.toSet() != d.projects.toSet() || d.newProjects.isNotEmpty()

/**
 * [d] with its start date typed as [text]: while the end date wasn't typed
 * ([endTyped] false) it follows, keeping the event's length (as moving an
 * event on the device keeps its span).
 */
fun withStartDate(d: EventDraft, base: EventDraft, text: String, endTyped: Boolean): EventDraft {
    val date = parseDate(text)
    val baseDate = parseDate(base.date)
    val baseEnd = parseDate(base.endDate)
    if (endTyped || date == null || baseDate == null || baseEnd == null) return d.copy(date = text)
    return d.copy(date = text, endDate = formatDate(addDays(date, dayNumber(baseEnd) - dayNumber(baseDate))))
}

/** The weekdays after clicking day [i] (0 = Monday): from another repeat, the start's own day stays ticked and [i] is added. */
fun toggledWeekdays(d: EventDraft, i: Int, start: Int): Int =
    if (d.repeat == RepeatChoice.Weekdays) d.weekdays xor (1 shl i) else (1 shl weekdayOf(start)) or (1 shl i)
