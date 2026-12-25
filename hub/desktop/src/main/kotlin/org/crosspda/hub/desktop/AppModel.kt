package org.crosspda.hub.desktop

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.ItemError
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.RepeatRule
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays
import org.crosspda.hub.store.setDone
import org.crosspda.hub.sync.HubSync
import org.crosspda.hub.sync.keepAsConflictNote
import java.time.LocalDate
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.TimeUnit

enum class Section(val label: String, val role: Int) {
    Notes("Notes", Role.NOTE),
    Tasks("Tasks", Role.TASK),
    Calendar("Calendar", Role.EVENT),
    Contacts("Contacts", Role.CONTACT),
    Sync("Sync", 0),
}

/** One list line: the item and the text shown for it. */
data class Row(val id: RecordId, val title: String, val detail: String)

/** One notebook in the sidebar tree, [depth] levels below the top. */
data class NotebookRow(val id: RecordId, val name: String, val depth: Int, val parent: RecordId)

/** A subtask line in the task editor. */
data class SubtaskRow(val id: RecordId, val title: String, val done: Boolean)

/** A tag on the selected item. */
data class TagRow(val id: RecordId, val name: String)

/** Today as YYYYMMDD in the computer's time zone. */
fun localToday(): Int = LocalDate.now().let { it.year * 10000 + it.monthValue * 100 + it.dayOfMonth }

/**
 * The window's state over one store. Store reads and edits run on one worker
 * thread, in order, and hold [lock] (the server's store lock), so a sync
 * session never changes the store under a read and a click never waits for a
 * merge. Edits go through [sync] (HubSync.edit, inside the lock: the same
 * lock order as sessions), which queues them while a session runs (design
 * D12); without [sync] (tests) they write the store directly. Each read's
 * results are published in one snapshot, so the list and the selection change
 * in the same frame. While [syncRunning] the editor is read-only.
 */
class AppModel(
    private val store: PimStore,
    private val lock: Any,
    private val sync: HubSync? = null,
    /** Today as YYYYMMDD; the screens use it for due dates (fixed in tests). */
    val today: () -> Int = ::localToday,
    private val nowMs: () -> Long = System::currentTimeMillis,
) : AutoCloseable {
    private val worker = Executors.newSingleThreadExecutor { r -> Thread(r, "hub-store").apply { isDaemon = true } }

    /** What the user asked to see; set on [worker], or by an edit a session queued. */
    private var wantSection = Section.Notes
    @Volatile private var wantNotebook: RecordId? = null
    @Volatile private var wantSelected: RecordId? = null

    var section by mutableStateOf(Section.Notes)
        private set
    /** The notebook filter for Notes and Tasks; null = every notebook. */
    var notebook by mutableStateOf<RecordId?>(null)
        private set
    var rows by mutableStateOf(emptyList<Row>())
        private set
    var notebooks by mutableStateOf(emptyList<NotebookRow>())
        private set
    /** The default notebook, which can't be deleted. */
    var defaultNotebook by mutableStateOf(RecordId.ZERO)
        private set
    var selected by mutableStateOf<Item?>(null)
        private set
    /** The selected item's notebook (its ID and name) and tags. */
    var selectedNotebookId by mutableStateOf(RecordId.ZERO)
        private set
    var selectedNotebook by mutableStateOf("")
        private set
    var selectedTags by mutableStateOf(emptyList<TagRow>())
        private set
    var subtasks by mutableStateOf(emptyList<SubtaskRow>())
        private set
    /** The selected subtask's parent task, or null. */
    var parentTask by mutableStateOf<Row?>(null)
        private set
    /** The selected repeating task's next due date (YYYYMMDD), or 0. */
    var nextDue by mutableStateOf(0)
        private set
    /** Every tag name, for suggestions. */
    var tagNames by mutableStateOf(emptyList<String>())
        private set
    var syncRunning by mutableStateOf(false)
    /** Why the last read failed, or null; the lists keep their last good contents. */
    var readError by mutableStateOf<String?>(null)
        private set
    /** Why the last edit wasn't saved, or null. */
    var editError by mutableStateOf<String?>(null)
        private set
    /** Something an edit did that the user should know (a conflict note, a recreated note), or null. */
    var editNotice by mutableStateOf<String?>(null)
        private set
    /** The selected repeating task's missed date (YYYYMMDD), or 0. */
    var missedDue by mutableStateOf(0)
        private set
    /** The selected task repeats (its rule reads and it has a start), as the device's repeat index. */
    var selectedRepeats by mutableStateOf(false)
        private set
    /** The selected item is private (its own flag or its series'). */
    var selectedPrivate by mutableStateOf(false)
        private set

    fun dismissNotice() {
        editNotice = null
    }
    val editable: Boolean get() = !syncRunning

    init {
        reload()
    }

    fun show(s: Section, notebook: RecordId? = null) = post {
        if (s != wantSection) wantSelected = null
        wantSection = s
        wantNotebook = notebook
    }

    fun select(id: RecordId?) = post { wantSelected = id }

    /** Reads the lists again, e.g. after a sync changed the store. Safe from any thread. */
    fun reload() = post {}

    /** Waits until every read and edit asked for so far is done and published (tests). */
    fun awaitIdle() {
        worker.submit {}.get()
    }

    /** Lets queued edits finish (a draft saved as the window closes), then stops the worker. */
    override fun close() {
        closing = true
        worker.shutdown()
        if (!worker.awaitTermination(5, TimeUnit.SECONDS)) {
            System.err.println("CrossPDA Hub: store work still running at close; text typed just before closing may not be saved")
        }
    }

    @Volatile private var closing = false

    /** Shows an edit HubSync ran from its queue that threw (HubSync.onEditError). */
    fun queuedEditFailed(e: Throwable) {
        logError("Queued edit failed", e)
        Snapshot.withMutableSnapshot { editError = "Edit not saved: ${e.message ?: e}" }
    }

    // --- Edits (task 9.2) ---

    /** A new note or task in the notebook shown (else the default one), selected for editing. */
    fun createItem(role: Int) = edit("New item") { st ->
        val item = Item(roles = role, notebook = wantNotebook ?: RecordId.ZERO)
        st.createItem(item).also { if (it) wantSelected = item.id }
    }

    /** Saves the title and body if they changed. */
    /**
     * Saves the fields the user typed in ([TextEdit.title] / [TextEdit.body],
     * null when not typed in). A typed title is the newer edit and is written
     * (titles are newest-wins, as in a merge). A typed body is written when
     * the store's body is one the editor's text grew from
     * ([TextEdit.bodyBases]); otherwise a sync changed it meanwhile, the
     * synced text stays and the typed text goes into a conflict note (design
     * D7, body only). Typing into an item a sync deleted or trashed becomes a
     * new note, private and in the notebook as the item was; [moved] hears of
     * it at once, so later saves go there. [done] gets the result after the
     * window has been given the store's new state.
     */
    fun saveText(e: TextEdit, moved: (RecordId) -> Unit = {}, done: (TextSave) -> Unit) = post {
        val run = { st: PimStore ->
            var result: TextSave = TextSave.Failed("not run")
            try {
                result = try {
                    writeText(st, e)
                } catch (x: Exception) {
                    logError("Text not saved", x)
                    TextSave.Failed(x.message ?: x.toString())
                }
                afterSave(result, moved)
            } finally {
                // Always, so the editor's "on its way" lists can't stick.
                val r = result
                try {
                    worker.execute { done(r) }
                } catch (_: RejectedExecutionException) {
                    done(r)
                }
            }
        }
        synchronized(lock) {
            if (sync != null) sync.edit { run(it) } else run(store)
        }
    }

    private fun afterSave(result: TextSave, moved: (RecordId) -> Unit) {
        if (result is TextSave.Recreated) moved(result.note)
        Snapshot.withMutableSnapshot {
            when (result) {
                is TextSave.Failed -> editError = "Text not saved: ${result.why}"
                is TextSave.Saved -> {
                    editError = null
                    if (result.conflict) editNotice = "This text was also changed on another copy: the synced text is kept, and yours is in a conflict note."
                }
                is TextSave.Recreated -> {
                    editError = null
                    editNotice = "This item was deleted on another copy: your text is saved as a new note."
                    wantSelected = result.note
                }
            }
        }
        if (closing && result is TextSave.Failed) System.err.println("CrossPDA Hub: text typed before closing not saved: ${result.why}")
        // The result goes after this publish, so the editor never takes the old item for newer than its result.
        reload()
    }

    /** Deleted items' recreated notes, so saves already queued for the old ID go to the one new note. */
    private val recreated = java.util.concurrent.ConcurrentHashMap<RecordId, RecordId>()

    private fun resolve(id: RecordId): RecordId {
        var at = id
        repeat(8) { at = recreated[at] ?: return at }
        return at
    }

    /** The draft's earlier conflict note with the fuller text, or null if it is gone (then a new one is made). */
    private fun updateConflictNote(st: PimStore, id: RecordId, body: String): RecordId? {
        val note = st.item(id)?.takeIf { it.trashedAt == null } ?: return null
        if (note.body == body) return id
        note.body = body
        return if (st.saveItem(note)) id else null
    }

    private fun writeText(st: PimStore, e: TextEdit): TextSave {
        val id = resolve(e.id)
        val item = st.item(id)
        if (item == null || item.trashedAt != null) {
            // Private as the item was (its own flag or its series'), in its notebook.
            val note = Item(
                title = e.screenTitle, body = e.screenBody, roles = Role.NOTE,
                isPrivate = if (item != null) st.privateItem(item) else e.isPrivate,
                notebook = if (item != null) st.notebookOf(item) else e.notebook,
            )
            if (!st.createItem(note)) return TextSave.Failed("${st.lastError}")
            recreated[id] = note.id
            return TextSave.Recreated(note.id)
        }
        var changed = false
        if (e.title != null && e.title != item.title) {
            item.title = e.title
            changed = true
        }
        var conflictNote: RecordId? = null
        if (e.body != null && e.body != item.body) {
            if (item.body in e.bodyBases) {
                item.body = e.body
                changed = true
            } else {
                // The note first, so the typed text is kept even if the save below fails; a retry finds it.
                // Typing on after a conflict updates this draft's note rather than making one per pause.
                conflictNote = e.conflictNote?.let { updateConflictNote(st, it, e.body) }
                    ?: st.keepAsConflictNote(st.item(id)!!, e.body, today()) ?: return TextSave.Failed("conflict note not written")
            }
        }
        if (changed && !st.saveItem(item)) return TextSave.Failed("${st.lastError}")
        val now = st.item(id)!!
        return TextSave.Saved(now.title, now.body, conflictNote != null, conflictNote)
    }

    /**
     * Sets a task done or not ([done]: the state the click asked for, so a
     * click queued behind a session can't undo a tick from the device). A
     * repeating task is never done itself: its occurrence on [date] (the date
     * the button showed; null: whichever is due) is completed, as
     * PimScreen::tickTask, and nothing happens if that date was handled meanwhile.
     */
    fun toggleDone(id: RecordId, done: Boolean, date: Int? = null) = edit("Done") { st ->
        val item = st.item(id) ?: return@edit false
        if (repeating(item)) {
            val due = st.taskDue(id, today())
            val target = if (due.missed != 0) due.missed else due.next
            if (target == 0 || (date != null && target != date)) return@edit true
            return@edit st.handleTaskOccurrence(id, today(), true)
        }
        if (item.done == done) return@edit true
        setDone(item, done, nowMs())
        st.saveItem(item)
    }

    /** Passes over the missed date without doing it (PimRecordSettings.cpp "Skip missed"). */
    fun skipMissed(id: RecordId) = edit("Skip") { st -> st.taskDue(id, today()).missed != 0 && st.handleTaskOccurrence(id, today(), false) }

    /** Sets the due date (YYYYMMDD) or clears it (null); a repeating task keeps one and counts again from today. */
    fun setDueDate(id: RecordId, date: Int?) = editItem(id, "Due date") { item ->
        if (date == null && item.repeatRule.isNotEmpty()) return@editItem false
        item.dueDate = date
        // As the device's restartRepeat: no date before today shows as missed.
        if (date != null && item.repeatRule.isNotEmpty()) item.lastHandled = addDays(today(), -1)
        true
    }

    fun setPriority(id: RecordId, priority: Int) = editItem(id, "Priority") { item ->
        if (item.priority == priority) return@editItem false
        item.priority = priority
        true
    }

    fun setNotebook(id: RecordId, notebook: RecordId) = editItem(id, "Notebook") { item ->
        if (item.notebook == notebook) return@editItem false
        // The note keeps its position, as the device's Move does.
        item.notebook = notebook
        true
    }

    fun addTag(id: RecordId, name: String) {
        val clean = name.trim()
        if (clean.isNotEmpty()) edit("Tag") { it.tagItem(id, clean) }
    }

    fun removeTag(id: RecordId, tag: RecordId) = edit("Tag") { it.untagItem(id, tag) }

    /** A new task with [title] as the last subtask of [parent], in its notebook. */
    fun addSubtask(parent: RecordId, title: String) {
        val clean = title.trim()
        if (clean.isEmpty()) return
        edit("Subtask") { st ->
            val p = st.item(parent) ?: return@edit false
            val child = Item(title = clean, roles = Role.TASK, notebook = st.notebookOf(p))
            st.createItem(child) && st.addSubtask(parent, child.id)
        }
    }

    fun removeFromParent(child: RecordId) = edit("Subtask") { it.removeFromParent(child) }

    /** Moves a note one place up or down among the notes shown (hidden private ones keep their places), as noteMoveTarget. */
    fun moveNote(id: RecordId, up: Boolean) = edit("Move") { st ->
        val item = st.item(id) ?: return@edit false
        val order = st.notesInNotebook(st.notebookOf(item))
        val at = order.indexOf(id)
        when {
            at < 0 -> false
            up -> at > 0 && st.moveNoteBefore(id, order[at - 1])
            at == order.size - 1 -> false
            else -> st.moveNoteBefore(id, order.getOrNull(at + 2) ?: RecordId.ZERO)
        }
    }

    fun createNotebook(name: String, parent: RecordId) {
        val clean = name.trim()
        if (clean.isNotEmpty()) edit("New notebook") { it.createNotebook(clean, parent) != null }
    }

    fun renameNotebook(id: RecordId, name: String) {
        val clean = name.trim()
        if (clean.isNotEmpty()) edit("Rename") { it.renameNotebook(id, clean) }
    }

    /** Only an empty notebook that isn't the default can go (as on the device). */
    fun deleteNotebook(id: RecordId) = edit("Delete notebook") { st ->
        st.deleteNotebook(id).also { if (it && wantNotebook == id) wantNotebook = null }
    }

    /** Moves a notebook one place up among its siblings. */
    fun moveNotebookUp(id: RecordId) = edit("Move") { st ->
        val parent = st.notebook(id)?.parent?.takeIf { st.notebook(it) != null } ?: RecordId.ZERO
        val siblings = st.childNotebooks(parent)
        val at = siblings.indexOf(id)
        at > 0 && st.moveNotebook(id, parent, siblings[at - 1])
    }

    private fun editItem(id: RecordId, what: String, change: (Item) -> Boolean) = edit(what) { st ->
        val item = st.item(id) ?: return@edit false
        // Nothing to write is not a failure.
        if (!change(item)) return@edit true
        st.saveItem(item)
    }

    /**
     * Runs [change] on the worker, inside the store lock and through HubSync
     * (queued while a session runs), then publishes. A false result shows
     * "[what] not saved".
     */
    private fun edit(what: String, change: (PimStore) -> Boolean) = post {
        val run = { st: PimStore ->
            var why = ""
            val ok = try {
                change(st)
            } catch (e: Exception) {
                logError("$what not saved", e)
                why = ": ${e.message ?: e}"
                false
            }
            if (!ok && why.isEmpty()) why = st.lastError.takeIf { it != ItemError.None }?.let { " ($it)" }.orEmpty()
            if (!ok && closing) System.err.println("CrossPDA Hub: $what not saved while closing$why")
            Snapshot.withMutableSnapshot { editError = if (ok) null else "$what not saved$why" }
        }
        synchronized(lock) {
            if (sync != null) sync.edit { run(it) } else run(store)
        }
    }

    private fun post(change: () -> Unit) {
        try {
            worker.execute {
                change()
                try {
                    publish()
                } catch (e: Exception) {
                    Snapshot.withMutableSnapshot { readError = "Can't read the store: ${e.message}" }
                }
            }
        } catch (_: RejectedExecutionException) {
            // Closed: the window is going away.
        }
    }

    private class View(
        val section: Section, val notebook: RecordId?, val notebooks: List<NotebookRow>, val defaultNotebook: RecordId,
        val rows: List<Row>, val selected: Item?, val selectedNotebookId: RecordId, val selectedNotebook: String,
        val selectedTags: List<TagRow>, val subtasks: List<SubtaskRow>, val parentTask: Row?, val nextDue: Int,
        val tagNames: List<String>, val missedDue: Int, val repeats: Boolean, val private: Boolean,
    )

    private fun publish() {
        val v = synchronized(lock) { read() }
        wantSelected = v.selected?.id
        Snapshot.withMutableSnapshot {
            readError = null
            section = v.section
            notebook = v.notebook
            notebooks = v.notebooks
            defaultNotebook = v.defaultNotebook
            rows = v.rows
            selected = v.selected
            selectedNotebookId = v.selectedNotebookId
            selectedNotebook = v.selectedNotebook
            selectedTags = v.selectedTags
            subtasks = v.subtasks
            parentTask = v.parentTask
            nextDue = v.nextDue
            missedDue = v.missedDue
            selectedRepeats = v.repeats
            selectedPrivate = v.private
            tagNames = v.tagNames
        }
    }

    private fun read(): View {
        val s = wantSection
        val nb = wantNotebook?.takeIf { store.notebook(it) != null && (s == Section.Notes || s == Section.Tasks) }
        val list = if (s.role == 0) emptyList() else {
            val ids = when {
                nb != null && s == Section.Notes -> store.notesInNotebook(nb)
                nb != null -> store.itemsInNotebook(nb, s.role)
                else -> store.itemsWithRole(s.role)
            }
            sortFor(s, ids.mapNotNull { store.item(it) }).map { Row(it.id, displayTitle(it), detail(s, it)) }
        }
        val item = wantSelected?.takeIf { id -> list.any { it.id == id } }?.let { store.item(it) }
        val nbId = item?.let { store.notebookOf(it) } ?: RecordId.ZERO
        val parent = item?.let { store.parentOf(it.id) }?.takeIf { !it.isZero }?.let { store.item(it) }
        val due = item?.let { store.taskDue(it.id, today()) } ?: PimStore.TaskDue()
        return View(
            s, nb, notebookTree(), store.defaultNotebook(), list, item, nbId,
            store.notebook(nbId)?.name.orEmpty(),
            item?.let { i -> store.tagsOf(i.id).mapNotNull { t -> store.tag(t)?.let { TagRow(t, it.name) } } }.orEmpty(),
            item?.takeIf { it.has(Role.TASK) }?.let { i ->
                store.subtasks(i.id).mapNotNull { store.item(it) }.map { SubtaskRow(it.id, displayTitle(it), it.done) }
            }.orEmpty(),
            parent?.let { Row(it.id, displayTitle(it), "") },
            due.next,
            store.allTags().mapNotNull { store.tag(it)?.name }.distinct().sortedBy { it.lowercase() },
            due.missed,
            item != null && repeating(item),
            item != null && store.privateItem(item),
        )
    }

    private fun notebookTree(): List<NotebookRow> {
        val out = ArrayList<NotebookRow>()
        fun walk(parent: RecordId, depth: Int) {
            for (id in store.childNotebooks(parent)) {
                if (out.any { it.id == id }) continue
                out += NotebookRow(id, store.notebook(id)?.name.orEmpty().ifEmpty { "(no name)" }, depth, parent)
                walk(id, depth + 1)
            }
        }
        walk(RecordId.ZERO, 0)
        return out
    }
}

fun displayTitle(item: Item): String = item.title.ifBlank {
    listOf(item.firstName, item.lastName).filter { it.isNotBlank() }.joinToString(" ").ifBlank { "(untitled)" }
}

// Priority 1 is the highest, as on the device (PimList.cpp).
private fun sortFor(section: Section, items: List<Item>): List<Item> = when (section) {
    Section.Tasks -> items.sortedWith(compareBy<Item>({ it.done }, { it.dueDate ?: Int.MAX_VALUE }, { it.priority }, { displayTitle(it).lowercase() }))
    Section.Calendar -> items.sortedWith(compareBy<Item>({ it.startDate }, { it.startTime ?: -1 }, { displayTitle(it).lowercase() }))
    Section.Contacts -> items.sortedWith(compareBy<Item>({ it.lastName.ifBlank { displayTitle(it) }.lowercase() }, { it.firstName.lowercase() }))
    else -> items
}

private fun detail(section: Section, item: Item): String = when (section) {
    Section.Tasks -> listOfNotNull(item.dueDate?.let { "due ${formatDate(it)}" }, if (item.done) "done" else null).joinToString(", ")
    Section.Calendar -> listOfNotNull(formatDate(item.startDate), item.startTime?.let { formatTime(it) }, item.location.ifBlank { null }).joinToString("  ")
    Section.Contacts -> item.phones.firstOrNull()?.text ?: item.emails.firstOrNull()?.text ?: item.company
    else -> item.body.lineSequence().firstOrNull { it.isNotBlank() }.orEmpty().take(80)
}

/** YYYYMMDD as YYYY-MM-DD. */
fun formatDate(d: Int): String = if (d <= 0) "" else "%04d-%02d-%02d".format(d / 10000, d / 100 % 100, d % 100)

/** YYYY-MM-DD (or YYYY-M-D) as YYYYMMDD, or null if it isn't a real date. */
fun parseDate(text: String): Int? {
    val parts = text.trim().split('-')
    if (parts.size != 3 || parts[0].length != 4) return null
    val (y, m, d) = parts.map { it.toIntOrNull() ?: return null }
    val date = y * 10000 + m * 100 + d
    return date.takeIf { org.crosspda.hub.store.isValidDate(it) }
}

/** Minutes after midnight as HH:MM. */
fun formatTime(m: Int): String = "%02d:%02d".format(m / 60, m % 60)

/**
 * One text save: the item, the typed fields (null when not typed in), the
 * bodies the typed one grew from (the last one the store confirmed and any
 * still on their way), and the whole text shown with the item's privacy and
 * notebook, for a note made again if a sync deleted the item.
 */
data class TextEdit(
    val id: RecordId, val title: String?, val body: String?, val bodyBases: List<String>,
    val screenTitle: String, val screenBody: String, val isPrivate: Boolean, val notebook: RecordId,
    /** This draft's conflict note from an earlier save, to update rather than add another. */
    val conflictNote: RecordId? = null,
)

/** What a text save did. */
sealed interface TextSave {
    /** Written (or nothing needed writing); the store's title and body now. [conflict]: some typed text went into a conflict note. */
    data class Saved(val title: String, val body: String, val conflict: Boolean, val conflictNote: RecordId? = null) : TextSave
    data class Failed(val why: String) : TextSave
    /** The item was deleted or trashed by a sync; the text is in the new note [note]. */
    data class Recreated(val note: RecordId) : TextSave
}

/** A task the device counts as repeating: a rule it reads and a start (an event's, else the due date). */
private fun repeating(item: Item): Boolean =
    item.has(Role.TASK) && RepeatRule.parse(item.repeatRule) != null && (item.dueDate != null || (item.has(Role.EVENT) && item.startDate != 0))

private fun logError(what: String, e: Throwable) {
    System.err.println("CrossPDA Hub: $what")
    e.printStackTrace()
}
