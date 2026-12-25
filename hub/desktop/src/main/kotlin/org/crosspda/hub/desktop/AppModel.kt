package org.crosspda.hub.desktop

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException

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
data class NotebookRow(val id: RecordId, val name: String, val depth: Int)

/**
 * The window's state over one store. Store reads run on one worker thread,
 * in order, and hold [lock] (the server's store lock), so a sync session
 * never changes the store under a read and a click never waits for a merge.
 * Each read's results are published in one snapshot, so the list and the
 * selection change in the same frame. While [syncRunning] the editor is
 * read-only (design D12). Edits (task 9.2) must also run on [worker] as
 * `synchronized(lock) { sync.edit { ... } }`: HubSync.edit alone doesn't take
 * [lock], so a direct edit could change the store under a read.
 */
class AppModel(private val store: PimStore, private val lock: Any) : AutoCloseable {
    private val worker = Executors.newSingleThreadExecutor { r -> Thread(r, "hub-store-reads").apply { isDaemon = true } }

    /** What the user asked to see; touched only on [worker]. */
    private var wantSection = Section.Notes
    private var wantNotebook: RecordId? = null
    private var wantSelected: RecordId? = null

    var section by mutableStateOf(Section.Notes)
        private set
    /** The notebook filter for Notes and Tasks; null = every notebook. */
    var notebook by mutableStateOf<RecordId?>(null)
        private set
    var rows by mutableStateOf(emptyList<Row>())
        private set
    var notebooks by mutableStateOf(emptyList<NotebookRow>())
        private set
    var selected by mutableStateOf<Item?>(null)
        private set
    /** The selected item's notebook and tag names, for the preview. */
    var selectedNotebook by mutableStateOf("")
        private set
    var selectedTags by mutableStateOf(emptyList<String>())
        private set
    var syncRunning by mutableStateOf(false)
    /** Why the last read failed, or null; the lists keep their last good contents. */
    var readError by mutableStateOf<String?>(null)
        private set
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

    /** Waits until every read asked for so far is published (tests). */
    fun awaitIdle() {
        worker.submit {}.get()
    }

    override fun close() = worker.shutdown()

    private fun post(change: () -> Unit) {
        try {
            worker.execute {
                change()
                try {
                    publish()
                } catch (e: Exception) {
                    readError = "Can't read the store: ${e.message}"
                }
            }
        } catch (_: RejectedExecutionException) {
            // Closed: the window is going away.
        }
    }

    private class View(
        val section: Section, val notebook: RecordId?, val notebooks: List<NotebookRow>, val rows: List<Row>,
        val selected: Item?, val selectedNotebook: String, val selectedTags: List<String>,
    )

    private fun publish() {
        val v = synchronized(lock) { read() }
        wantSelected = v.selected?.id
        Snapshot.withMutableSnapshot {
            readError = null
            section = v.section
            notebook = v.notebook
            notebooks = v.notebooks
            rows = v.rows
            selected = v.selected
            selectedNotebook = v.selectedNotebook
            selectedTags = v.selectedTags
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
        return View(
            s, nb, notebookTree(), list, item,
            item?.let { store.notebook(store.notebookOf(it))?.name }.orEmpty(),
            item?.let { i -> store.tagsOf(i.id).mapNotNull { store.tag(it)?.name } }.orEmpty(),
        )
    }

    private fun notebookTree(): List<NotebookRow> {
        val out = ArrayList<NotebookRow>()
        fun walk(parent: RecordId, depth: Int) {
            for (id in store.childNotebooks(parent)) {
                if (out.any { it.id == id }) continue
                out += NotebookRow(id, store.notebook(id)?.name.orEmpty().ifEmpty { "(no name)" }, depth)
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

private fun sortFor(section: Section, items: List<Item>): List<Item> = when (section) {
    Section.Tasks -> items.sortedWith(compareBy<Item>({ it.done }, { it.dueDate ?: Int.MAX_VALUE }, { -it.priority }, { displayTitle(it).lowercase() }))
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

/** Minutes after midnight as HH:MM. */
fun formatTime(m: Int): String = "%02d:%02d".format(m / 60, m % 60)
