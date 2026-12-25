package org.crosspda.hub.sync

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.LinkType
import org.crosspda.hub.store.Notebook
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.TYPE_NOTEBOOK
import org.crosspda.hub.store.encodeNotebook

/** "Title (conflict, YYYY-MM-DD)": the conflict-note title of design D7. */
fun conflictTitle(title: String, localDate: Int): String {
    val d = localDate
    val date = "${(d / 10000).toString().padStart(4, '0')}-${(d / 100 % 100).toString().padStart(2, '0')}-${(d % 100).toString().padStart(2, '0')}"
    return "$title (conflict, $date)"
}

/**
 * Keeps text typed on this desktop that a sync changed underneath it, as a
 * design D7 conflict note: in the "Conflicts" notebook (made with its fixed
 * ID if missing), titled "<title> (conflict, <date>)", source kind "other",
 * private like [item] (or its series), attached to it. Unlike a merge's note
 * its ID is random: it holds text only this copy had. A retry after a
 * partial failure finds the note it already made (same title, body and
 * privacy in "Conflicts", attached to no other item) and only adds what is
 * missing, so it never makes two. Null if a write failed.
 */
fun PimStore.keepAsConflictNote(item: Item, body: String, localDate: Int): RecordId? {
    if (notebook(CONFLICTS_NOTEBOOK) == null) {
        writeRecord(TYPE_NOTEBOOK, CONFLICTS_NOTEBOOK, encodeNotebook(Notebook(CONFLICTS_NOTEBOOK, "Conflicts")).fields) ?: return null
    }
    val title = conflictTitle(item.title, localDate)
    val existing = itemsInNotebook(CONFLICTS_NOTEBOOK, Role.NOTE, onlyThis = true, hidden = PimStore.Hidden.Include)
        .firstOrNull { id ->
            val n = this.item(id)
            // Only a note this item made: same text and privacy, attached to no other item.
            n != null && n.title == title && n.body == body && privateItem(n) == privateItem(item) &&
                linksOf(id).none { it.type == LinkType.Attached && !it.outgoing && it.other != item.id }
        }
    val noteId = existing ?: Item(
        title = title, body = body, roles = Role.NOTE, notebook = CONFLICTS_NOTEBOOK, isPrivate = privateItem(item), sourceKind = 0,
    ).let { note -> if (createItem(note)) note.id else return null }
    return if (attach(item.id, noteId)) noteId else null
}
