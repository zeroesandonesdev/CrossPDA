package org.crosspda.hub.desktop

import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays
import org.crosspda.hub.store.dayNumber
import org.crosspda.hub.store.daysInMonth

enum class CalendarView { Month, Day }

/** What the Calendar shows, as the device's switch: events, birthdays and anniversaries, or tasks. */
enum class CalendarMode { Events, Tasks }

/** One line on a calendar day (lib/PimUi CalendarEntry). */
data class CalEntry(
    val kind: Kind,
    val item: RecordId,
    val title: String,
    /** Event: this occurrence's start; task: its due date (earlier than the day when carried); others: the day. */
    val date: Int,
    val endDate: Int,
    val startTime: Int?,
    val endTime: Int?,
    /** An occurrence from a series (the item is the series), or a repeating task. */
    val repeating: Boolean,
    val done: Boolean = false,
    val carried: Boolean = false,
    /** Event: the start date in its own zone, which names the occurrence for opening and editing. */
    val eventDate: Int = date,
) {
    enum class Kind { Event, Task, Birthday, Anniversary }

    /** In an hour slot: a one-day event with a start time. */
    val timed: Boolean get() = startTime != null && date == endDate

    /** The line's text: time and title, or the contact's birthday. */
    val text: String
        get() = when (kind) {
            Kind.Birthday -> "$title's birthday"
            Kind.Anniversary -> "$title's anniversary"
            Kind.Task -> (if (done) "✓ " else "") + title + if (carried) " (due ${formatDate(date)})" else ""
            Kind.Event -> (if (timed) formatTime(startTime!!) + " " else "") + title
        }
}

data class CalDay(val date: Int, val entries: List<CalEntry>)

/** The days a view shows: Month = six weeks from the Monday on or before the 1st; Day = the day. */
fun calendarRange(view: CalendarView, date: Int): Pair<Int, Int> = when (view) {
    CalendarView.Day -> date to date
    CalendarView.Month -> {
        val first = startOfWeek(date / 100 * 100 + 1)
        first to addDays(first, 41)
    }
}

/** [date] moved by one view step: a month (the day kept, clamped) or a day. */
fun calendarStep(view: CalendarView, date: Int, direction: Int): Int = when (view) {
    CalendarView.Day -> addDays(date, direction)
    CalendarView.Month -> {
        val index = date / 10000 * 12 + (date / 100 % 100 - 1) + direction
        val year = index / 12
        val month = index % 12 + 1
        year * 10000 + month * 100 + minOf(date % 100, daysInMonth(year, month))
    }
}

/**
 * Each day's entries for [from]..[to], as lib/PimUi CalendarDataSource::build:
 * Events mode: event occurrences on every day they cover (in [zone], this PC's time), then birthdays and
 * anniversaries every year; Tasks mode: tasks by due day, undone ones due
 * earlier carried to [today]. Per day: untimed events, birthdays and
 * anniversaries, carried tasks (oldest first), other tasks, then timed events
 * by start; ties by title, then item.
 */
fun calendarDays(
    store: PimStore, from: Int, to: Int, today: Int, mode: CalendarMode, zone: java.time.ZoneId, title: (RecordId) -> String,
): List<CalDay> {
    val byDay = HashMap<Int, MutableList<CalEntry>>()
    fun add(on: Int, e: CalEntry) {
        if (on in from..to) byDay.getOrPut(on) { ArrayList() } += e
    }
    if (mode == CalendarMode.Tasks) {
        for (t in store.tasksDueBetween(from, to, today)) {
            val item = store.item(t.task) ?: continue
            add(t.shownOn, CalEntry(CalEntry.Kind.Task, t.task, title(t.task), t.date, t.date, null, null, t.repeating, item.done && !t.repeating, t.shownOn != t.date))
        }
    } else {
        for (o in deviceOccurrences(store, from, to, zone)) {
            val e = CalEntry(CalEntry.Kind.Event, o.item, title(o.item), o.date, maxOf(o.endDate, o.date), o.startTime, o.endTime, o.repeating, eventDate = o.eventDate)
            var d = maxOf(e.date, from)
            while (d <= minOf(e.endDate, to)) {
                add(d, e)
                d = addDays(d, 1)
            }
        }
        // Every year, without the year.
        store.forEachItem { c ->
            if (!c.has(Role.CONTACT)) return@forEachItem
            for ((kind, date) in listOf(CalEntry.Kind.Birthday to c.birthday, CalEntry.Kind.Anniversary to c.anniversary)) {
                val monthDay = (date ?: continue) % 10000
                for (year in from / 10000..to / 10000) {
                    val on = yearlyDate(monthDay, year)
                    if (on == 0) break
                    add(on, CalEntry(kind, c.id, title(c.id), on, on, null, null, false))
                }
            }
        }
    }
    fun order(e: CalEntry) = when {
        e.timed -> 4
        e.kind == CalEntry.Kind.Event -> 0
        e.kind == CalEntry.Kind.Birthday || e.kind == CalEntry.Kind.Anniversary -> 1
        else -> if (e.carried) 2 else 3
    }
    val days = ArrayList<CalDay>()
    var d = from
    while (d <= to && dayNumber(d) - dayNumber(from) < 42) {
        val list = byDay[d].orEmpty().sortedWith(
            compareBy<CalEntry>({ order(it) }, { it.startTime ?: PimStore.NO_TIME }, { if (it.carried) it.date else 0 }, { it.title }, { it.item }, { it.kind }),
        )
        days += CalDay(d, list)
        d = addDays(d, 1)
    }
    return days
}

private const val WEEKDAY_NAMES = "MonTueWedThuFriSatSun"
private val MONTH_NAMES = listOf("January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December")

fun weekdayName(date: Int): String = org.crosspda.hub.store.weekdayOf(date).let { WEEKDAY_NAMES.substring(it * 3, it * 3 + 3) }

fun monthTitle(date: Int): String = "${MONTH_NAMES[date / 100 % 100 - 1]} ${date / 10000}"

fun dayTitle(date: Int): String = "${weekdayName(date)} ${date % 100} ${MONTH_NAMES[date / 100 % 100 - 1]} ${date / 10000}"
