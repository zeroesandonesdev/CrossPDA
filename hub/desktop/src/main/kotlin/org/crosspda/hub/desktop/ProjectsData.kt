package org.crosspda.hub.desktop

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.LinkType
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays
import java.time.ZoneId

// The Projects screen (pim-projects D9, D14, D18): the project list and the
// project page, as one list of sections. Ports of the device's projectList
// and projectGroups (lib/PimUi PimProjects.cpp); the Tasks section is
// taskLines with the project's members (memberTaskRows, D17).

/** One row of the project list. */
data class ProjectLine(val id: RecordId, val title: String, val start: Int, val target: Int, val locked: Boolean) {
    /** "Target: 30 Sep 2025" or "No target" (the word keeps it from being read as the start date, D18). */
    val targetText: String get() = if (target != 0) "Target: ${dayMonthYear(target)}" else "No target"
}

/** "30 Sep 2025". */
fun dayMonthYear(d: Int): String = "${shortDate(d)} ${d / 10000}"

/** A date of a project, or "No date" (the device's date choice wording). */
fun projectDateText(d: Int): String = if (d != 0) dayMonthYear(d) else "No date"

/**
 * The D18 project order (list, Tasks drop-down, item projects): target date
 * (none last), then title ignoring case, then the exact title, then ID.
 */
val PROJECT_ORDER: Comparator<Item> = compareBy<Item> { (it.projectTarget ?: 0) == 0 }
    .thenBy { it.projectTarget ?: 0 }
    .thenBy { it.title.lowercase() }
    .thenBy { it.title }
    .thenBy { it.id }

/** The listed projects (none trashed; private ones only while shown) in [PROJECT_ORDER]. */
fun projectItems(store: PimStore): List<Item> = store.itemsWithRole(Role.PROJECT).mapNotNull { store.item(it) }.sortedWith(PROJECT_ORDER)

/** The project list: [projectItems], kept to those holding every word of [query] (the store's search) when it isn't blank. */
fun projectLines(store: PimStore, query: String): List<ProjectLine> {
    val hits = query.takeIf { it.isNotBlank() }?.let { store.search(it).toHashSet() }
    return projectItems(store).filter { hits == null || it.id in hits }.map {
        ProjectLine(it.id, displayTitle(it), it.projectStart ?: 0, it.projectTarget ?: 0, store.privateItem(it))
    }
}

/** One event, note or contact row of a project page: the item, what is shown for it, and its type (its section's role). */
data class MemberLine(val id: RecordId, val title: String, val detail: String, val locked: Boolean, val role: Int)

/** A project page's sections, in the D9 order. */
enum class ProjectSection(val label: String, val role: Int) {
    Tasks("Tasks", Role.TASK), Events("Events", Role.EVENT), Notes("Notes", Role.NOTE), Contacts("Contacts", Role.CONTACT),
}

/**
 * A project as its page shows it (D18): the header's fields, then the
 * Tasks section (open tasks by the member rule, each with its open subtasks
 * nested) and the Events, Notes and Contacts sections.
 */
data class ProjectPage(
    val id: RecordId, val title: String, val start: Int, val target: Int, val description: String, val locked: Boolean,
    val tasks: List<TaskLine>, val events: List<MemberLine>, val notes: List<MemberLine>, val contacts: List<MemberLine>,
    /** The members shown (a task row may be a member's subtask, which can't be removed from the project). */
    val members: Set<RecordId> = emptySet(),
    /** The members Delete names as kept, by section: tasks (done ones too), events, notes, contacts (projectMemberCounts). */
    val kept: List<Int> = List(ProjectSection.entries.size) { 0 },
) {
    /** Nothing in any section: the page says so and names Link. */
    val empty: Boolean get() = tasks.isEmpty() && events.isEmpty() && notes.isEmpty() && contacts.isEmpty()

    fun rows(section: ProjectSection): Int = when (section) {
        ProjectSection.Tasks -> tasks.size
        ProjectSection.Events -> events.size
        ProjectSection.Notes -> notes.size
        ProjectSection.Contacts -> contacts.size
    }
}

/** How far ahead an event's next date is looked for: ten years (PimProjects.h kEventLookAheadDays). */
const val EVENT_LOOK_AHEAD_DAYS = 3653

/** The windows an event's next date is looked for in, in days from today: a month, a year, then the whole look-ahead. */
private val AHEAD_WINDOWS = intArrayOf(31, 366, EVENT_LOOK_AHEAD_DAYS)

/** The windows back from today for an event with nothing ahead; 0 is from its first date. */
private val BACK_WINDOWS = intArrayOf(31, 366, 0)

/**
 * Project [id]'s page, or null if it isn't a listed project. [today] and
 * [zone] date the events and the tasks as the Agenda does.
 */
fun projectPage(store: PimStore, id: RecordId, today: Int, zone: ZoneId): ProjectPage? {
    val project = store.item(id)?.takeIf { it.has(Role.PROJECT) && store.isListed(it.id) } ?: return null
    val members = store.membersOf(id).mapNotNull { store.item(it) }
    val ids = members.mapTo(HashSet()) { it.id }
    val tasks = taskLines(store, TaskView(show = TaskShow.Open, order = TaskOrder.DuePriority), today, members = ids)
    val events = eventLines(store, members.filter { it.has(Role.EVENT) }, today, zone)
    val notes = members.filter { it.has(Role.NOTE) }.sortedWith(compareByDescending<Item> { it.changed }.thenBy { it.id })
        .map { MemberLine(it.id, displayTitle(it), changedText(it.changed, zone), store.privateItem(it), Role.NOTE) }
    val contacts = members.filter { it.has(Role.CONTACT) }
        .sortedWith(compareBy<Item>({ it.lastName.trim().ifEmpty { contactListName(it) }.lowercase() }, { it.firstName.trim().lowercase() }, { it.id }))
        .map { MemberLine(it.id, contactListName(it), primaryText(it), store.privateItem(it), Role.CONTACT) }
    return ProjectPage(
        project.id, displayTitle(project), project.projectStart ?: 0, project.projectTarget ?: 0, project.body, store.privateItem(project),
        tasks, events, notes, contacts, ids,
        ProjectSection.entries.map { sec -> members.count { it.has(sec.role) } },
    )
}

/**
 * Delete's question for [page] (D11, D14): the project goes to the Trash and
 * its members stay, named by kind: "Its 3 tasks and 1 note stay."
 */
fun projectDeleteText(page: ProjectPage): String {
    val nouns = listOf("task" to "tasks", "event" to "events", "note" to "notes", "contact" to "contacts")
    val parts = page.kept.zip(nouns).filter { it.first > 0 }.map { (n, w) -> "$n ${if (n == 1) w.first else w.second}" }
    val kept = when (parts.size) {
        0 -> "It has nothing in it."
        1 -> "Its ${parts[0]} ${if (page.kept.sum() == 1) "stays" else "stay"}."
        else -> "Its ${parts.dropLast(1).joinToString(", ")} and ${parts.last()} stay."
    }
    return kept
}

/**
 * The Events section (D9): events with an occurrence still going on today or
 * later, by that occurrence's date, time, title and ID; then those with
 * none ("Earlier"), newest first by their last occurrence; a series with
 * no date found either way is upcoming with no date, after the dated ones.
 * A changed occurrence counts for its series' dates; one that is a member
 * itself also has its own row.
 */
private fun eventLines(store: PimStore, events: List<Item>, today: Int, zone: ZoneId): List<MemberLine> {
    if (events.isEmpty()) return emptyList()
    // As the device's eventRow(): the first occurrence still going on today or later, else the latest
    // before, else none. Searched in growing windows, each only for the events not yet found, so a
    // page doesn't expand every event over ten years on each rebuild.
    class Found(val o: PimStore.Occurrence, val earlier: Boolean)
    val found = HashMap<RecordId, Found>()
    val left = events.mapTo(HashSet()) { it.id }
    fun credited(o: PimStore.Occurrence) = listOfNotNull(o.item.takeIf { it in left }, o.series.takeIf { it in left && it != o.item })
    for (days in AHEAD_WINDOWS) {
        if (left.isEmpty()) break
        val hits = HashMap<RecordId, PimStore.Occurrence>()
        // Sorted by date, then start: the first one ahead.
        for (o in deviceOccurrences(store, addDays(today, -1), addDays(today, days), zone, left)) {
            if (maxOf(o.endDate, o.date) < today) continue
            for (m in credited(o)) hits.putIfAbsent(m, o)
        }
        for ((m, o) in hits) found[m] = Found(o, false)
        left -= hits.keys
    }
    if (left.isNotEmpty()) {
        // From the earliest start among the events left and their changed occurrences.
        var from = today
        for (id in left) {
            store.item(id)?.startDate?.takeIf { it != 0 }?.let { from = minOf(from, it) }
            for (l in store.linksOf(id)) {
                if (l.type == LinkType.OccurrenceOf && !l.outgoing) store.item(l.other)?.startDate?.takeIf { it != 0 }?.let { from = minOf(from, it) }
            }
        }
        for (days in BACK_WINDOWS) {
            if (left.isEmpty()) break
            val first = if (days == 0) from else maxOf(from, addDays(today, -days))
            val hits = HashMap<RecordId, PimStore.Occurrence>()
            // The latest one before today (the list goes up, so the last seen wins).
            for (o in deviceOccurrences(store, first, today, zone, left)) {
                if (maxOf(o.endDate, o.date) >= today) continue
                for (m in credited(o)) {
                    val was = hits[m]
                    if (was == null || o.date > was.date || (o.date == was.date && (o.startTime ?: -1) >= (was.startTime ?: -1))) hits[m] = o
                }
            }
            for ((m, o) in hits) found[m] = Found(o, true)
            left -= hits.keys
            if (first == from) break
        }
    }
    class Row(val item: Item, val date: Int, val time: Int?, val earlier: Boolean)
    val rows = events.map { e ->
        val f = found[e.id]
        if (f == null) Row(e, 0, null, false) else Row(e, f.o.date, f.o.startTime, f.earlier)
    }
    val order = compareBy<Row> { it.earlier }
        .thenBy { !it.earlier && it.date == 0 }
        .thenBy { if (it.earlier) -it.date else it.date }
        // Untimed sorts as the device's kNoTime: after timed ones going up, before them going down.
        .thenBy { if (it.earlier) -(it.time ?: PimStore.NO_TIME) else (it.time ?: PimStore.NO_TIME) }
        .thenBy { it.item.title }
        .thenBy { it.item.id }
    return rows.sortedWith(order).map { r ->
        val detail = when {
            r.earlier -> "Earlier"
            r.date == 0 -> ""
            else -> shortDate(r.date) + (r.time?.let { " ${formatTime(it)}" } ?: "")
        }
        MemberLine(r.item.id, displayTitle(r.item), detail, store.privateItem(r.item), Role.EVENT)
    }
}

/**
 * A project as its dialog shows it (6.3, D18): the name, the description,
 * the dates (YYYY-MM-DD or empty), private, the tags and the links. No
 * status, priority or notebook.
 */
data class ProjectDraft(
    val title: String,
    val body: String,
    val start: String,
    val target: String,
    val isPrivate: Boolean,
    val tags: List<String>,
    val links: List<RecordId> = emptyList(),
)

fun projectDraftOf(p: Item, tags: List<String>, links: List<RecordId>): ProjectDraft = ProjectDraft(
    title = p.title, body = p.body, start = p.projectStart?.let { formatDate(it) }.orEmpty(),
    target = p.projectTarget?.let { formatDate(it) }.orEmpty(), isPrivate = p.isPrivate, tags = tags, links = links,
)

/** The project fields a [DraftProblem] names. */
object ProjectField {
    const val TITLE = "project-title"
    const val START = "project-start"
    const val TARGET = "project-target"
}

/** Why [d] can't be saved, or null: a name is needed, the dates must read, and the target can't be before the start. */
fun projectDraftProblem(d: ProjectDraft): DraftProblem? {
    if (d.title.isBlank()) return DraftProblem(ProjectField.TITLE, "A project needs a name")
    val start = if (d.start.isBlank()) 0 else parseDate(d.start) ?: return DraftProblem(ProjectField.START, "Type the start date as YYYY-MM-DD")
    val target = if (d.target.isBlank()) 0 else parseDate(d.target) ?: return DraftProblem(ProjectField.TARGET, "Type the target date as YYYY-MM-DD")
    if (start != 0 && target != 0 && target < start) return DraftProblem(ProjectField.TARGET, "The target date is before the start date")
    return null
}

/** The projects [member] is in (listed ones), in [PROJECT_ORDER]. */
fun projectsInOrder(store: PimStore, member: RecordId): List<RecordId> =
    store.projectsOf(member).mapNotNull { store.item(it) }.sortedWith(PROJECT_ORDER).map { it.id }
