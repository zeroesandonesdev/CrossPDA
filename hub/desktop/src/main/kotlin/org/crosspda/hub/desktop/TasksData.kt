package org.crosspda.hub.desktop

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays
import org.crosspda.hub.store.removeRole
import org.crosspda.hub.store.addRole
import org.crosspda.hub.store.dayNumber

// The Tasks table's rows (design D7): a port of the device's taskRows
// (lib/PimUi PimList.cpp), with the desktop's own orders and header sort on
// top. Built on the store's worker; hidden private tasks never appear (the
// store's listing skips them), and a task under a hidden parent is listed at
// the top level, as on the device.

/** The device's Show filter (PimList.h TaskShow). */
enum class TaskShow(val label: String) { Open("Open"), All("All"), Completed("Completed") }

/** The device's due-date range (PimList.h TaskRange): tasks with no due date always stay. */
enum class TaskRange(val label: String) { Any("Any date"), Last30Days("Last 30 days"), Next30Days("Next 30 days") }

/** Sort by (design D7); the first two are the device's TaskSort. */
enum class TaskOrder(val label: String) {
    PriorityDue("Priority, then due"), DuePriority("Due, then priority"), Title("Title"), Manual("Manual order"),
}

/** The columns a header click sorts by. */
enum class TaskColumn { Done, Priority, Title, Due, Category }

data class TaskHeaderSort(val column: TaskColumn, val ascending: Boolean = true)

/** The Tasks table's filters and sort, as one value. */
data class TaskView(
    val show: TaskShow = TaskShow.Open,
    val range: TaskRange = TaskRange.Any,
    val order: TaskOrder = TaskOrder.PriorityDue,
    /** A header sort, which replaces [order] until another Sort by is picked. */
    val header: TaskHeaderSort? = null,
    val category: CategoryFilter = CategoryFilter.All,
    /** Look up (redesign 16.12): only tasks whose title or note has this text, with the parents of those that do. */
    val query: String = "",
    /** The Project filter (pim-projects 6.8, D17). */
    val project: ProjectFilter = ProjectFilter.All,
)

/** The Tasks screen's Project filter, as the device's Show... Project row. */
sealed class ProjectFilter {
    data object All : ProjectFilter()
    /** Tasks in no project ([inProjectTasks] false for every project's members). */
    data object None : ProjectFilter()
    /** The tasks of project [id]. */
    data class One(val id: RecordId) : ProjectFilter()
}

/**
 * The Tasks table for [view] with its Project filter, as TasksListScreen:
 * a project lists its tasks; No project the tasks in no project; a project
 * gone (or hidden) reads as All.
 */
fun filteredTaskLines(store: PimStore, view: TaskView, today: Int): List<TaskLine> = when (val p = view.project) {
    ProjectFilter.All -> taskLines(store, view, today)
    ProjectFilter.None -> {
        val members = HashSet<RecordId>()
        for (project in store.itemsWithRole(Role.PROJECT)) members += store.membersOf(project)
        taskLines(store, view, today, members, excludeMembers = true)
    }
    is ProjectFilter.One -> taskLines(store, view, today, store.membersOf(p.id).toHashSet())
}

/** [filter] still names a listed project (or isn't one): else the screen goes back to All projects. */
fun projectFilterLive(store: PimStore, filter: ProjectFilter): Boolean =
    filter !is ProjectFilter.One || store.item(filter.id)?.let { it.has(Role.PROJECT) && it.trashedAt == null && !store.hiddenPrivate(it) } == true

/**
 * One table row. A repeating task gives a row for its latest missed date and
 * one for its next, as on the device; [key] tells them apart.
 */
data class TaskLine(
    val id: RecordId,
    val title: String,
    /** YYYYMMDD, 0 for none; a repeating task's occurrence. */
    val due: Int,
    val priority: Int,
    /** For a repeating task: its rule has ended. */
    val done: Boolean,
    val category: String,
    val locked: Boolean,
    /** 0 = top level; subtasks nest two levels, as on the device. */
    val depth: Int,
    val repeating: Boolean = false,
    /** A repeating task's latest missed date. */
    val missed: Boolean = false,
    /** The next date, behind a missed one: it can't be ticked yet. */
    val waitsMissed: Boolean = false,
) {
    val key: String get() = if (missed) "$id/missed" else id.toString()

    /** The device's taskTickable: a next date waiting on a missed one, or an ended rule, can't be ticked. */
    val tickable: Boolean get() = !repeating || (!waitsMissed && !done)
}

/** The task at the top of [id]'s parents, or [id] itself if its parents loop. */
fun topAncestor(store: PimStore, id: RecordId): RecordId {
    var top = id
    var steps = store.itemCount()
    var up = store.parentOf(top)
    while (!up.isZero) {
        if (up == id || steps-- == 0) return id
        top = up
        up = store.parentOf(up)
    }
    return top
}

/**
 * The table's rows for [view] (PimList.cpp taskRows): top-level tasks
 * sorted, each followed by its subtasks in their order, two levels deep. A
 * subtask whose parent isn't listed (done with Open, hidden as private) is
 * listed at the top level. The category is matched against each task's
 * topmost parent, so subtasks stay with their tree. Tasks are in no
 * notebook (tasks-without-notebooks D1): every task is listed.
 *
 * With [members] (pim-projects D17, PimList.cpp memberTaskRows), only the
 * tasks in the project ([inProjectTasks]) are listed, so a member's
 * subtasks stay under it; a member only the depth limit would hide is
 * listed at the top level. With [excludeMembers] too (No project), those
 * tasks are left out wherever they are.
 */
fun taskLines(
    store: PimStore, view: TaskView, today: Int, members: Set<RecordId>? = null, excludeMembers: Boolean = false,
): List<TaskLine> {
    val due = HashMap<RecordId, PimStore.TaskDue>()
    val listedIds = HashSet<RecordId>()
    val listed = ArrayList<Item>()
    fun dueOf(t: Item) = due.getOrPut(t.id) { store.taskDue(t.id, today) }
    fun open(t: Item): Boolean {
        if (!repeating(t)) return !t.done
        return dueOf(t).let { it.missed != 0 || it.next != 0 }
    }
    fun inRange(date: Int) = dueInRange(date, view.range, today)
    fun anyRowInRange(t: Item): Boolean {
        if (!repeating(t)) return inRange(t.dueDate ?: 0)
        val d = dueOf(t)
        if (d.missed == 0 && d.next == 0) return true // the rule has ended: no date
        return (d.missed != 0 && inRange(d.missed)) || (d.next != 0 && inRange(d.next))
    }
    fun shown(t: Item): Boolean {
        if (!t.has(Role.TASK)) return false
        if (view.show == TaskShow.Open && !open(t)) return false
        if (view.show == TaskShow.Completed && open(t)) return false
        return anyRowInRange(t)
    }
    fun inList(t: Item): Boolean = members == null || inProjectTasks(store, members, t.id) != excludeMembers
    // A subtask under its parent; No project leaves a member out even there.
    fun childShown(c: Item) = shown(c) && !(excludeMembers && members != null && c.id in members)
    store.forEachItem { if (inList(it) && shown(it)) listed += it.also { t -> listedIds += t.id } }

    // Look up: a task shows when it, or a subtask shown under it, has the text (hidden private ones never do).
    val query = view.query.trim()
    val hits = HashMap<RecordId, Boolean>()
    fun found(t: Item, depth: Int): Boolean = hits.getOrPut(t.id) {
        // Marked first, so a loop of parents ends.
        hits[t.id] = false
        val own = !store.hiddenPrivate(t) && (t.title.contains(query, ignoreCase = true) || t.body.contains(query, ignoreCase = true))
        own || (depth < MAX_TASK_DEPTH && store.subtasks(t.id).any { id -> store.item(id)?.let { shown(it) && found(it, depth + 1) } == true })
    }

    val placed = HashSet<RecordId>()
    val rows = ArrayList<TaskLine>()
    fun add(t: Item, depth: Int) {
        if (query.isNotEmpty() && !found(t, depth)) return
        if (!placed.add(t.id)) return
        val base = TaskLine(
            t.id, displayTitle(t), 0, t.priority, false, categoryName(store, t.id), store.privateItem(t), depth,
        )
        if (repeating(t)) {
            val d = dueOf(t)
            // The missed row stays with a shown next row: the next waits on it.
            if (d.missed != 0 && (inRange(d.missed) || (d.next != 0 && inRange(d.next)))) {
                rows += base.copy(due = d.missed, repeating = true, missed = true)
            }
            if (d.next != 0) {
                if (inRange(d.next)) rows += base.copy(due = d.next, repeating = true, waitsMissed = d.missed != 0)
            } else if (d.missed == 0) {
                rows += base.copy(repeating = true, done = true) // the rule has ended
            }
        } else {
            rows += base.copy(due = t.dueDate ?: 0, done = t.done)
        }
        if (depth >= MAX_TASK_DEPTH) return
        for (child in store.subtasks(t.id)) {
            val c = store.item(child) ?: continue
            // Subtasks show under their parent whatever their own notebook.
            if (childShown(c)) add(c, depth + 1)
        }
    }

    val picked = view.category
    val wanted = (picked as? CategoryFilter.Named)?.let { store.tagNamed(it.name) }
    fun inCategory(t: Item): Boolean {
        if (picked == CategoryFilter.All) return true
        val cat = categoryOf(store, topAncestor(store, t.id))
        return if (picked == CategoryFilter.None) cat.isZero else wanted != null && cat == wanted
    }

    class Group(val task: Item, val due: Int, val first: Int, val count: Int)
    val groups = ArrayList<Group>()
    fun addGroup(t: Item) {
        if (!inCategory(t)) return
        val first = rows.size
        add(t, 0)
        if (rows.size == first) return
        groups += Group(t, rows[first].due.takeIf { it != 0 } ?: NO_DUE, first, rows.size - first)
    }
    // Top level: listed tasks whose parent is not listed.
    for (t in listed.sortedBy { it.id }) {
        val parent = store.parentOf(t.id)
        if (parent.isZero || parent !in listedIds) addGroup(t)
    }
    // A loop of parents has no top: each loop member not yet placed goes at the top level.
    for (t in listed.sortedBy { it.id }) {
        if (t.id in placed) continue
        val seen = HashSet<RecordId>()
        var up = store.parentOf(t.id)
        while (!up.isZero && up != t.id && seen.add(up)) up = store.parentOf(up)
        if (up == t.id) addGroup(t)
    }
    // A project lists each member: one below the depth limit goes to the top level, from its
    // topmost unplaced listed parent, so the nesting doesn't depend on the store's order.
    if (members != null && !excludeMembers) {
        for (t in listed.sortedBy { it.id }) {
            if (t.id in placed || t.id !in members) continue
            var from = t
            for (steps in listed.indices) {
                val parent = store.item(store.parentOf(from.id))
                if (parent == null || parent.id == t.id || parent.id !in listedIds || parent.id in placed) break
                from = parent
            }
            addGroup(from)
        }
    }

    val byOrder: Comparator<Group> = when (view.order) {
        TaskOrder.PriorityDue -> compareBy<Group>({ it.task.priority }, { it.due })
        TaskOrder.DuePriority -> compareBy<Group>({ it.due }, { it.task.priority })
        TaskOrder.Title -> compareBy { displayTitle(it.task).lowercase() }
        // The record format has no order for top-level tasks: the order they were made.
        TaskOrder.Manual -> compareBy { it.task.created }
    }.thenBy { it.task.title }.thenBy { it.task.id }
    val comparator = view.header?.let { h ->
        val key: Comparator<Group> = when (h.column) {
            TaskColumn.Done -> compareBy { rows[it.first].done }
            TaskColumn.Priority -> compareBy { it.task.priority }
            TaskColumn.Title -> compareBy { displayTitle(it.task).lowercase() }
            TaskColumn.Due -> compareBy { it.due }
            // No category sorts after every name.
            TaskColumn.Category -> compareBy<Group> { rows[it.first].category.isEmpty() }.thenBy { rows[it.first].category.lowercase() }
        }
        (if (h.ascending) key else key.reversed()).then(byOrder)
    } ?: byOrder
    return groups.sortedWith(comparator).flatMap { g -> rows.subList(g.first, g.first + g.count) }
}

private const val NO_DUE = Int.MAX_VALUE
const val MAX_TASK_DEPTH = 2

/**
 * Whether [task] is in a project with [members] (pim-projects D17, as
 * PimList.cpp inProjectTasks): it, or a task up to [MAX_TASK_DEPTH] above
 * it, is a member. The depth limit also ends a loop of parents.
 */
fun inProjectTasks(store: PimStore, members: Set<RecordId>, task: RecordId): Boolean {
    var id = task
    for (level in 0..MAX_TASK_DEPTH) {
        if (id.isZero) return false
        if (id in members) return true
        id = store.parentOf(id)
    }
    return false
}
const val TASK_RANGE_DAYS = 30

/** PimList.cpp dueInRange: no due date (or no today) is always in. */
fun dueInRange(due: Int, range: TaskRange, today: Int): Boolean {
    if (due == 0 || today == 0) return true
    return when (range) {
        TaskRange.Last30Days -> due >= org.crosspda.hub.store.addDays(today, -TASK_RANGE_DAYS) && due <= today
        TaskRange.Next30Days -> due >= today && due <= org.crosspda.hub.store.addDays(today, TASK_RANGE_DAYS)
        TaskRange.Any -> true
    }
}

/** The rows left when [collapsed] parents hide their subtasks. */
fun visibleLines(lines: List<TaskLine>, collapsed: Set<RecordId>): List<TaskLine> {
    val out = ArrayList<TaskLine>(lines.size)
    var hideBelow = -1
    for (line in lines) {
        if (hideBelow >= 0 && line.depth > hideBelow) continue
        hideBelow = -1
        out += line
        if (line.id in collapsed) hideBelow = line.depth
    }
    return out
}

/** Rows that have subtasks under them (the next row is one level deeper). */
fun parentLines(lines: List<TaskLine>): Set<RecordId> =
    lines.zipWithNext().filter { (a, b) -> b.depth == a.depth + 1 }.mapTo(HashSet()) { it.first.id }

/**
 * Gives [item] the category [name] in place of any other, as the device's
 * setCategory (PimCategories.cpp): the item keeps only that tag; an empty
 * name removes them all. False if the new tag couldn't be written (nothing
 * changed) or an old one couldn't be removed.
 */
fun setCategory(store: PimStore, item: RecordId, name: String): Boolean {
    var keep = RecordId.ZERO
    if (name.isNotEmpty()) {
        if (!store.tagItem(item, name)) return false
        keep = store.tagNamed(name) ?: return false
    }
    var ok = true
    for (tag in store.tagsOf(item)) if (tag != keep && !store.untagItem(item, tag)) ok = false
    return ok
}

/** setCategory for a task and every subtask below it (design D40: subtasks follow their parent's category). */
fun setCategoryWithSubtasks(store: PimStore, task: RecordId, name: String): Boolean {
    val queue = arrayListOf(task)
    var ok = true
    var i = 0
    while (i < queue.size) {
        val at = queue[i++]
        if (!setCategory(store, at, name)) ok = false
        for (child in store.subtasks(at, PimStore.Hidden.Include)) if (child !in queue) queue += child
    }
    return ok
}

/** Ticking a repeating task's done box: whether it is the missed date or the next one. */
enum class TaskHandle { None, Done, Skip }

/**
 * A task as its edit window shows it (design D10). [due] is YYYY-MM-DD or
 * empty; [handle] is what OK does to a repeating task's date due (the
 * missed one, else the next): Done or Skip, as the device's buttons.
 */
data class TaskDraft(
    val title: String,
    val body: String,
    val due: String,
    val priority: Int,
    val done: Boolean,
    val handle: TaskHandle,
    val repeat: RepeatChoice,
    val weekdays: Int,
    val isPrivate: Boolean,
    val tags: List<String>,
    val links: List<RecordId> = emptyList(),
    /** A repeat was picked, even the same one: OK counts it again from today, as on the device. */
    val restart: Boolean = false,
    /**
     * A time (tasks-without-notebooks D3): while [timed] the task is also an
     * event, one item, on [timeDate] (YYYY-MM-DD) all day or from [timeStart]
     * to [timeEnd] (HH:MM); [timeSpan] keeps the days an event over several
     * days had.
     */
    val timed: Boolean = false,
    val timeDate: String = "",
    val timeAllDay: Boolean = false,
    val timeStart: String = "",
    val timeEnd: String = "",
    val timeSpan: Int = 0,
    /** It had a time when the window opened: Remove time then gives it a due date (see [removeTaskTime]). */
    val wasTimed: Boolean = false,
    /** Remove from parent: OK makes the subtask a top-level task. */
    val leaveParent: Boolean = false,
    /** Subtasks ticked or unticked in the window (id to done; only those changed): Save writes them after the task. */
    val subtaskDone: Map<RecordId, Boolean> = emptyMap(),
    /** Titles of subtasks added in the window: Save makes them last under the task, after it and its ticks. */
    val newSubtasks: List<String> = emptyList(),
    /** The projects it is in (pim-projects 6.4). */
    val projects: List<RecordId> = emptyList(),
    /** The names of new projects Save makes for it. */
    val newProjects: List<String> = emptyList(),
)

fun taskDraftOf(task: Item, tags: List<String>, links: List<RecordId>): TaskDraft {
    val timed = task.has(Role.EVENT)
    // A task with a time repeats from its time's date (the device's rememberRepeat).
    val start = if (timed) task.startDate else task.dueDate ?: 0
    return TaskDraft(
        title = task.title, body = task.body, due = task.dueDate?.let { formatDate(it) }.orEmpty(), priority = task.priority,
        done = task.done, handle = TaskHandle.None, repeat = repeatChoiceOf(task.repeatRule, start),
        weekdays = repeatWeekdays(task.repeatRule, start), isPrivate = task.isPrivate, tags = tags, links = links,
        timed = timed, timeDate = if (timed) formatDate(task.startDate) else "", timeAllDay = timed && task.allDay,
        timeStart = task.startTime?.takeIf { timed }?.let { formatTime(it) }.orEmpty(),
        timeEnd = task.endTime?.takeIf { timed }?.let { formatTime(it) }.orEmpty(),
        timeSpan = if (timed) maxOf(0, dayNumber(lastDay(task)) - dayNumber(task.startDate)) else 0,
        wasTimed = timed,
    )
}

/** The task field the time's problems name. */
const val TASK_TIME_FIELD = "time"

/** [d] given a time: on its due date (else [today]), from the first hour of the day for an hour, as a new event. */
fun withTaskTime(d: TaskDraft, today: Int): TaskDraft {
    val date = parseDate(d.due) ?: today
    return d.copy(
        timed = true, timeDate = formatDate(date), timeAllDay = false,
        timeStart = formatTime(DAY_START_MINUTES), timeEnd = formatTime(DAY_START_MINUTES + NEW_EVENT_MINUTES), timeSpan = 0,
    )
}

/** [d] with All day off: it keeps its times, or gets the first hour of the day for an hour. */
fun timedTask(d: TaskDraft): TaskDraft = d.copy(
    timeAllDay = false,
    timeStart = d.timeStart.ifBlank { formatTime(DAY_START_MINUTES) },
    timeEnd = d.timeEnd.ifBlank { formatTime(DAY_START_MINUTES + NEW_EVENT_MINUTES) },
)

/**
 * [task] given [d]'s time, or without one (tasks-without-notebooks D3): a
 * time adds the event role and its fields; none is [removeTaskTime]. True if
 * anything changed. [d] must have passed [taskDraftProblem].
 */
fun applyTaskTime(task: Item, d: TaskDraft): Boolean {
    val before = task.deepCopy()
    if (!d.timed) {
        if (task.has(Role.EVENT)) removeTaskTime(task)
        return task != before
    }
    addRole(task, Role.EVENT)
    task.startDate = parseDate(d.timeDate) ?: return false
    task.allDay = d.timeAllDay
    task.startTime = if (d.timeAllDay) null else parseTime(d.timeStart)
    task.endTime = if (d.timeAllDay) null else parseTime(d.timeEnd)
    task.endDate = if (d.timeSpan > 0) addDays(task.startDate, d.timeSpan) else null
    return task != before
}

/** The task field a [DraftProblem] names (a task has no title problem: untitled tasks are allowed). */
const val TASK_DUE_FIELD = "due"

/**
 * Remove time (PimEventEdit.cpp removeEventTime): the start's date becomes
 * the due date when the task repeats (the anchor shown so far) or has none
 * (its only date); excluded dates go (changed dates stay as one-off events);
 * then the event role and its fields.
 */
fun removeTaskTime(task: Item) {
    if (task.repeatRule.isNotEmpty() || task.dueDate == null) task.dueDate = task.startDate
    task.excludedDates = mutableListOf()
    removeRole(task, Role.EVENT)
}

/** Why [d] can't be saved, or null. A repeating task keeps a due date: it counts from it. */
fun taskDraftProblem(d: TaskDraft): DraftProblem? {
    if (d.due.isNotBlank() && parseDate(d.due) == null) return DraftProblem(TASK_DUE_FIELD, "Type the due date as YYYY-MM-DD")
    // A task with a time repeats from the time's date, so it needs no due date; Remove time gives it one.
    if (d.due.isBlank() && d.repeat != RepeatChoice.None && !d.timed && !d.wasTimed) {
        return DraftProblem(TASK_DUE_FIELD, "A repeating task needs a due date")
    }
    if (d.timed) {
        if (parseDate(d.timeDate) == null) return DraftProblem(TASK_TIME_FIELD, "Type the date as YYYY-MM-DD")
        if (!d.timeAllDay) {
            val start = parseTime(d.timeStart) ?: return DraftProblem(TASK_TIME_FIELD, "Type the start as HH:MM")
            val end = parseTime(d.timeEnd) ?: return DraftProblem(TASK_TIME_FIELD, "Type the end as HH:MM")
            if (d.timeSpan == 0 && end <= start) return DraftProblem(TASK_TIME_FIELD, "The end must be after the start")
        }
    }
    return null
}

/**
 * [d] with repeat [choice] (and [weekdays] for On days): a task with no due
 * date gets [today]'s, and On days moves it to the first ticked day, as the
 * device's setRepeat and setRepeatWeekdays, so the window shows what OK saves.
 */
fun withTaskRepeat(d: TaskDraft, choice: RepeatChoice, weekdays: Int, today: Int): TaskDraft {
    if (choice == RepeatChoice.None) return d.copy(repeat = choice, weekdays = 0, restart = true)
    // A task with a time repeats as its event (setEventRepeat): from the time's date, with no due date added;
    // On days moves the time to the first ticked day.
    if (d.timed) {
        val start = parseDate(d.timeDate) ?: today
        val moved = if (choice == RepeatChoice.Weekdays) firstWeekdayFrom(start, weekdays) else start
        return d.copy(repeat = choice, weekdays = if (choice == RepeatChoice.Weekdays) weekdays else 0, timeDate = formatDate(moved), restart = true)
    }
    val from = parseDate(d.due) ?: today
    val due = if (choice == RepeatChoice.Weekdays) firstWeekdayFrom(from, weekdays) else from
    return d.copy(repeat = choice, weekdays = if (choice == RepeatChoice.Weekdays) weekdays else 0, due = formatDate(due), restart = true)
}

/** Mark done on one row: a repeating task's row ticks its own [date] (null: a task without a repeat). */
data class TaskTick(val id: RecordId, val date: Int?)
