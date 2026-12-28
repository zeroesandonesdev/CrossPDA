package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.SortState
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import java.time.Instant
import java.time.ZoneId

// The Notes list (design D9): the notes of the notebook shown and of the
// notebooks below it, in the notebook's own order, with when each changed and
// its category, filtered by Look up.

/** One row of the Notes list. [changed]: ms since 1970 UTC; [notebook]: the notebook the note is in. */
data class NoteLine(
    val id: RecordId, val title: String, val detail: String, val changed: Long, val changedText: String,
    val category: String, val notebook: RecordId,
)

/**
 * The notes of [notebook] in its own order, then those of each notebook
 * below it in tree order (null: every notebook from the top, in tree order);
 * hidden private notes are left out.
 * A non-blank [query] keeps the notes holding every word in the title or
 * the body, as the device's search.
 */
fun noteLines(store: PimStore, notebook: RecordId?, query: String, zone: ZoneId): List<NoteLine> {
    val ids = ArrayList<RecordId>()
    val seen = HashSet<RecordId>()
    fun walk(nb: RecordId) {
        if (!seen.add(nb)) return
        ids += store.notesInNotebook(nb)
        for (child in store.childNotebooks(nb)) walk(child)
    }
    if (notebook != null) {
        walk(notebook)
    } else {
        // All notes in tree order, so the notebook order (Move up / down, dragging) holds here too.
        // With no default notebook set, notes in no known notebook are listed under zero first.
        if (store.notebook(store.defaultNotebook()) == null) ids += store.notesInNotebook(RecordId.ZERO)
        for (root in store.childNotebooks(RecordId.ZERO)) walk(root)
        val listed = ids.toHashSet()
        ids += store.itemsWithRole(Role.NOTE).filter { it !in listed }
    }
    val hits = query.takeIf { it.isNotBlank() }?.let { store.search(it).toHashSet() }
    return ids.filter { hits == null || it in hits }.mapNotNull { store.item(it) }.map { item ->
        NoteLine(
            item.id, displayTitle(item), item.body.lineSequence().firstOrNull { it.isNotBlank() }.orEmpty().take(80),
            item.changed, changedText(item.changed, zone), categoryName(store, item.id), store.notebookOf(item),
        )
    }
}

/** "26 Dec 08:40" in [zone]. */
fun changedText(ms: Long, zone: ZoneId): String {
    if (ms <= 0) return ""
    val t = Instant.ofEpochMilli(ms).atZone(zone)
    val date = t.year * 10000 + t.monthValue * 100 + t.dayOfMonth
    return String.format(java.util.Locale.ROOT, "%s %02d:%02d", shortDate(date), t.hour, t.minute)
}

/** The list's columns: Title, Changed, Category. */
const val NOTE_TITLE_COLUMN = 0
const val NOTE_CHANGED_COLUMN = 1

/** [lines] in the notebook's order (null [sort]) or by a column; an empty category sorts last either way. */
fun sortNotes(lines: List<NoteLine>, sort: SortState?): List<NoteLine> {
    if (sort == null) return lines
    val byTitle = compareBy<NoteLine>({ it.title.lowercase() }, { it.id })
    val order = when (sort.column) {
        NOTE_TITLE_COLUMN -> if (sort.ascending) byTitle else byTitle.reversed()
        NOTE_CHANGED_COLUMN -> if (sort.ascending) compareBy { it.changed } else compareByDescending { it.changed }
        else -> compareBy<NoteLine> { it.category.isEmpty() }.then(
            if (sort.ascending) compareBy { it.category.lowercase() } else compareByDescending { it.category.lowercase() },
        )
    }
    return lines.sortedWith(order.then(byTitle))
}
