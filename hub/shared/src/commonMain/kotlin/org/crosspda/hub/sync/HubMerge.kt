package org.crosspda.hub.sync

import org.crosspda.hub.store.BodyStamp
import org.crosspda.hub.store.CopyId
import org.crosspda.hub.store.Entry
import org.crosspda.hub.store.Field
import org.crosspda.hub.store.FieldStamps
import org.crosspda.hub.store.ItemTag
import org.crosspda.hub.store.LinkType
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.TAG_FIELD_STAMPS
import org.crosspda.hub.store.TAG_SWEPT_FOR
import org.crosspda.hub.store.TYPE_ITEM
import org.crosspda.hub.store.TYPE_LINK
import org.crosspda.hub.store.TYPE_NOTEBOOK
import org.crosspda.hub.store.TYPE_SETTINGS
import org.crosspda.hub.store.crc32
import org.crosspda.hub.store.sha256
import org.crosspda.hub.store.versionCompare
import org.crosspda.hub.store.wins
import org.crosspda.hub.store.withStamps

/** Design D7: the "Conflicts" notebook's fixed ID. */
val CONFLICTS_NOTEBOOK: RecordId = RecordId(sha256("CrossPDA Conflicts".encodeToByteArray()).copyOf(16))

private const val ROLE_NOTE = 1
private const val ROLE_TASK = 2
private const val ROLE_EVENT = 4
private val ROLE_RANGES = listOf(1 to (256..511), 2 to (512..767), 4 to (768..1023), 8 to (1024..1279), 16 to (1280..1535), 32 to (1536..1791))

/**
 * The hub's merge on arrival (design D6-D8; docs/pim-sync-protocol.md,
 * "Receiving a record"). A port of the reference in
 * `test/pim_fixtures/sync/make_sync_fixtures.py` (class Hub), checked against
 * every `merge` fixture. One instance per session: it keeps the Done counts.
 *
 * "Already holds the same origin and version" covers every entry still in
 * the log files, superseded ones included ([org.crosspda.hub.store.Log.heldCrc]);
 * after a compaction only winning entries are left to compare with.
 */
class HubMerge(private val store: PimStore, private val localDate: () -> Int) {
    var conflicts = 0
        private set
    /** The conflict notes this merge made, in order (counted in [conflicts]). */
    val conflictNoteIds = ArrayList<RecordId>()
    var restored = 0
        private set
    var merged = 0
        private set

    /** Abort code once the session must end (4: looks copied), else null. */
    var abort: Int? = null
        private set

    /** False after a write failed (Abort 6). */
    var failed = false
        private set

    private val hub: CopyId get() = store.copyId
    private fun current(id: RecordId): Entry? = store.log.find(id)?.entry

    /**
     * Merges one batch: the clock first moves above every version in it
     * (design D17), then each entry is merged in order. Returns false if the
     * session must end ([abort] or [failed]).
     */
    fun receiveBatch(batch: List<Entry>): Boolean {
        if (abort != null || failed) return false
        // Same origin and version with different bytes: refuse before writing anything (design D16).
        for (e in batch) {
            val crc = store.log.heldCrc(e.id, e.origin, e.version) ?: continue
            if (crc != crcOf(e)) {
                abort = ABORT_LOOKS_COPIED
                return false
            }
        }
        for (e in batch) store.clock.observe(e.version)
        for (e in batch) {
            receive(e)
            if (abort != null || failed) return false
        }
        return true
    }

    private fun receive(e: Entry) {
        val crc = store.log.heldCrc(e.id, e.origin, e.version)
        if (crc != null) {
            if (crc != crcOf(e)) abort = ABORT_LOOKS_COPIED else repair(e.id)
            return // held byte for byte: ignored, apart from finishing what it started
        }
        val h = current(e.id)
        merged++
        if ((e.type == TYPE_ITEM || e.type == TYPE_SETTINGS) && h != null) {
            mergeStamped(h, e)
        } else if (h == null || e.winsOver(h)) {
            // No stamps, or nothing held: whole-record newest wins, as on the device.
            if (!write(e)) return
            if (e.type == TYPE_LINK && !e.isDeleted) deletedEndpoint(e)?.let { sweepLink(e, it) }
            if (!failed) afterWrite(e)
        }
        repair(e.id)
    }

    /**
     * Finishes the follow-up writes of an earlier merge of this record that a
     * cut or a failed write left undone (protocol, "Details settled"): a
     * deleted item's live links are swept, a live link to a deleted item is
     * swept, a live item brings back the markers labelled with it, and a
     * live file whose note is deleted is swept. Each step writes nothing once
     * done, so it runs after every received entry, held ones included.
     */
    private fun repair(id: RecordId) {
        if (failed || abort != null) return
        val c = current(id) ?: return
        when {
            c.type == TYPE_ITEM && c.isDeleted -> afterWrite(c)
            c.type == TYPE_LINK && !c.isDeleted -> deletedEndpoint(c)?.let { sweepLink(c, it) }
            c.type == TYPE_ITEM -> {
                val n = bring(id)
                if (n > 0) restored++ else if (n == 0 && isFile(c)) deletedNoteOf(id)?.let { sweepFile(id, it) }
            }
        }
    }

    /**
     * The end of a direction, after its last batch (pim-projects D6): a live
     * file with no live "attachment of" link is swept. Its marker is labelled
     * "swept for" the note its newest link named if that note is deleted,
     * else "swept for" the file itself, so a late link brings it back
     * ([sweepLink]). Waiting for the end means a file is never swept while
     * its link is on the way. Returns false if a write failed.
     */
    fun endOfDirection(): Boolean {
        if (failed || abort != null) return false
        val files = store.log.slots.values.map { it.entry }.filter { it.type == TYPE_ITEM && isFile(it) }.map { it.id }.sorted()
        for (file in files) {
            if (countingLink(file) != null) continue
            val named = store.log.lastNoteNamed(file)
            sweepFile(file, if (named != null && isDeletedItem(named)) named else file)
            if (failed) return false
        }
        return true
    }

    /** Brings back what [item]'s deletion took (design D8); -1 and [failed] if a write failed. */
    private fun bring(item: RecordId): Int = store.bringBack(item).also { if (it < 0) failed = true }

    // --- Writing ---

    private fun write(e: Entry): Boolean {
        if (store.log.appendExact(e) == null) {
            failed = true
            return false
        }
        store.refresh(e.id)
        return true
    }

    private fun writeNew(type: Int, flags: Int, id: RecordId, build: (Long, CopyId) -> List<Field>): Entry? {
        val e = store.log.append { version, origin -> Entry(type, flags, id, origin, version, build(version, origin)) }
        if (e == null) {
            failed = true
            return null
        }
        store.refresh(id)
        return e
    }

    /** Orphan sweep: the link is deleted with a "swept for" label naming the deleted item. */
    private fun sweep(linkId: RecordId, item: RecordId) {
        if (!store.deleteRecord(TYPE_LINK, linkId, TAG_SWEPT_FOR to item)) failed = true
    }

    /**
     * Sweeps a live link whose end [deleted] is a deleted item. An
     * "attachment of" link whose note is deleted takes its live file with it
     * when the note takes the file ([takesFile]). One whose file was swept
     * "for" itself (no link had arrived by the end of a direction) brings the
     * file back while the note lives: the link was only late.
     */
    private fun sweepLink(link: Entry, deleted: RecordId) {
        val ends = linkEnds(link)
        val from = ends.getOrNull(0)
        val note = ends.getOrNull(1)
        val attachment = link.field(3)?.firstOrNull()?.toInt() == LinkType.AttachmentOf.code
        if (attachment && from != null && note != null) {
            val file = current(from)
            if (deleted == note && file != null && isFile(file) && takesFile(note, from)) return sweepFile(from, note)
            if (deleted == from && file != null && file.isDeleted && sweptFor(file) == from && !isDeletedItem(note) && current(note) != null) {
                val n = bring(from)
                if (n > 0) restored++
                return
            }
        }
        sweep(link.id, deleted)
    }

    private fun linkType(l: Entry): Int? = l.field(3)?.firstOrNull()?.toInt()

    /** The item a marker's "swept for" label names, or null. */
    private fun sweptFor(e: Entry): RecordId? = e.field(TAG_SWEPT_FOR)?.takeIf { it.size == 16 }?.let { RecordId(it) }

    /** The file's counting "attachment of" link (the lowest live ID) to a live note, or null. */
    private fun countingLink(file: RecordId): Entry? = liveLinksTouching(file)
        .filter { linkType(it) == LinkType.AttachmentOf.code && linkEnds(it).firstOrNull() == file }
        .minByOrNull { it.id }

    /**
     * Whether deleting [note] takes [file], as the device's deleteItem decides
     * (its counting link only): the file's lowest live "attachment of" link
     * names [note], or the file has no live one and [note] is a note its
     * links named.
     */
    private fun takesFile(note: RecordId, file: RecordId): Boolean {
        val counting = countingLink(file)
        return if (counting != null) linkEnds(counting).getOrNull(1) == note else note in store.log.notesNamed(file)
    }

    private fun isFile(e: Entry): Boolean =
        !e.isDeleted && (e.field(ItemTag.ROLES)?.firstOrNull()?.toInt()?.and(Role.FILE) ?: 0) != 0

    private fun isDeletedItem(id: RecordId): Boolean = current(id)?.let { it.isDeleted && it.type == TYPE_ITEM } == true

    /** A deleted note that takes [file] ([takesFile]), or null. */
    private fun deletedNoteOf(file: RecordId): RecordId? = store.log.notesNamed(file).sorted().firstOrNull { isDeletedItem(it) && takesFile(it, file) }

    private fun liveLinksTouching(item: RecordId): List<Entry> = store.log.slots.values.map { it.entry }
        .filter { it.type == TYPE_LINK && !it.isDeleted && item in linkEnds(it) }.sortedBy { it.id }

    /**
     * Sweeps a file: each live link of it is labelled with the deleted item it
     * joined ([label] for a link to it, else the file), then the file is
     * labelled with [label]: the deleted note, or the file itself.
     */
    private fun sweepFile(file: RecordId, label: RecordId) {
        for (l in liveLinksTouching(file)) {
            sweep(l.id, if (label in linkEnds(l)) label else file)
            if (failed) return
        }
        if (!store.deleteRecord(TYPE_ITEM, file, TAG_SWEPT_FOR to label)) failed = true
    }

    private fun linkEnds(link: Entry): List<RecordId> =
        listOf(1, 2).mapNotNull { t -> link.fields.firstOrNull { it.tag == t }?.value?.takeIf { it.size == 16 }?.let { RecordId(it) } }

    private fun deletedEndpoint(link: Entry): RecordId? = linkEnds(link).firstOrNull { end ->
        current(end)?.let { it.isDeleted && it.type == TYPE_ITEM } == true
    }

    /** A deleted item takes the hub's remaining live links with it, and a deleted note its live files first. */
    private fun afterWrite(e: Entry?) {
        if (e == null || e.type != TYPE_ITEM || !e.isDeleted) return
        val files = store.log.slots.values.map { it.entry }.filter { it.type == TYPE_ITEM && isFile(it) && takesFile(e.id, it.id) }
            .map { it.id }.sorted()
        for (file in files) {
            sweepFile(file, e.id)
            if (failed) return
        }
        val touching = store.log.slots.values.map { it.entry }
            .filter { it.type == TYPE_LINK && !it.isDeleted && e.id in linkEnds(it) }
            .map { it.id }.sorted()
        for (id in touching) {
            sweep(id, e.id)
            if (failed) return
        }
    }

    private fun maxStamp(e: Entry): Long {
        val s = FieldStamps.of(e)
        return (listOf(s.base, s.body.version) + s.listed.values).maxWith { a, b -> versionCompare(a, b) }
    }

    /** Writes [rec] as is if it wins by version over [other], else the same content as a new hub version. */
    private fun writeWinning(rec: Entry, other: Entry) {
        when {
            rec.winsOver(other) -> write(rec)
            rec.isDeleted -> writeNew(rec.type, rec.flags, rec.id) { _, _ -> emptyList() }
            else -> reissue(rec)
        }
    }

    private fun reissue(rec: Entry) {
        val plain = rec.fields.filter { it.tag != TAG_FIELD_STAMPS && !(rec.type == TYPE_ITEM && it.tag in ItemTag.RETIRED) }
        writeNew(rec.type, 0, rec.id) { version, origin ->
            if (rec.type == TYPE_ITEM || rec.type == TYPE_SETTINGS) {
                val s = FieldStamps.of(rec)
                val listed = if (rec.type == TYPE_ITEM) s.listed.filterKeys { it !in ItemTag.RETIRED } else s.listed
                withStamps(plain, FieldStamps(version, s.base, listed, s.body, true), origin, rec.type)
            } else {
                plain
            }
        }
    }

    // --- Items and settings ---

    private fun mergeStamped(h: Entry, e: Entry) {
        if (e.isDeleted && h.isDeleted) {
            if (e.winsOver(h)) write(e)
            return
        }
        if (e.isDeleted) { // a deletion against a live record
            if (versionCompare(maxStamp(h), e.version) <= 0) {
                writeWinning(e, h)
                if (!failed) afterWrite(current(e.id))
                return
            }
            // Changed after the deletion: kept (design D8).
            var wrote = 0
            if (e.winsOver(h)) {
                reissue(h)
                if (failed) return
                wrote++
            }
            if (h.type == TYPE_ITEM) {
                val n = bring(h.id)
                if (n < 0) return
                wrote += n
            }
            if (wrote > 0) restored++
            return
        }
        if (h.isDeleted) { // an edit against a deletion the hub holds
            if (versionCompare(maxStamp(e), h.version) > 0) {
                writeWinning(e, h)
                if (failed || (e.type == TYPE_ITEM && bring(e.id) < 0)) return
                restored++
            } else if (e.winsOver(h)) {
                writeNew(h.type, h.flags, h.id) { _, _ -> emptyList() }
            }
            return
        }
        mergeFields(h, e)
    }

    private fun values(e: Entry, tag: Int): List<ByteArray> = e.fields.filter { it.tag == tag }.map { it.value }

    private fun sameValues(a: List<ByteArray>, b: List<ByteArray>) = a.size == b.size && a.indices.all { a[it].contentEquals(b[it]) }

    private fun tagsOf(e: Entry) = e.fields.map { it.tag }.filter { it != TAG_FIELD_STAMPS }.toSet()

    private fun mergeFields(h: Entry, e: Entry) {
        val item = h.type == TYPE_ITEM
        val sh = FieldStamps.of(h)
        val se = FieldStamps.of(e)
        val tags = (tagsOf(h) + tagsOf(e) + sh.listed.keys + se.listed.keys).toMutableSet()
        tags -= TAG_FIELD_STAMPS
        if (item) {
            tags -= ItemTag.BODY
            // Retired project tags are dropped with their stamps (pim-projects D18).
            tags -= ItemTag.RETIRED
        }
        val result = HashMap<Int, List<ByteArray>>()
        val stamps = HashMap<Int, Long>()
        for (t in tags.sorted()) {
            val a = sh.stampOf(t, h.type)
            val b = se.stampOf(t, h.type)
            val vh = values(h, t)
            val ve = values(e, t)
            val c = versionCompare(b, a)
            if (c > 0 || (c == 0 && !sameValues(vh, ve) && e.origin > h.origin)) {
                result[t] = ve; stamps[t] = b
            } else {
                result[t] = vh; stamps[t] = a
            }
        }
        var body: BodyStamp? = null
        var conflict: Pair<List<ByteArray>, List<BodyStamp>>? = null
        if (item) {
            val bh = sh.body
            val be = se.body
            val th = values(h, ItemTag.BODY)
            val te = values(e, ItemTag.BODY)
            var pickE = newer(be, bh)
            val sameStamp = be.version == bh.version && be.origin == bh.origin
            val eOnH = be.basedOnVersion == bh.version && be.basedOnOrigin == bh.origin
            val hOnE = bh.basedOnVersion == be.version && bh.basedOnOrigin == be.origin
            if (!sameValues(th, te) && !sameStamp && be.origin != bh.origin && !eOnH && !hOnE) {
                conflict = (if (pickE) th else te) to listOf(bh, be).sortedWith { x, y -> if (newer(x, y)) 1 else if (newer(y, x)) -1 else 0 }
            } else if (be.origin == bh.origin || sameStamp) {
                // Same copy: the newer stamp wins.
            } else if (eOnH) {
                pickE = true
            } else if (hOnE) {
                pickE = false
            }
            if (pickE) {
                result[ItemTag.BODY] = te; body = be
            } else {
                result[ItemTag.BODY] = th; body = bh
            }
            // A removed role removes every field in its range; the repeat rule goes with the last of task and event.
            val roles = result[ItemTag.ROLES].orEmpty()
            val bits = roles.lastOrNull()?.firstOrNull()?.toInt()?.and(0xFF) ?: 0
            val drop = ROLE_RANGES.filter { bits and it.first == 0 }.map { it.second }.toMutableList()
            if (bits and (ROLE_TASK or ROLE_EVENT) == 0) drop += ItemTag.REPEAT_RULE..ItemTag.REPEAT_RULE
            for (range in drop) for (t in result.keys.toList()) {
                if (t in range && result.getValue(t).isNotEmpty()) {
                    result[t] = emptyList()
                    val roleStamp = stamps[ItemTag.ROLES] ?: sh.base
                    stamps[t] = if (versionCompare(stamps.getValue(t), roleStamp) >= 0) stamps.getValue(t) else roleStamp
                }
            }
        }
        val base = if (versionCompare(sh.base, se.base) <= 0) sh.base else se.base

        fun sameAs(rec: Entry, s: FieldStamps): Boolean {
            for (t in result.keys + tagsOf(rec)) {
                if (item && t == ItemTag.BODY) continue
                if (!sameValues(values(rec, t), result[t].orEmpty())) return false
                if (s.stampOf(t, rec.type) != (stamps[t] ?: s.base)) return false
            }
            if (item && (!sameValues(values(rec, ItemTag.BODY), result.getValue(ItemTag.BODY)) || s.body != body)) return false
            return true
        }

        // The conflict note goes first, so a cut after it leaves the merge to be
        // done again (the incoming entry is not yet held) and the note is found.
        if (conflict != null) {
            val title = result[ItemTag.TITLE].orEmpty().firstOrNull()?.decodeToString() ?: ""
            val own = result[ItemTag.PRIVATE].orEmpty().lastOrNull()
            val private = (own != null && !(own.size == 1 && own[0].toInt() == 0)) || seriesPrivate(h.id)
            if (!conflictNote(h.id, title, private, conflict.first, conflict.second)) return
        }
        val eWins = e.winsOver(h)
        if (sameAs(e, se) && eWins) {
            write(e)
        } else if (sameAs(h, sh) && !eWins) {
            // The hub's record already is the result.
        } else {
            val fields = result.keys.sorted().flatMap { t -> result.getValue(t).map { Field(t, it) } }
            val listed = stamps.filterValues { it != base }
            writeNew(h.type, 0, h.id) { version, origin ->
                val b = body ?: BodyStamp(base, origin)
                withStamps(fields, FieldStamps(version, base, listed, b, true), origin, h.type)
            }
        }
    }

    /** A changed occurrence of a private series is private too (design D7, as `PimStore.privateItem`). */
    private fun seriesPrivate(id: RecordId): Boolean = store.seriesOf(id)?.let { store.item(it)?.isPrivate } == true

    private fun newer(a: BodyStamp, b: BodyStamp): Boolean = wins(a.version, a.origin, b.version, b.origin)

    /**
     * Design D7: a note in "Conflicts", private like the item (or its series),
     * attached to it. Counted only when the note is new, so a replay counts
     * nothing; a note whose link a cut left unwritten gets it. False if a
     * write failed.
     */
    private fun conflictNote(itemId: RecordId, title: String, private: Boolean, otherBody: List<ByteArray>, both: List<BodyStamp>): Boolean {
        val noteId = conflictNoteId(itemId, both)
        val linkId = conflictLinkId(noteId)
        if (current(noteId) == null) {
            conflicts++
            conflictNoteIds += noteId
            val nb = current(CONFLICTS_NOTEBOOK)
            if (nb == null || nb.isDeleted) {
                writeNew(TYPE_NOTEBOOK, 0, CONFLICTS_NOTEBOOK) { _, _ -> listOf(Field(1, "Conflicts".encodeToByteArray())) } ?: return false
            }
            val fields = conflictNoteFields(conflictTitle(title, localDate()), otherBody.firstOrNull(), private, store.wallClock.nowMs())
            writeNew(TYPE_ITEM, 0, noteId) { version, origin ->
                withStamps(fields, FieldStamps.fresh(version, origin), origin, TYPE_ITEM)
            } ?: return false
        }
        if (current(linkId) == null) { // a link the user removed (a marker) stays removed
            writeNew(TYPE_LINK, 0, linkId) { _, _ -> conflictLinkFields(itemId, noteId) } ?: return false
        }
        return true
    }

    /** Entries are compared by their CRC32 (the format's own check over every byte before it). */
    private fun crcOf(e: Entry): Long = e.encode().let { b -> crc32(b, 0, b.size - 4) }
}

/** A design D7 conflict note's ID: SHA-256 of the item ID and both body stamps, so a replay finds the same note. */
internal fun conflictNoteId(itemId: RecordId, both: List<BodyStamp>): RecordId {
    val seed = itemId.bytes() + both.flatMap { le64(it.version).toList() + it.origin.bytes().toList() }.toByteArray()
    return RecordId(sha256(seed).copyOf(16))
}

/** The ID of the link attaching conflict note [noteId] to its item. */
internal fun conflictLinkId(noteId: RecordId): RecordId =
    RecordId(sha256("CrossPDA conflict link".encodeToByteArray(), noteId.bytes()).copyOf(16))

/** A conflict note's fields: in "Conflicts", source kind "other", private if [private]. */
internal fun conflictNoteFields(title: String, body: ByteArray?, private: Boolean, now: Long): List<Field> {
    val fields = ArrayList<Field>()
    fields += Field(ItemTag.TITLE, title.encodeToByteArray())
    body?.let { fields += Field(ItemTag.BODY, it) }
    fields += Field(ItemTag.CREATED, le64(now))
    fields += Field(ItemTag.CHANGED, le64(now))
    fields += Field(ItemTag.ROLES, byteArrayOf(ROLE_NOTE.toByte()))
    fields += Field(ItemTag.NOTEBOOK, CONFLICTS_NOTEBOOK.bytes())
    if (private) fields += Field(ItemTag.PRIVATE, byteArrayOf(1))
    fields += Field(ItemTag.SOURCE_KIND, byteArrayOf(0))
    return fields
}

/** The fields of the Attached link from [itemId] to its conflict note. */
internal fun conflictLinkFields(itemId: RecordId, noteId: RecordId): List<Field> =
    listOf(Field(1, itemId.bytes()), Field(2, noteId.bytes()), Field(3, byteArrayOf(1)))

private fun le64(v: Long) = ByteArray(8) { (v ushr (8 * it)).toByte() }
