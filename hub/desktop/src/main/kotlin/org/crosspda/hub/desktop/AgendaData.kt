package org.crosspda.hub.desktop

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays
import org.crosspda.hub.store.dayNumber
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId

// The Agenda's days (design D2), as the device builds them (lib/PimUi
// PimAgenda.cpp buildAgendaDay) for the kinds the hub has: events,
// birthdays and anniversaries, tasks due or done, notes and contacts at
// their latest creation or change. Clock alarms, books read and the weather
// line stay on the device: they don't sync.

/** Longest reach back or forward, in days (kMaxAgendaReach). */
const val MAX_AGENDA_REACH = 7

/** The kinds the Agenda's category filters are set for (pim::ui AgendaKind). */
enum class AgendaKind(val label: String, val key: String) {
    Tasks("Tasks", "tasks"), Events("Events", "events"), Notes("Notes", "notes"), Contacts("Contacts", "contacts"),
}

/**
 * The categories one kind shows: [none] items with no category, [tags] the
 * categories by name. Nothing ticked shows every category (AgendaCategories::all).
 */
data class AgendaCategories(val none: Boolean = false, val tags: List<String> = emptyList()) {
    val all: Boolean get() = !none && tags.isEmpty()
}

/** What the Agenda shows (Options > Agenda; desktop-only, as area 3 doesn't sync). */
data class AgendaFilter(
    val daysBack: Int = MAX_AGENDA_REACH,
    val daysAhead: Int = MAX_AGENDA_REACH,
    val categories: Map<AgendaKind, AgendaCategories> = emptyMap(),
) {
    fun firstDay(today: Int): Int = addDays(today, -daysBack.coerceIn(0, MAX_AGENDA_REACH))
    fun lastDay(today: Int): Int = addDays(today, daysAhead.coerceIn(0, MAX_AGENDA_REACH))
}

/** One Agenda entry (pim::ui AgendaEntry); [minute] -1 is the top of the day. */
data class AgendaEntry(
    val kind: Kind,
    val minute: Int,
    val item: RecordId,
    /** Today's task, at the current minute. */
    val floating: Boolean = false,
    /** Event: its start date in its own zone, to open it. */
    val occurrence: Int = 0,
    /** Event: this day of the occurrence (0 = the first) and the days it covers. */
    val dayIndex: Int = 0,
    val dayCount: Int = 1,
    /** Task: the date it is due (0: none); before today: overdue. */
    val dueDate: Int = 0,
    /** An undated task's place in the Tasks list's order. */
    val index: Int = 0,
    /** Task: it repeats (ticking it handles the date due). */
    val repeating: Boolean = false,
    /** Event: the occurrence's times in this PC's zone (null: all day). */
    val startTime: Int? = null,
    val endTime: Int? = null,
) {
    /** In the device's order of kinds at one minute (Alarm and Reading, device-only, left out). */
    enum class Kind { Event, Birthday, Anniversary, Target, Task, TaskDone, Note, Contact }
}

/** Ranks at one minute: a floating task after every other entry (kFloatingRank). */
private fun rankOf(e: AgendaEntry): Int = if (e.floating) 9 else e.kind.ordinal + 1

private fun subOf(e: AgendaEntry): Long = when {
    e.kind == AgendaEntry.Kind.Event -> e.dayIndex.toLong()
    e.floating -> if (e.dueDate != 0) dayNumber(e.dueDate).toLong() else Long.MAX_VALUE
    else -> 0
}

/** The device's order (PimAgenda.cpp before()). */
val AGENDA_ORDER: Comparator<AgendaEntry> = Comparator { a, b ->
    if (a.minute != b.minute) return@Comparator a.minute.compareTo(b.minute)
    val ra = rankOf(a)
    val rb = rankOf(b)
    if (ra != rb) return@Comparator ra.compareTo(rb)
    val sa = subOf(a)
    val sb = subOf(b)
    if (sa != sb) return@Comparator sa.compareTo(sb)
    if (a.floating && a.dueDate == 0 && a.index != b.index) return@Comparator a.index.compareTo(b.index)
    if (a.item != b.item) return@Comparator a.item.compareTo(b.item)
    a.index.compareTo(b.index)
}

/** UTF-8 bytes compared with ASCII case folded, then length, as PimCategories nameBefore. */
internal fun nameBefore(x: String, y: String): Int {
    val a = x.toByteArray(Charsets.UTF_8)
    val b = y.toByteArray(Charsets.UTF_8)
    for (i in 0 until minOf(a.size, b.size)) {
        val ca = asciiLower(a[i].toInt() and 0xFF)
        val cb = asciiLower(b[i].toInt() and 0xFF)
        if (ca != cb) return ca.compareTo(cb)
    }
    return a.size.compareTo(b.size)
}

private fun asciiLower(c: Int): Int = if (c in 'A'.code..'Z'.code) c + 32 else c

/**
 * An item's category (PimCategories categoryOf): its tag first by name, as
 * the tag of that name the store picks (case duplicates from two copies are
 * one category); zero for none.
 */
fun categoryOf(store: PimStore, item: RecordId): RecordId {
    var first: RecordId? = null
    var firstName = ""
    for (t in store.tagsOf(item)) {
        val name = store.tag(t)?.name ?: continue
        val order = if (first == null) -1 else nameBefore(name, firstName).let { if (it != 0) it else t.compareTo(first) }
        if (order < 0) {
            first = t
            firstName = name
        }
    }
    return first?.let { store.tagNamed(firstName) ?: it } ?: RecordId.ZERO
}

/** The name of [item]'s category, or "". */
fun categoryName(store: PimStore, item: RecordId): String = categoryOf(store, item).takeIf { !it.isZero }?.let { store.tag(it)?.name }.orEmpty()

/** The ticked categories as the store has them now (liveAgendaCategories): names gone are dropped; none left reads as all. */
private class LiveCategories(val none: Boolean, val tags: Set<RecordId>) {
    val all: Boolean get() = !none && tags.isEmpty()
}

private fun live(store: PimStore, c: AgendaCategories?): LiveCategories {
    if (c == null) return LiveCategories(false, emptySet())
    return LiveCategories(c.none, c.tags.mapNotNull { store.tagNamed(it) }.toSet())
}

/** A local date (YYYYMMDD) and minute for [ms] in [zone]. */
private fun split(ms: Long, zone: ZoneId): Pair<Int, Int> {
    val t = Instant.ofEpochMilli(ms).atZone(zone)
    return (t.year * 10000 + t.monthValue * 100 + t.dayOfMonth) to (t.hour * 60 + t.minute)
}

/** A task with a repeat rule (ItemSummary::kRepeats: any rule text, as PimAgenda's isDoneTask reads it). */
private fun repeatingTask(item: Item): Boolean = item.has(Role.TASK) && item.repeatRule.isNotEmpty()

/**
 * [date]'s entries in time order, as buildAgendaDay: events on each day
 * they cover (a timed one at its start on its first day, at the top of the
 * day otherwise), tasks due that day as the Calendar's Tasks mode lists them
 * (today's at [nowMinute], undone undated ones too), tasks done that day at
 * their completion, birthdays and anniversaries at the top of the day, notes
 * and contacts at their latest creation or change if it was that day. Times
 * are this PC's ([zone]); private items follow the store's private setting.
 */
fun buildAgendaDay(store: PimStore, filter: AgendaFilter, date: Int, today: Int, nowMinute: Int, zone: ZoneId): List<AgendaEntry> {
    val out = ArrayList<AgendaEntry>()
    val cats = AgendaKind.entries.associateWith { live(store, filter.categories[it]) }
    // Category of each item, read once per day.
    val categoryCache = HashMap<RecordId, RecordId>()
    fun inCategories(kind: AgendaKind, item: RecordId): Boolean {
        val c = cats.getValue(kind)
        if (c.all) return true
        val tag = categoryCache.getOrPut(item) { categoryOf(store, item) }
        return if (tag.isZero) c.none else tag in c.tags
    }

    // Events.
    for (o in deviceOccurrences(store, date, date, zone)) {
        val event = store.item(o.item) ?: continue
        if (!inCategories(AgendaKind.Events, o.item)) continue
        val end = maxOf(o.endDate, o.date)
        if (date < o.date || date > end) continue
        val index = dayNumber(date) - dayNumber(o.date)
        val allDay = event.allDay || o.startTime == null
        out += AgendaEntry(
            AgendaEntry.Kind.Event, if (index == 0 && !allDay) o.startTime!! else -1, o.item,
            occurrence = o.eventDate, dayIndex = index, dayCount = dayNumber(end) - dayNumber(o.date) + 1,
            startTime = if (allDay) null else o.startTime, endTime = if (allDay) null else o.endTime,
        )
    }

    // Tasks due that day (an undone one due earlier carried to today).
    for (t in store.tasksDueBetween(date, date, today)) {
        val task = store.item(t.task) ?: continue
        if (task.has(Role.EVENT) || !inCategories(AgendaKind.Tasks, t.task)) continue
        if (!t.repeating && task.done) continue // listed when it was done
        val floating = date == today
        out += AgendaEntry(
            AgendaEntry.Kind.Task, if (floating) nowMinute else -1, t.task, floating = floating, dueDate = t.date, repeating = t.repeating,
        )
    }
    if (date == today) {
        // Undone tasks with no due date, after the dated ones: priority, then title (owner, 2026-12-15).
        val undated = ArrayList<Item>()
        store.forEachItem { s ->
            if (s.has(Role.TASK) && !s.has(Role.EVENT) && (s.dueDate ?: 0) == 0 && !s.done && inCategories(AgendaKind.Tasks, s.id)) undated += s
        }
        undated.sortWith(
            compareBy<Item> { it.priority }.thenComparator { a, b -> compareBytes(a.title, b.title) }.thenBy { it.id },
        )
        for ((i, s) in undated.withIndex()) out += AgendaEntry(AgendaEntry.Kind.Task, nowMinute, s.id, floating = true, index = i)
    }

    store.forEachItem { s ->
        if (s.has(Role.EVENT)) {
            // Events are listed as their occurrences; birthdays below are contacts'.
        } else if (s.has(Role.TASK)) {
            // Done tasks at their completion; a repeating one keeps its last.
            val doneAt = s.completedAt ?: 0
            if (doneAt != 0L && (s.done || repeatingTask(s))) {
                val (day, minute) = split(doneAt, zone)
                if (day == date && inCategories(AgendaKind.Tasks, s.id)) out += AgendaEntry(AgendaEntry.Kind.TaskDone, minute, s.id)
            }
        } else if (s.has(Role.CONTACT) || s.has(Role.NOTE)) {
            // At the latest creation or change only.
            val (day, minute) = split(maxOf(s.created, s.changed), zone)
            if (day == date) {
                if (s.has(Role.CONTACT)) {
                    if (inCategories(AgendaKind.Contacts, s.id)) out += AgendaEntry(AgendaEntry.Kind.Contact, minute, s.id)
                } else if (inCategories(AgendaKind.Notes, s.id)) {
                    out += AgendaEntry(AgendaEntry.Kind.Note, minute, s.id)
                }
            }
        }
        // A project's target date (pim-projects D10, D18): every project not in the trash, all day, whatever the categories.
        if (s.has(Role.PROJECT) && s.projectTarget == date) out += AgendaEntry(AgendaEntry.Kind.Target, -1, s.id)
        // Birthdays and anniversaries follow the Contacts categories (owner, 2026-12-16).
        val year = date / 10000
        val birthday = s.birthday?.let { it != 0 && yearlyDate(it % 10000, year) == date } == true
        val anniversary = s.anniversary?.let { it != 0 && yearlyDate(it % 10000, year) == date } == true
        if ((birthday || anniversary) && inCategories(AgendaKind.Contacts, s.id)) {
            if (birthday) out += AgendaEntry(AgendaEntry.Kind.Birthday, -1, s.id)
            if (anniversary) out += AgendaEntry(AgendaEntry.Kind.Anniversary, -1, s.id)
        }
    }
    out.sortWith(AGENDA_ORDER)
    return out
}

/** UTF-8 byte order, as the device compares titles. */
private fun compareBytes(x: String, y: String): Int {
    val a = x.toByteArray(Charsets.UTF_8)
    val b = y.toByteArray(Charsets.UTF_8)
    for (i in 0 until minOf(a.size, b.size)) {
        val d = (a[i].toInt() and 0xFF) - (b[i].toInt() and 0xFF)
        if (d != 0) return d
    }
    return a.size - b.size
}

// --- What the Agenda panel draws ---

/** One Agenda line, ready to draw. */
data class AgendaRow(
    /** Unique within its day. */
    val key: String,
    val kind: AgendaEntry.Kind,
    val item: RecordId,
    /** "09:00", "all day", or "" (a task with no time, or today's under the now line). */
    val time: String,
    val title: String,
    val detail: String,
    /** null: no checkbox; else whether it is ticked. */
    val checked: Boolean?,
    val floating: Boolean,
    val locked: Boolean,
    /** The minute it sits at (-1: the top of the day). */
    val minute: Int,
    /** For opening: an event's occurrence date (else 0); a task's date due (else 0). */
    val occurrence: Int,
    val dueDate: Int,
    val repeating: Boolean,
    /** An event that repeats: Delete from the Agenda would be ambiguous. */
    val seriesEvent: Boolean,
    /** The text the status bar shows when it is selected. */
    val status: String,
)

/** One Agenda day: its date and lines; null lines: not built yet (far from the part in view). */
data class AgendaDayView(val date: Int, val rows: List<AgendaRow>?)

/** Days built either side of the ones in view, so a scroll rarely meets an unbuilt day. */
const val AGENDA_MARGIN = 2

private const val MONTHS = "JanFebMarAprMayJunJulAugSepOctNovDec"

/** "24 Dec". */
fun shortDate(d: Int): String = "${d % 100} ${MONTHS.substring((d / 100 % 100 - 1) * 3, (d / 100 % 100) * 3)}"

/** "Saturday 26 December 2026". */
fun longDate(d: Int): String = LocalDate.of(d / 10000, d / 100 % 100, d % 100).let { ld ->
    val day = ld.dayOfWeek.getDisplayName(java.time.format.TextStyle.FULL, java.util.Locale.ENGLISH)
    val month = ld.month.getDisplayName(java.time.format.TextStyle.FULL, java.util.Locale.ENGLISH)
    "$day ${ld.dayOfMonth} $month ${ld.year}"
}

/** Every day of the reach, the [wanted] ones built; on the store's worker. */
fun agendaDays(store: PimStore, filter: AgendaFilter, today: Int, nowMinute: Int, zone: ZoneId, wanted: (Int) -> Boolean = { true }): List<AgendaDayView> {
    val out = ArrayList<AgendaDayView>()
    var d = filter.firstDay(today)
    val last = filter.lastDay(today)
    while (d <= last) {
        val rows = if (!wanted(d)) null else {
            val seen = HashMap<String, Int>()
            buildAgendaDay(store, filter, d, today, nowMinute, zone).mapNotNull { e ->
                agendaRow(store, e, d, today)?.let { r ->
                    // Keys stay put while lines come and go, so the pick and the scroll position hold.
                    val n = seen.merge(r.key, 1, Int::plus)!!
                    if (n == 1) r else r.copy(key = "${r.key}#$n")
                }
            }
        }
        out += AgendaDayView(d, rows)
        d = addDays(d, 1)
    }
    return out
}

private fun agendaRow(store: PimStore, e: AgendaEntry, date: Int, today: Int): AgendaRow? {
    val item = store.item(e.item) ?: return null
    val title = displayTitle(item)
    val category = categoryName(store, item.id)
    val time = if (e.floating || e.minute < 0) {
        if (e.kind == AgendaEntry.Kind.Event || e.kind == AgendaEntry.Kind.Birthday || e.kind == AgendaEntry.Kind.Anniversary || e.kind == AgendaEntry.Kind.Target) "all day" else ""
    } else {
        formatTime(e.minute)
    }
    val key = "${e.kind.name}-${e.item}-${e.occurrence}-${e.dayIndex}"
    fun age(from: Int?): String = from?.takeIf { it / 10000 in 1 until date / 10000 }?.let { " (${date / 10000 - it / 10000})" }.orEmpty()
    val name = contactTitle(item).ifEmpty { title }
    val (shownTitle, detail) = when (e.kind) {
        AgendaEntry.Kind.Event -> {
            val span = if (e.dayCount > 1) " (day ${e.dayIndex + 1} of ${e.dayCount})" else ""
            val start = e.startTime
            val times = when {
                start == null -> "all day"
                e.endTime != null && e.dayCount == 1 -> "${formatTime(start)}\u2013${formatTime(e.endTime)}"
                else -> formatTime(start)
            }
            (title + span) to listOf(times, item.location, category).filter { it.isNotBlank() }.joinToString(" \u00b7 ")
        }
        AgendaEntry.Kind.Birthday -> "$name's birthday${age(item.birthday)}" to category
        AgendaEntry.Kind.Anniversary -> "$name's anniversary${age(item.anniversary)}" to category
        AgendaEntry.Kind.Target -> "Target: $title" to "Project"
        AgendaEntry.Kind.Task -> {
            val due = if (e.dueDate != 0 && e.dueDate < today) "due ${shortDate(e.dueDate)}" else ""
            title to listOf(due, category, "P${item.priority}").filter { it.isNotBlank() }.joinToString(" \u00b7 ")
        }
        AgendaEntry.Kind.TaskDone -> title to listOf("done", category).filter { it.isNotBlank() }.joinToString(" \u00b7 ")
        AgendaEntry.Kind.Note -> (if (item.changed > item.created) "Note edited: $title" else "Note added: $title") to category
        AgendaEntry.Kind.Contact -> (if (item.changed > item.created) "Contact edited: $name" else "Contact added: $name") to category
    }
    val checked = when (e.kind) {
        AgendaEntry.Kind.Task -> false
        AgendaEntry.Kind.TaskDone -> true
        else -> null
    }
    val status = listOf(shownTitle, if (time.isNotEmpty() && time != "all day" && e.kind != AgendaEntry.Kind.Event) time else "", detail)
        .filter { it.isNotBlank() }.joinToString(", ")
    return AgendaRow(
        key, e.kind, e.item, time, shownTitle, detail, checked, e.floating, store.privateItem(item), e.minute,
        e.occurrence, e.dueDate, e.repeating || ((e.kind == AgendaEntry.Kind.Task || e.kind == AgendaEntry.Kind.TaskDone) && repeatingTask(item)),
        e.kind == AgendaEntry.Kind.Event && item.repeatRule.isNotEmpty(), status,
    )
}

/** Where today's "now" line goes: before the first floating task, else before the first entry after [nowMinute]. */
fun nowLineIndex(rows: List<AgendaRow>, nowMinute: Int): Int {
    val floating = rows.indexOfFirst { it.floating }
    if (floating >= 0) return floating
    val later = rows.indexOfFirst { it.minute > nowMinute }
    return if (later >= 0) later else rows.size
}
