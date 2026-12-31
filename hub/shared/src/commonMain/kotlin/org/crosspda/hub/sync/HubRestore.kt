package org.crosspda.hub.sync

import org.crosspda.hub.store.BodyStamp
import org.crosspda.hub.store.Entry
import org.crosspda.hub.store.FieldStamps
import org.crosspda.hub.store.ItemTag
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.Notebook
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.RestoreMode
import org.crosspda.hub.store.RestoreStatus
import org.crosspda.hub.store.TYPE_ITEM
import org.crosspda.hub.store.TYPE_LINK
import org.crosspda.hub.store.TYPE_NOTEBOOK
import org.crosspda.hub.store.decodeItem
import org.crosspda.hub.store.encodeNotebook
import org.crosspda.hub.store.restoreBackup
import org.crosspda.hub.store.tidyTasksWithBackup

/** What a restore on the hub did: the status, the safety backup's name, and conflict notes made or lost. */
data class HubRestoreResult(
    val status: RestoreStatus,
    val safetyBackup: String?,
    val conflictNotes: Int = 0,
    val conflictNotesFailed: Int = 0,
    /** Why it was refused, when known (e.g. the file couldn't be read). */
    val reason: String? = null,
    /**
     * The task tidy after a Done restore (tasks-without-notebooks D4): the
     * steps that failed, or null when the update backup failed, so nothing
     * was tidied. Both are tried again at the next start.
     */
    val tidyFailed: Int? = 0,
)

/**
 * Restores a backup on the hub (design D15). "Restore from backup" overwrites
 * note text another copy typed since the backup and that was not edited here;
 * when that text has already synced here, no later merge will see it, so it is
 * kept as a design D7 conflict note (the hub is where merging happens, D5).
 * The notes are written after the safety backup and before any restored record,
 * with the merge's fixed IDs, and listed in `restore.unfinished` as records to
 * keep: a restore cut short and run again finds the same notes and never loses
 * the text. Text that has not reached the hub yet conflicts at the next sync
 * instead, because the restored body is based on the backup's body. Text this
 * copy edited since is replaced with no note. Run it through HubSync.edit.
 */
fun PimStore.restoreOnHub(backup: ByteArray, mode: RestoreMode, label: String, localDate: Int, localSeconds: Int): HubRestoreResult =
    restoreOnHub(backup, mode, label, localDate, localSeconds) {}

internal fun PimStore.restoreOnHub(
    backup: ByteArray, mode: RestoreMode, label: String, localDate: Int, localSeconds: Int, afterNotes: () -> Unit,
): HubRestoreResult {
    val records = Log.readSnapshot(backup)
    val texts = if (mode == RestoreMode.FromBackup && records != null) otherCopiesTextSince(records) else emptyList()
    val keep = HashSet<RecordId>()
    if (texts.isNotEmpty()) keep += CONFLICTS_NOTEBOOK
    for (t in texts) {
        keep += t.noteId
        keep += conflictLinkId(t.noteId)
    }
    var made = 0
    var failed = 0
    val (status, safety) = restoreBackup(backup, mode, label, localDate, localSeconds, keep) {
        for (t in texts) {
            when (writeConflictNote(t, localDate)) {
                true -> made++
                false -> failed++
                null -> {} // there already: a retry
            }
        }
        afterNotes()
        failed == 0 // text that couldn't be kept stops the restore: nothing is overwritten
    }
    // Restored records may hold mixed items or tasks with a notebook: tidied as at open (tasks-without-notebooks D4).
    val tidyFailed = if (status == RestoreStatus.Done) tidyTasksWithBackup(localDate, localSeconds) else 0
    return HubRestoreResult(status, safety, made, failed, tidyFailed = tidyFailed)
}

private class KeptText(
    val itemId: RecordId, val title: String, val body: ByteArray, val private: Boolean, val noteId: RecordId,
)

/**
 * Note text, by item, that another copy wrote since the backup and this copy
 * has not edited, with the conflict note's ID (the merge's, from the current
 * and the backup's body stamps). Private if the item (or its series) is private
 * now or will be once the backup is restored.
 */
private fun PimStore.otherCopiesTextSince(records: List<Entry>): List<KeptText> {
    val inBackup = records.associateBy { it.id }
    fun privateIn(e: Entry?) = e != null && e.type == TYPE_ITEM && !e.isDeleted && decodeItem(e).first.isPrivate
    val out = ArrayList<KeptText>()
    for (b in records) {
        if (b.type != TYPE_ITEM || b.isDeleted) continue
        val current = log.find(b.id)?.entry ?: continue
        if (current.isDeleted) continue
        val now = FieldStamps.of(current).body
        val then = FieldStamps.of(b).body
        if (now.origin == copyId || (now.version == then.version && now.origin == then.origin)) continue
        val body = current.fields.firstOrNull { it.tag == ItemTag.BODY }?.value ?: continue
        if (body.isEmpty()) continue
        val item = item(b.id) ?: continue
        val series = seriesOf(b.id)
        val private = privateItem(item) || privateIn(b) || (series != null && privateIn(inBackup[series]))
        // [now, then], deliberately not sorted older first as the merge's pair is: when a merge
        // already made the note for these two bodies (holding the backup's text, the one that
        // lost), the same ID would make this restore find that note and skip, losing [now]'s text.
        out += KeptText(b.id, item.title, body, private, conflictNoteId(b.id, listOf<BodyStamp>(now, then)))
    }
    return out
}

/** Writes [t]'s note and its link, as the merge's conflictNote does. True if the note is new, null if it was there, false if a write failed. */
private fun PimStore.writeConflictNote(t: KeptText, localDate: Int): Boolean? {
    val linkId = conflictLinkId(t.noteId)
    val noteThere = log.find(t.noteId) != null
    if (noteThere && log.find(linkId) != null) return null // a removed note or link (a marker) stays removed
    if (!noteThere) {
        val nb = log.find(CONFLICTS_NOTEBOOK)?.entry
        if (nb == null || nb.isDeleted) {
            writeRecord(TYPE_NOTEBOOK, CONFLICTS_NOTEBOOK, encodeNotebook(Notebook(CONFLICTS_NOTEBOOK, "Conflicts")).fields) ?: return false
        }
        val fields = conflictNoteFields(conflictTitle(t.title, localDate), t.body, t.private, wallClock.nowMs())
        writeRecord(TYPE_ITEM, t.noteId, fields) ?: return false
    }
    if (log.find(linkId) == null) writeRecord(TYPE_LINK, linkId, conflictLinkFields(t.itemId, t.noteId)) ?: return false
    return if (noteThere) null else true
}
