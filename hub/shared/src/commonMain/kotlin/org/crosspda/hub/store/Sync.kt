package org.crosspda.hub.store

// What the store does for a sync session (docs/pim-sync-protocol.md): the
// knowledge vector encoding, what to send, the clock-ahead check, writing
// received entries newest-wins, and the first-session ID list. The hub's
// field merge (hub-sync group 5) replaces [applyReceived] for items and
// settings; everything else here stays.

/** Per origin, the highest version held (design D3). A copy ID not listed means 0. */
class KnowledgeVector(entries: Map<CopyId, Long> = emptyMap()) {
    private val map = HashMap(entries)

    operator fun get(origin: CopyId): Long = map[origin] ?: 0L
    val entries: Map<CopyId, Long> get() = map

    /** Only ever raised. */
    fun raise(origin: CopyId, version: Long) {
        if (versionCompare(version, this[origin]) > 0) map[origin] = version
    }

    fun raiseAll(other: KnowledgeVector) {
        for ((o, v) in other.map) raise(o, v)
    }

    fun covers(origin: CopyId, version: Long) = versionCompare(version, this[origin]) <= 0

    fun without(origin: CopyId) = KnowledgeVector(map.filterKeys { it != origin })
    fun with(origin: CopyId, version: Long) = KnowledgeVector(map).also { it.raise(origin, version) }

    /** `u16` count, then (copy ID, `u64` version) in ascending copy ID order. */
    fun encode(): ByteArray {
        val w = ByteWriter()
        val sorted = map.entries.filter { it.value != 0L }.sortedBy { it.key }
        w.u16(sorted.size)
        for ((o, v) in sorted) {
            w.bytes(o.bytes())
            w.u64(v)
        }
        return w.toByteArray()
    }

    override fun equals(other: Any?) = other is KnowledgeVector && map.filterValues { it != 0L } == other.map.filterValues { it != 0L }
    override fun hashCode() = map.filterValues { it != 0L }.hashCode()
    override fun toString() = map.entries.sortedBy { it.key }.joinToString(prefix = "{", postfix = "}") { "${it.key}=${it.value}" }

    companion object {
        const val MAX_ENTRIES = 256

        fun decode(b: ByteArray): KnowledgeVector? {
            if (b.size < 2) return null
            val n = b.u16(0)
            if (n > MAX_ENTRIES || b.size != 2 + n * 16) return null
            val v = KnowledgeVector()
            var last: CopyId? = null
            for (i in 0 until n) {
                val o = CopyId.of(b, 2 + i * 16)
                if (last != null && o <= last) return null
                v.map[o] = b.u64(10 + i * 16)
                last = o
            }
            return v
        }
    }
}

const val ABORT_CLOCK_AHEAD = 9
const val CLOCK_AHEAD_LIMIT_MS = 86_400_000L

/** Records the protocol syncs: items, notebooks, tags, links, and settings of shared areas. */
fun syncedRecord(e: Entry, sharedAreas: Set<Int>): Boolean = when (e.type) {
    TYPE_ITEM, TYPE_NOTEBOOK, TYPE_TAG, TYPE_LINK -> true
    TYPE_SETTINGS -> e.id.settingsArea?.let { it in sharedAreas } == true
    else -> false
}

/**
 * What to send: every winning entry above the receiver's vector for its
 * origin, plus settings of areas newly shared since the last session, in
 * ascending version order. [sharedAreas] are the areas in both Hello lists.
 */
fun PimStore.export(receiver: KnowledgeVector, sharedAreas: Set<Int>, previousSharedAreas: Set<Int>): List<Entry> =
    log.slots.values.map { it.entry }.filter { e ->
        if (!syncedRecord(e, sharedAreas)) return@filter false
        val newlyShared = e.type == TYPE_SETTINGS && e.id.settingsArea !in previousSharedAreas
        newlyShared || !receiver.covers(e.origin, e.version)
    }.sortedWith { a, b ->
        versionCompare(a.version, b.version).takeIf { it != 0 } ?: a.origin.compareTo(b.origin).takeIf { it != 0 } ?: a.id.compareTo(b.id)
    }

/** True if any entry's version is more than a day ahead of [trustedTime] (Abort 9). */
fun clockAhead(batch: List<Entry>, trustedTime: Long): Boolean =
    batch.any { VersionClock.timeOf(it.version) - trustedTime > CLOCK_AHEAD_LIMIT_MS }

enum class ApplyStatus { Ok, Damaged, ClockAhead, Failed }

data class ReceiveResult(val status: ApplyStatus, val written: List<Entry>)

/**
 * Writes a received batch the device's way (record-level newest wins; the
 * firmware's `PimStore::applyBatch`). Every entry is checked before anything is
 * written; Damaged for a meta type, a zero ID, a settings record whose ID
 * isn't a settings ID or whose area isn't in [sharedAreas], or a batch that
 * would take [vector] past 256 origins. Then the clock-ahead check (skipped while [trustedTime] is unknown,
 * <= 0), then the clock moves above every version in the batch, then the
 * entries that win over what is held are written together, unchanged. Only
 * after they are written is [vector] raised for every entry from another copy,
 * ignored ones included. Nothing is written unless the status is Ok.
 */
fun PimStore.applyReceived(batch: List<Entry>, trustedTime: Long, vector: KnowledgeVector, sharedAreas: Set<Int>): ReceiveResult {
    if (!writable) return ReceiveResult(ApplyStatus.Failed, emptyList())
    val damaged = batch.any { e ->
        !e.isRecord || e.id.isZero || (e.type == TYPE_SETTINGS && e.id.settingsArea?.let { it in sharedAreas } != true)
    }
    val origins = vector.entries.filterValues { it != 0L }.keys + batch.map { it.origin }.filter { it != copyId }
    if (damaged || origins.size > KnowledgeVector.MAX_ENTRIES) return ReceiveResult(ApplyStatus.Damaged, emptyList())
    if (trustedTime > 0 && clockAhead(batch, trustedTime)) return ReceiveResult(ApplyStatus.ClockAhead, emptyList())
    val kept = ArrayList<Entry>()
    for (e in batch) {
        clock.observe(e.version)
        val held = log.find(e.id)?.entry
        if (held == null || e.winsOver(held)) kept += e
    }
    if (kept.isNotEmpty()) {
        if (!log.appendAll(kept)) return ReceiveResult(ApplyStatus.Failed, emptyList())
        for (e in kept) refresh(e.id)
    }
    for (e in batch) if (e.origin != copyId) vector.raise(e.origin, e.version)
    return ReceiveResult(ApplyStatus.Ok, kept)
}

/**
 * First session of a pairing (design D8): deletes, without markers, every
 * synced record whose winning version the hub's Done vector covers but whose
 * ID the hub's list lacks, then compacts so they stay gone. Returns the IDs.
 */
fun PimStore.applyIdList(hubIds: List<RecordId>, hubVector: KnowledgeVector, sharedAreas: Set<Int>): List<RecordId> {
    val sorted = hubIds.sorted()
    val gone = log.slots.values.map { it.entry }.filter { e ->
        syncedRecord(e, sharedAreas) && hubVector.covers(e.origin, e.version) && sorted.binarySearch(e.id) < 0
    }.map { it.id }.sorted()
    if (gone.isEmpty() || !writable) return emptyList()
    if (!log.compact(gone.toSet())) return emptyList()
    for (id in gone) refresh(id)
    return gone
}

/** Every record ID the hub holds (live and markers), ascending, for the IdList message. */
fun PimStore.idList(sharedAreas: Set<Int>): List<RecordId> =
    log.slots.values.map { it.entry }.filter { syncedRecord(it, sharedAreas) }.map { it.id }.sorted()

enum class RestoreMode {
    /** The backup wins: every backup record is written again; others get markers. */
    FromBackup,
    /** Only records deleted or missing in the store come back. */
    Latest,
}

enum class RestoreStatus {
    /** Everything written and compacted. */
    Done,
    /** Nothing written: the store can't be written, or the backup isn't a whole, clean snapshot. */
    Refused,
    /** A write failed part way: `restore.unfinished` stays; restoring again finishes the job. */
    Unfinished,
    /** Everything written, but the compaction after it failed. */
    Uncompacted,
}

/**
 * Restores a backup (docs/pim-record-format.md, "Restore"; design D15) into
 * the live log as new versions from this copy, then compacts. The copy ID
 * never changes. The backup is read whole first, so deletion markers for what
 * it lacks are written only after a complete, undamaged read. `restore.unfinished`
 * (holding [backupName]) is written before the first record and removed once
 * all are written; it also lists [keep], records not in the backup that
 * "Restore from backup" leaves (the hub's conflict notes, written first), so a
 * retry keeps them too. The caller (the hub's backup screen) takes a safety
 * backup first, as the firmware does (PimBackup.cpp restoreBackup).
 */
fun PimStore.restore(backup: ByteArray, mode: RestoreMode, backupName: String = "backup.log", keep: Set<RecordId> = emptySet()): RestoreStatus {
    if (!writable) return RestoreStatus.Refused
    val records = Log.readSnapshot(backup) ?: return RestoreStatus.Refused
    val marker = restoreUnfinishedPath
    files.remove(marker)
    val markerText = (listOf(backupName) + keep.sorted().map { it.toString() }).joinToString("\n")
    if (!files.append(marker, markerText.encodeToByteArray())) {
        files.remove(marker) // a partial marker would claim a restore that never started (PimBackup.cpp)
        return RestoreStatus.Refused
    }
    for (b in records) {
        val current = log.find(b.id)?.entry
        val live = current != null && !current.isDeleted
        if (b.isDeleted) {
            // The backup's marker is written again, as the firmware does, even for a record missing here.
            if (mode == RestoreMode.FromBackup) {
                log.append { version, origin -> Entry(b.type, b.flags, b.id, origin, version) } ?: return RestoreStatus.Unfinished
                refresh(b.id)
            }
            continue
        }
        if (mode == RestoreMode.Latest && live) continue
        val kept = b.fields.filter { it.tag != TAG_FIELD_STAMPS }
        val e = log.append { version, origin ->
            val fields = if (b.type == TYPE_ITEM || b.type == TYPE_SETTINGS) {
                val body = if (b.type == TYPE_ITEM) restoredBody(current?.takeIf { live }, b, origin, version) else BodyStamp(version, origin)
                withStamps(kept, FieldStamps.fresh(version, origin, body), origin, b.type)
            } else {
                kept
            }
            Entry(b.type, b.flags, b.id, origin, version, fields)
        } ?: return RestoreStatus.Unfinished
        refresh(e.id)
    }
    if (mode == RestoreMode.FromBackup) {
        val inBackup = records.map { it.id }.toHashSet()
        val extra = log.slots.values.map { it.entry }.filter { it.flags == 0 && it.id !in inBackup && it.id !in keep }
        for (e in extra) if (!deleteRecord(e.type, e.id)) return RestoreStatus.Unfinished
    }
    if (!files.remove(marker) && files.exists(marker)) return RestoreStatus.Unfinished
    return if (log.compact()) RestoreStatus.Done else RestoreStatus.Uncompacted
}

/**
 * The restored body's stamp: like a local edit of the current body when that
 * is this copy's own; otherwise (another copy's, or no current record) as if
 * the backup's text were typed again on top of the backup's own body.
 */
internal fun restoredBody(current: Entry?, backup: Entry, me: CopyId, version: Long): BodyStamp {
    if (current != null) {
        val c = FieldStamps.of(current).body
        if (c.origin == me) return BodyStamp(version, me, c.basedOnVersion, c.basedOnOrigin)
    }
    val b = FieldStamps.of(backup).body
    return if (b.origin != me) BodyStamp(version, me, b.version, b.origin) else BodyStamp(version, me, b.basedOnVersion, b.basedOnOrigin)
}
