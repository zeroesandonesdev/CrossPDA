package org.crosspda.hub.store

// The sync file `sync-peers-<N>.log` (docs/pim-record-format.md, "Sync
// file"; design D11): pairings and the knowledge vector, in the log's entry
// layout. The desktop keeps it in its store folder, as the device does.

const val TYPE_SYNC_PAIRING = 0x30
const val TYPE_SYNC_VECTOR = 0x31
const val SYNC_FILE_FORMAT = 1
const val SYNC_FILE_REWRITE_BYTES = 16 * 1024

data class Pairing(
    val id: RecordId,
    val key: ByteArray,
    val peerCopyId: CopyId,
    val peerName: String = "",
    val peerVector: KnowledgeVector = KnowledgeVector(),
    /** The peer's settings areas at its last Done; null = none yet. */
    val peerAreas: List<Int>? = null,
    /** Device only: the hub's last address. */
    val address: String? = null,
    val lastSession: Long? = null,
    /** The highest version received from the peer's own copy ID (design D16). */
    val peerOwnHighest: Long = 0,
    val unknown: List<Field> = emptyList(),
) {
    fun fields(): List<Field> {
        val f = ArrayList<Field>()
        f += Field(1, key)
        f += Field(2, peerCopyId.bytes())
        if (peerName.isNotEmpty()) f += Field(3, peerName.encodeToByteArray())
        if (peerVector.entries.any { it.value != 0L }) f += Field(4, peerVector.encode())
        peerAreas?.takeIf { it.isNotEmpty() }?.let { a -> f += Field(5, ByteArray(a.size) { a.sorted()[it].toByte() }) }
        address?.let { f += Field(6, it.encodeToByteArray()) }
        lastSession?.let { f += uintField(7, it, 8) }
        if (peerOwnHighest != 0L) f += uintField(8, peerOwnHighest, 8)
        f += unknown
        return f.sortedBy { it.tag }
    }

    override fun equals(other: Any?) = other is Pairing && fields() == other.fields() && id == other.id
    override fun hashCode() = id.hashCode()

    companion object {
        fun decode(e: Entry): Pairing? {
            var key: ByteArray? = null
            var peer: CopyId? = null
            var p = Pairing(e.id, ByteArray(0), CopyId.ZERO)
            val unknown = ArrayList<Field>()
            for (f in e.fields) when (f.tag) {
                1 -> if (f.value.size == 32) key = f.value
                2 -> if (f.value.size == 8) peer = CopyId.of(f.value, 0)
                3 -> p = p.copy(peerName = f.value.decodeToString())
                4 -> KnowledgeVector.decode(f.value)?.let { p = p.copy(peerVector = it) }
                5 -> p = p.copy(peerAreas = f.value.map { it.toInt() and 0xFF })
                6 -> p = p.copy(address = f.value.decodeToString())
                7 -> if (f.value.size == 8) p = p.copy(lastSession = f.value.u64(0))
                8 -> if (f.value.size == 8) p = p.copy(peerOwnHighest = f.value.u64(0))
                else -> unknown += f
            }
            return p.copy(key = key ?: return null, peerCopyId = peer ?: return null, unknown = unknown)
        }
    }
}

class SyncFile(
    private val fs: StoreFiles,
    private val dir: String,
    private val clock: VersionClock,
    /** This copy's copy ID (the store's), the origin of every entry. */
    private val copyId: () -> CopyId,
) {
    private val winners = LinkedHashMap<RecordId, Entry>()
    private var vectorEntry: Entry? = null
    var generation: Long = 0
        private set
    private var size = 0L

    val pairings: Map<RecordId, Pairing>
        get() = winners.values.filter { !it.isDeleted }.mapNotNull { Pairing.decode(it) }.associateBy { it.id }

    /** Every origin except this copy's own (its own entry is the clock). */
    val vector: KnowledgeVector
        get() = vectorEntry?.field(1)?.let { KnowledgeVector.decode(it) } ?: KnowledgeVector()

    fun path(g: Long) = "$dir/sync-peers-$g.log"

    /** True while saves are refused: the file couldn't be read or replaced at open. */
    val savesRefused: Boolean get() = generation == 0L

    /**
     * Loads the highest complete generation, deleting cut rewrites and older
     * generations. If a generation can't be read, nothing is deleted and saves
     * are refused. A generation written under another copy ID (a cut "Reset
     * sync identity") is not used: a new empty generation replaces it.
     */
    fun open(): Boolean {
        winners.clear()
        vectorEntry = null
        generation = 0
        if (!fs.makeDirs(dir)) return false
        val gens = generationsIn(fs.list(dir) ?: return false, "sync-peers").sortedDescending()
        val cut = ArrayList<Long>()
        for (g in gens) {
            val data = fs.readAll(path(g)) ?: return false // delete nothing, refuse saves
            var headerOrigin: CopyId? = null
            val scan = scanEntries(data) { h, at ->
                clock.observe(h.version)
                if (h.type == TYPE_LOG_HEADER && at == 0) headerOrigin = h.origin
            }
            if (headerOrigin == null || (g != 1L && !scan.complete)) {
                cut += g
                continue
            }
            for (c in cut) fs.remove(path(c)) // cut rewrites; their numbers are used again
            for (older in gens) if (older < g) fs.remove(path(older))
            if (headerOrigin != copyId()) {
                generation = g
                return writeGeneration(g + 1, includeState = false).also { if (!it) generation = 0 }
            }
            load(data)
            generation = g
            size = data.size.toLong()
            if (scan.goodEnd < data.size && scan.tornTail && fs.truncate(path(g), scan.goodEnd)) size = scan.goodEnd
            return true
        }
        for (c in cut) fs.remove(path(c))
        return writeGeneration(1, includeState = false)
    }

    private fun load(data: ByteArray) {
        scanEntries(data) { h, at ->
            val e = EntryCodec.decode(data, at, at + h.size)!!
            when (h.type) {
                TYPE_SYNC_PAIRING -> if (!h.id.isZero) {
                    val old = winners[h.id]
                    if (old == null || e.winsOver(old)) winners[h.id] = e
                }
                TYPE_SYNC_VECTOR -> if (vectorEntry?.let { e.winsOver(it) } != false) vectorEntry = e
            }
        }
    }

    private fun header(g: Long) = Entry(
        TYPE_LOG_HEADER, origin = copyId(), version = clock.next(),
        fields = listOf(uintField(1, SYNC_FILE_FORMAT.toLong(), 2), uintField(2, g, 4)),
    )

    /** Header, then (unless a fresh start) every pairing and the vector, then "complete" (generations after 1). */
    private fun writeGeneration(g: Long, includeState: Boolean): Boolean {
        val w = ByteWriter()
        w.bytes(header(g).encode())
        var count = 0L
        if (includeState) {
            for (e in winners.values.filter { !it.isDeleted }) {
                w.bytes(e.encode()); count++
            }
            vectorEntry?.let { w.bytes(it.encode()); count++ }
        }
        if (g > 1) {
            val before = w.toByteArray()
            w.bytes(Entry(TYPE_COMPACTION_COMPLETE, origin = copyId(), version = clock.next(),
                fields = listOf(uintField(1, count, 4), uintField(2, crc32(before), 4))).encode())
        }
        val bytes = w.toByteArray()
        if (fs.exists(path(g)) || !fs.append(path(g), bytes)) {
            fs.remove(path(g))
            return false
        }
        generation = g
        size = bytes.size.toLong()
        if (!includeState) {
            winners.clear()
            vectorEntry = null
        }
        // The old generation is deleted at the next open (format, "Sync file").
        return true
    }

    private fun append(e: Entry): Boolean {
        if (generation == 0L) return false
        val bytes = e.encode()
        if (!fs.append(path(generation), bytes)) {
            fs.truncate(path(generation), size)
            return false
        }
        size += bytes.size
        if (e.type == TYPE_SYNC_VECTOR) vectorEntry = e else winners[e.id] = e
        if (size > SYNC_FILE_REWRITE_BYTES) rewrite()
        return true
    }

    /** Writes the winning entries into generation N + 1; the old one goes at the next open. */
    fun rewrite(): Boolean {
        if (savesRefused) return false
        val names = fs.list(dir) ?: return false
        val next = (generationsIn(names, "sync-peers") + generation).max() + 1
        return writeGeneration(next, includeState = true)
    }

    fun putPairing(p: Pairing): Boolean =
        append(Entry(TYPE_SYNC_PAIRING, 0, p.id, copyId(), clock.next(), p.fields()))

    fun removePairing(id: RecordId): Boolean =
        winners[id]?.takeIf { !it.isDeleted } != null && append(Entry(TYPE_SYNC_PAIRING, FLAG_DELETED, id, copyId(), clock.next()))

    /** Raises the stored vector (never lowers it); this copy's own origin is left out. */
    fun raiseVector(by: KnowledgeVector): Boolean {
        val v = vector
        v.raiseAll(by.without(copyId()))
        if (v == vector) return true
        return append(Entry(TYPE_SYNC_VECTOR, 0, RecordId.ZERO, copyId(), clock.next(), listOf(Field(1, v.encode()))))
    }

    /** The vector sent on the wire: the stored one plus this copy's own origin at its clock. */
    fun wireVector(): KnowledgeVector = vector.with(copyId(), clock.last)

    /** "Reset sync identity": a new generation with no pairings and an empty vector. */
    fun reset(): Boolean {
        if (savesRefused) return false
        val names = fs.list(dir) ?: return false
        val next = (generationsIn(names, "sync-peers") + generation).max() + 1
        return writeGeneration(next, includeState = false)
    }
}
