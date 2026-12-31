package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.parseMarkdown
import org.crosspda.hub.desktop.ui.components.BlockKind
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.LinkType
import org.crosspda.hub.store.NO_NOTEBOOK_ROLES
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays

// The Details and Link rules of the device's record views, ported from
// lib/PimUi (PimLinks.cpp, PimCategories.cpp, PimTaskEdit.cpp, PimList.cpp)
// and src/activities/pim (PimRecordSettings.cpp, PimRecordScreen.cpp).

/** The roles in the order an item is named by: task, event, contact, note (PimLinks.cpp kRoleOrder). */
val ROLE_ORDER = listOf(Role.TASK, Role.EVENT, Role.CONTACT, Role.NOTE)

/** The role an item is named by, from most to least specific; 0 for none (pim::ui::mainRole). */
fun mainRole(roles: Int): Int = ROLE_ORDER.firstOrNull { roles and it != 0 } ?: 0

fun roleLabel(role: Int): String = when (role) {
    Role.TASK -> "Task"
    Role.EVENT -> "Event"
    Role.CONTACT -> "Contact"
    else -> "Note"
}

/** The section that lists an item of [role]. */
fun sectionFor(role: Int): Section = Section.entries.firstOrNull { it.role == role && role != 0 } ?: Section.Notes

/** One linked item on a record: its title and the role it is named by. */
data class LinkedRow(val id: RecordId, val title: String, val role: Int)

/**
 * The items attached to [id] or that it is attached to (pim::ui::linkedItems):
 * trashed ones and [id] itself left out, two links between the same pair
 * shown once, grouped by main role and then by title. Private items are
 * left out while hidden (the store's link list keeps them: conflict checks
 * need every link).
 */
fun linkedItems(store: PimStore, id: RecordId): List<LinkedRow> {
    val out = ArrayList<LinkedRow>()
    for (link in store.linksOf(id)) {
        if (link.type != LinkType.Attached || link.other == id) continue
        val other = store.item(link.other) ?: continue
        if (other.trashedAt != null || store.hiddenPrivate(other)) continue
        if (out.any { it.id == link.other }) continue
        out += LinkedRow(other.id, displayTitle(other), mainRole(other.roles))
    }
    return out.sortedWith(compareBy<LinkedRow>({ ROLE_ORDER.indexOf(it.role).let { r -> if (r < 0) 4 else r } }, { it.title }, { it.id }))
}

/** The items [id] is attached to, either way. */
fun attachedTo(store: PimStore, id: RecordId): Set<RecordId> =
    store.linksOf(id).filter { it.type == LinkType.Attached }.map { it.other }.toSet()

/** What the link search leaves out as already there: [attachedTo], and a project's members (PimLinks.cpp attachedTo). */
private fun alreadyLinked(store: PimStore, id: RecordId): Set<RecordId> =
    store.linksOf(id).filter { it.type == LinkType.Attached || (it.type == LinkType.InProject && !it.outgoing) }.map { it.other }.toSet()

/**
 * Not trashed, not [id] itself, with a role, not a file, not a project or
 * file when [id] is a project ([toProject]), and not already linked
 * (PimLinks.cpp canLink).
 */
private fun canLink(item: Item, id: RecordId, toProject: Boolean, linked: Set<RecordId>): Boolean {
    val refused = if (toProject) NO_NOTEBOOK_ROLES else Role.FILE
    return item.trashedAt == null && item.id != id && item.roles != 0 && item.roles and refused == 0 && item.id !in linked
}

private fun isProject(store: PimStore, id: RecordId) = store.item(id)?.has(Role.PROJECT) == true

/**
 * What the link search lists with no search text (pim::ui::linkableItems):
 * items with [role] that can be linked to [id], most recently changed first,
 * at most [limit]. A done task is left out unless it is wanted for another role.
 */
fun linkableItems(store: PimStore, id: RecordId, role: Int, limit: Int = LINK_SEARCH_MAX): List<RecordId> {
    val linked = alreadyLinked(store, id)
    val toProject = isProject(store, id)
    val wanted = if (role != 0) role else 0xFF
    val found = ArrayList<Item>()
    store.forEachItem { item ->
        if (!canLink(item, id, toProject, linked)) return@forEachItem
        if (role != 0 && item.roles and role == 0) return@forEachItem
        if (item.has(Role.TASK) && item.done && item.roles and wanted and Role.TASK.inv() == 0) return@forEachItem
        found += item
    }
    return found.sortedWith(compareByDescending<Item> { it.changed }.thenBy { it.id }).take(limit).map { it.id }
}

/** The hits of [query] with [role] that can be linked to [id], in the store's search order (pim::ui::linkableMatches). */
fun linkableMatches(store: PimStore, id: RecordId, query: String, role: Int, limit: Int = LINK_SEARCH_MAX): List<RecordId> {
    val linked = alreadyLinked(store, id)
    val toProject = isProject(store, id)
    return store.search(query).asSequence().mapNotNull { store.item(it) }
        .filter { (role == 0 || it.roles and role != 0) && canLink(it, id, toProject, linked) }
        .take(limit).map { it.id }.toList()
}

/** As the device's link search keeps per tab or search (LinkSearchScreen kMaxItems). */
const val LINK_SEARCH_MAX = 200

/** Removes every attached link between [a] and [b], either way (pim::ui::unlinkItems). False if none was found or one stayed. */
fun unlinkItems(store: PimStore, a: RecordId, b: RecordId): Boolean {
    var found = false
    var ok = true
    for (link in store.linksOf(a)) {
        if (link.type != LinkType.Attached || link.other != b) continue
        found = true
        if (!store.removeLink(link.link)) ok = false
    }
    return found && ok
}

// --- Task repeat (PimTaskEdit.cpp) ---

/** No date before today shows as missed (pim::ui::restartRepeat). */
fun restartRepeat(task: Item, today: Int) {
    if (today != 0 && task.repeatRule.isNotEmpty()) task.lastHandled = addDays(today, -1)
}

/** A task's repeat choice (pim::ui::setRepeat); a task with no due date gets today's. */
fun setTaskRepeat(task: Item, choice: RepeatChoice, today: Int): Boolean {
    if (choice == RepeatChoice.Other || choice == RepeatChoice.Weekdays) return false
    if (choice == RepeatChoice.None) {
        task.repeatRule = ""
        task.lastHandled = null
        return true
    }
    if (task.dueDate == null && today == 0) return false
    val text = repeatRuleText(choice) ?: return false
    task.dueDate = task.dueDate ?: today
    task.repeatRule = text
    restartRepeat(task, today)
    return true
}

/** Weekly on the ticked [weekdays], due on the first of them from the due date or today (pim::ui::setRepeatWeekdays). */
fun setTaskRepeatWeekdays(task: Item, weekdays: Int, today: Int): Boolean {
    if (task.dueDate == null && today == 0) return false
    val due = firstWeekdayFrom(task.dueDate ?: today, weekdays)
    val text = weekdaysRuleText(weekdays, due) ?: return false
    task.dueDate = due
    task.repeatRule = text
    restartRepeat(task, today)
    return true
}

/**
 * True when no subtask of [child]'s parent other than [child] is open, under
 * a parent that is open and does not repeat (pim::ui::lastOpenSubtask: then
 * the parent is offered, never ticked).
 */
fun lastOpenSubtask(store: PimStore, child: RecordId): Boolean {
    val parentId = store.parentOf(child)
    val parent = store.item(parentId) ?: return false
    if (parent.done || parent.repeatRule.isNotEmpty()) return false
    return store.subtasks(parentId, PimStore.Hidden.Include).all { it == child || store.item(it)?.done != false }
}

/** The text Copy puts on the clipboard: the title, then the text (pim::ui::itemCopyText; Markdown kept here). */
fun itemCopyText(item: Item): String {
    val body = item.body.trimEnd('\n', ' ', '\r', '\t')
    val title = displayTitle(item)
    return if (body.isEmpty()) title else "$title\n\n$body"
}

/** The notebook named [name] (ASCII case ignored), breadth first so a top-level one wins; null if none (pim::ui::notebookNamed). */
fun notebookNamed(store: PimStore, name: String): RecordId? {
    val queue = ArrayList(store.childNotebooks(RecordId.ZERO))
    var i = 0
    while (i < queue.size) {
        val id = queue[i++]
        if (store.notebook(id)?.name?.let { org.crosspda.hub.store.sameNameIgnoringCase(it, name) } == true) return id
        for (child in store.childNotebooks(id)) if (child !in queue) queue += child
    }
    return null
}

/** Bytes typed for a new tag and a new notebook (PimRecordSettings.cpp kCategoryMax, kNotebookNameMax). */
const val TAG_NAME_MAX = 40
const val NOTEBOOK_NAME_MAX = 60
/** Bytes of a title typed on the device (PimNoteEdit.h kTitleEditMax); Paste cuts each line to it. */
const val TASK_TITLE_MAX = 120
/** Bytes of a title made from a new note's first line (PimNoteEdit.h kTypedTitleMax); a pasted note's title is cut to it. */
const val NOTE_TITLE_MAX = 60

/**
 * A new note's title and body from [text], a port of the device's
 * noteFromEditor (lib/PimUi/src/PimNoteEdit.cpp). The title is the first
 * line with text as it shows: its Markdown heading, list, checkbox and
 * emphasis markers left out, spaces and tabs trimmed. Code fence lines are
 * skipped. A title longer than [NOTE_TITLE_MAX] bytes is cut at the last
 * space at or before the byte just past the limit (else at whole
 * characters), as the device's titleCut. The body is the text after the
 * title's line, exactly as it is; when the title was cut, or came from code
 * (so the code block stays closed), the body is the whole text. Null when
 * no line has text.
 */
fun noteFromText(text: String): Pair<String, String>? {
    var inCode = false
    for (b in parseMarkdown(text)) {
        // The line as it shows: the runs' source, markers outside them.
        val shown = b.runs.joinToString("") { text.substring(it.start, it.end) }.trim(' ', '\t')
        val code = b.kind == BlockKind.Code
        inCode = inCode || code
        val fence = code && (shown.startsWith("```") || shown.startsWith("~~~"))
        if (shown.isEmpty() || fence) continue
        val bytes = shown.encodeToByteArray()
        val cut = titleCut(bytes)
        val lineBreak = text.indexOf('\n', b.lineEnd)
        val next = if (lineBreak < 0) text.length else lineBreak + 1
        val body = if (cut < bytes.size || inCode) text else text.substring(next)
        return bytes.decodeToString(0, cut) to body
    }
    return null
}

/** The bytes of a title of at most [NOTE_TITLE_MAX]: the last whole word, or whole characters of one long word (PimNoteEdit.cpp titleCut). */
private fun titleCut(b: ByteArray): Int {
    val space = ' '.code.toByte()
    if (b.size <= NOTE_TITLE_MAX) return b.size
    var cut = NOTE_TITLE_MAX
    while (cut > 0 && b[cut] != space) cut--
    if (cut == 0) {
        cut = NOTE_TITLE_MAX
        while (cut > 0 && (b[cut].toInt() and 0xC0) == 0x80) cut--
    }
    while (cut > 0 && b[cut - 1] == space) cut--
    return cut
}

/**
 * The device's day-start hour default (CalendarSettings::dayStartHour), in
 * minutes: where a new event's start time begins. The hub keeps no Calendar
 * settings (area 8 is the device's own and is not synced).
 */
const val DAY_START_MINUTES = 8 * 60

/**
 * A name as the device's keyboard gives it: at most [maxBytes] bytes of
 * UTF-8 (never half a character), then trimmed; null when nothing is left
 * (pim::ui::titleFromTyping).
 */
fun typedName(text: String, maxBytes: Int): String? = capBytes(text, maxBytes).trim().ifEmpty { null }

/** The longest start of [text] that is at most [maxBytes] bytes of UTF-8, never cutting a character. */
fun capBytes(text: String, maxBytes: Int): String {
    var bytes = 0
    var end = 0
    while (end < text.length) {
        val cp = text.codePointAt(end)
        val n = when {
            cp < 0x80 -> 1
            cp < 0x800 -> 2
            cp < 0x10000 -> 3
            else -> 4
        }
        if (bytes + n > maxBytes) break
        bytes += n
        end += Character.charCount(cp)
    }
    return text.substring(0, end)
}
