package org.crosspda.hub.desktop

import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays
import org.crosspda.hub.store.dayNumber
import org.crosspda.hub.store.daysInMonth

/** The Calendar's views, in tab order (design D6); Year is desktop-only. */
enum class CalendarView(val label: String) { Day("Day"), Week("Week"), Month("Month"), Year("Year") }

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
    /** Event: where it is. */
    val place: String = "",
    /** Private (its own flag or its series'), shown because private items are shown. */
    val locked: Boolean = false,
) {
    /** Target: a project's target date (pim-projects D10), shown in both modes. */
    enum class Kind { Event, Task, Birthday, Anniversary, Target }

    /** The occurrence to open: a repeating event's date in its own zone, else 0. */
    val occurrence: Int get() = if (kind == Kind.Event && repeating) eventDate else 0

    /** In an hour slot: a one-day event with a start time. */
    val timed: Boolean get() = startTime != null && date == endDate

    /** The line's text: time and title, or the contact's birthday. */
    val text: String
        get() = when (kind) {
            Kind.Birthday -> "$title's birthday"
            Kind.Anniversary -> "$title's anniversary"
            Kind.Target -> "Target: $title"
            Kind.Task -> (if (done) "✓ " else "") + title + if (carried) " (due ${formatDate(date)})" else ""
            Kind.Event -> (if (timed) formatTime(startTime!!) + " " else "") + title
        }
}

data class CalDay(val date: Int, val entries: List<CalEntry>)

/**
 * The days a view shows: Day = the day; Week = Monday to Sunday; Month = six
 * weeks from the Monday on or before the 1st; Year = the whole year.
 */
fun calendarRange(view: CalendarView, date: Int): Pair<Int, Int> = when (view) {
    CalendarView.Day -> date to date
    CalendarView.Week -> startOfWeek(date).let { it to addDays(it, 6) }
    CalendarView.Month -> {
        val first = startOfWeek(date / 100 * 100 + 1)
        first to addDays(first, 41)
    }
    CalendarView.Year -> (date / 10000 * 10000 + 101) to (date / 10000 * 10000 + 1231)
}

/** [date] moved by one view step: a day, a week, a month or a year (the day kept, clamped to the month). */
fun calendarStep(view: CalendarView, date: Int, direction: Int): Int = when (view) {
    CalendarView.Day -> addDays(date, direction)
    CalendarView.Week -> addDays(date, 7 * direction)
    CalendarView.Month -> addMonths(date, direction)
    CalendarView.Year -> addMonths(date, 12 * direction)
}

/** [date] moved by [months], the day clamped to the month's length. */
fun addMonths(date: Int, months: Int): Int {
    val index = date / 10000 * 12 + (date / 100 % 100 - 1) + months
    val year = index / 12
    val month = index % 12 + 1
    return year * 10000 + month * 100 + minOf(date % 100, daysInMonth(year, month))
}

/**
 * The days with something on them in [from]..[to], for the small months and
 * the Year view (bold days): the same entries [calendarDays] lists.
 */
fun calendarMarks(store: PimStore, from: Int, to: Int, today: Int, mode: CalendarMode, zone: java.time.ZoneId): Set<Int> =
    calendarDays(store, from, to, today, mode, zone, limit = Int.MAX_VALUE) { "" }.filter { it.entries.isNotEmpty() }.mapTo(HashSet()) { it.date }

/** The dates whose marks the Calendar shows for [view] on [date]: the shown month and the next, and the year in Year view. */
fun markRange(view: CalendarView, date: Int): Pair<Int, Int> {
    val first = date / 100 * 100 + 1
    val next = addMonths(first, 1)
    val last = next / 100 * 100 + daysInMonth(next / 10000, next / 100 % 100)
    if (view != CalendarView.Year) return first to last
    val (yFrom, yTo) = calendarRange(CalendarView.Year, date)
    return minOf(first, yFrom) to maxOf(last, yTo)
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
    store: PimStore, from: Int, to: Int, today: Int, mode: CalendarMode, zone: java.time.ZoneId,
    /** At most this many days are listed (the Month view's six weeks). */
    limit: Int = 42,
    title: (RecordId) -> String,
): List<CalDay> {
    val byDay = HashMap<Int, MutableList<CalEntry>>()
    fun add(on: Int, e: CalEntry) {
        if (on in from..to) byDay.getOrPut(on) { ArrayList() } += e
    }
    if (mode == CalendarMode.Tasks) {
        for (t in store.tasksDueBetween(from, to, today)) {
            val item = store.item(t.task) ?: continue
            add(
                t.shownOn,
                CalEntry(
                    CalEntry.Kind.Task, t.task, title(t.task), t.date, t.date, null, null, t.repeating, item.done && !t.repeating, t.shownOn != t.date,
                    locked = store.privateItem(item),
                ),
            )
        }
    } else {
        // Once per event, not per occurrence: the store hands out copies.
        class Shown(val title: String, val place: String, val locked: Boolean)
        val shown = HashMap<RecordId, Shown>()
        for (o in deviceOccurrences(store, from, to, zone)) {
            val s = shown.getOrPut(o.item) {
                val event = store.item(o.item)
                Shown(title(o.item), event?.location.orEmpty(), event != null && store.privateItem(event))
            }
            val e = CalEntry(
                CalEntry.Kind.Event, o.item, s.title, o.date, maxOf(o.endDate, o.date), o.startTime, o.endTime, o.repeating,
                eventDate = o.eventDate, place = s.place, locked = s.locked,
            )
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
                    add(on, CalEntry(kind, c.id, title(c.id), on, on, null, null, false, locked = store.privateItem(c)))
                }
            }
        }
    }
    // Target markers: every project not in the trash, in both modes (a target date is a deadline).
    store.forEachItem { p ->
        val target = p.projectTarget ?: return@forEachItem
        if (p.has(Role.PROJECT)) add(target, CalEntry(CalEntry.Kind.Target, p.id, title(p.id), target, target, null, null, false, locked = store.privateItem(p)))
    }
    fun order(e: CalEntry) = when {
        e.timed -> 5
        e.kind == CalEntry.Kind.Event -> 0
        e.kind == CalEntry.Kind.Birthday || e.kind == CalEntry.Kind.Anniversary -> 1
        // After the all-day events, as the device's Week box.
        e.kind == CalEntry.Kind.Target -> 2
        else -> if (e.carried) 3 else 4
    }
    val days = ArrayList<CalDay>()
    var d = from
    while (d <= to && dayNumber(d) - dayNumber(from) < limit) {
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

/** [date] short, as a button says it: "Tue 29 Dec". */
fun shortDay(date: Int): String = "${weekdayName(date)} ${date % 100} ${MONTH_NAMES[date / 100 % 100 - 1].take(3)}"

/** The Week view's title: "4 - 10 January 2027", or across months or years in full. */
fun weekTitle(date: Int): String {
    val (from, to) = calendarRange(CalendarView.Week, date)
    val month = { d: Int -> MONTH_NAMES[d / 100 % 100 - 1] }
    return when {
        from / 100 == to / 100 -> "${from % 100} - ${to % 100} ${month(to)} ${to / 10000}"
        from / 10000 == to / 10000 -> "${from % 100} ${month(from)} - ${to % 100} ${month(to)} ${to / 10000}"
        else -> "${from % 100} ${month(from)} ${from / 10000} - ${to % 100} ${month(to)} ${to / 10000}"
    }
}

/** The title over [view] on [date]. */
fun calendarTitle(view: CalendarView, date: Int): String = when {
    date == 0 -> ""
    view == CalendarView.Day -> dayTitle(date)
    view == CalendarView.Week -> weekTitle(date)
    view == CalendarView.Month -> monthTitle(date)
    else -> "${date / 10000}"
}

/** A timed entry in an hour grid: its minutes on the day and its lane of [lanes] side by side. */
data class Placed(val entry: CalEntry, val start: Int, val end: Int, val lane: Int, val lanes: Int)

/** The shortest box an entry gets in an hour grid, in minutes. */
const val GRID_MIN_MINUTES = 30

/**
 * [entries]' timed ones laid out on a day: by start, each in the first lane
 * free at its start; entries that overlap, directly or through others, share
 * the width equally.
 */
fun placeTimed(entries: List<CalEntry>): List<Placed> {
    val timed = entries.filter { it.timed }.map { e ->
        val s = e.startTime!!
        Triple(e, s, maxOf(e.endTime ?: s, s + GRID_MIN_MINUTES))
    }.sortedWith(compareBy({ it.second }, { it.third }))
    val out = ArrayList<Placed>()
    var group = ArrayList<Pair<Triple<CalEntry, Int, Int>, Int>>()
    val laneEnds = ArrayList<Int>()
    var groupEnd = -1
    fun flush() {
        val lanes = laneEnds.size
        for ((t, lane) in group) out += Placed(t.first, t.second, t.third, lane, lanes)
        group = ArrayList()
        laneEnds.clear()
    }
    for (t in timed) {
        if (t.second >= groupEnd) {
            flush()
            groupEnd = -1
        }
        var lane = laneEnds.indexOfFirst { it <= t.second }
        if (lane < 0) {
            lane = laneEnds.size
            laneEnds += t.third
        } else {
            laneEnds[lane] = t.third
        }
        group += t to lane
        groupEnd = maxOf(groupEnd, t.third)
    }
    flush()
    return out
}

/** The tag of [index]th entry of [day]: "entry-<day>-<text>", "#n" for the nth repeat of a text on the day. */
fun entryTag(day: CalDay, index: Int): String {
    val e = day.entries[index]
    val repeat = day.entries.take(index).count { it.text == e.text }
    return "entry-${day.date}-${e.text}" + if (repeat > 0) "#$repeat" else ""
}
