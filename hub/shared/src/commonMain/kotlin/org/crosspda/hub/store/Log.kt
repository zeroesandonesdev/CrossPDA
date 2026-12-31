package org.crosspda.hub.store

/**
 * The append-only store log (design D1-D2 of pim-core-data-model; a port of
 * `lib/PimStore/src/PimLog.cpp`): finds the live generation, keeps the
 * winning entry of every record in memory, and appends new versions.
 */
class Log(
    private val fs: StoreFiles,
    val clock: VersionClock,
    private val random: RandomSource,
    val dir: String,
) {
    enum class OpenStatus { Ok, Created, ReadOnlyNewer, Failed }

    data class OpenReport(
        val status: OpenStatus = OpenStatus.Failed,
        val damagedRegions: Int = 0,
        val tornTail: Boolean = false,
        val damagedCopies: List<String> = emptyList(),
        val savesRefused: Boolean = false,
    )

    /** The winning entry of one record, with its raw bytes and where it is. */
    class Slot(val entry: Entry, val bytes: ByteArray, var generation: Long, var offset: Long)

    private val index = HashMap<RecordId, Slot>()
    val slots: Map<RecordId, Slot> get() = index

    private data class HeldKey(val id: RecordId, val origin: CopyId, val version: Long)

    /** The CRC of every record entry still in the log files, superseded ones included (design D16). */
    private val held = HashMap<HeldKey, Long>()

    /** The CRC of the entry with this ID, origin and version if the log files hold one, else null. */
    fun heldCrc(id: RecordId, origin: CopyId, version: Long): Long? = held[HeldKey(id, origin, version)]

    /** What one "attachment of" entry with fields named: its note, at its version and origin. */
    class Named(val note: RecordId, val version: Long, val origin: CopyId)

    /**
     * For each file item, the note of every "attachment of" link entry with
     * fields still in the log files (live entries and labelled markers,
     * superseded ones included), newest kept per note. The orphan sweep reads
     * it (pim-projects D6): a plain marker names no note, so the note comes
     * from an older entry.
     */
    private val attachmentNotes = HashMap<RecordId, HashMap<RecordId, Named>>()

    /** The notes [file]'s "attachment of" entries in the log name. */
    fun notesNamed(file: RecordId): Set<RecordId> = attachmentNotes[file]?.keys.orEmpty().toSet()

    /** The note named by [file]'s newest "attachment of" entry with fields, or null. */
    fun lastNoteNamed(file: RecordId): RecordId? =
        attachmentNotes[file]?.values?.reduceOrNull { a, b -> if (wins(b.version, b.origin, a.version, a.origin)) b else a }?.note

    private fun noteAttachment(e: Entry) {
        if (e.type != TYPE_LINK || e.fields.isEmpty()) return
        val type = e.field(3)?.takeIf { it.size == 1 }?.u8(0) ?: return
        if (type != LinkType.AttachmentOf.code) return
        val from = e.field(1)?.takeIf { it.size == 16 }?.let { RecordId(it) } ?: return
        val to = e.field(2)?.takeIf { it.size == 16 }?.let { RecordId(it) } ?: return
        val notes = attachmentNotes.getOrPut(from) { HashMap() }
        val old = notes[to]
        if (old == null || wins(e.version, e.origin, old.version, old.origin)) notes[to] = Named(to, e.version, e.origin)
    }

    var copyId: CopyId = CopyId.ZERO
        private set
    var generation: Long = 0
        private set
    private var liveSize = 0L
    private var totalBytes = 0L
    private var recordBytes = 0L
    private var isOpen = false
    private var readOnly = false
    private var failed = false

    val writable: Boolean get() = isOpen && !readOnly && !failed
    val loadedBytes: Long get() = totalBytes

    fun generationPath(g: Long) = "$dir/records-$g.log"

    private class Scan {
        var fileSize = 0L
        var goodEnd = 0L
        var damaged = 0
        var headerOrigin = CopyId.ZERO
        var format = 0
        var haveHeader = false
        var complete = false
        var tornTail = false
    }

    fun find(id: RecordId): Slot? = index[id]

    fun open(): OpenReport {
        index.clear()
        held.clear()
        attachmentNotes.clear()
        copyId = CopyId.ZERO
        generation = 0
        liveSize = 0
        totalBytes = 0
        recordBytes = 0
        isOpen = false
        readOnly = false
        failed = false
        if (!fs.makeDirs(dir)) return OpenReport()
        val names = fs.list(dir) ?: return OpenReport()
        val found = generationsIn(names, "records").sortedDescending()
        if (found.isEmpty()) {
            copyId = CopyId.random(random)
            if (!writeHeader(1)) return OpenReport()
            generation = 1
            isOpen = true
            return OpenReport(OpenStatus.Created)
        }

        // The newest complete generation and any newer ones (a cut compaction):
        // the latest version of each record wins, so loading them all loses nothing.
        val scanned = ArrayList<Pair<Long, Scan>>()
        for (g in found) {
            val data = fs.readAll(generationPath(g))
            if (data == null) {
                index.clear()
                return OpenReport()
            }
            val s = scan(data, g)
            scanned += g to s
            if (g == 1L || s.complete) break
        }
        val (live, liveScan) = scanned.last()
        var damaged = 0
        for ((_, s) in scanned) {
            damaged += s.damaged
            if (s.format > FORMAT_VERSION) readOnly = true
        }
        generation = live
        liveSize = liveScan.fileSize
        copyId = if (liveScan.haveHeader) liveScan.headerOrigin else CopyId.ZERO
        isOpen = true
        if (readOnly) {
            totalBytes = scanned.sumOf { it.second.fileSize }
            return OpenReport(OpenStatus.ReadOnlyNewer, damaged, liveScan.tornTail)
        }

        // Keep one copy of each damaged file, the first time its damage is found.
        val copies = ArrayList<String>()
        var liveCopied = false
        for ((g, s) in scanned) {
            if (s.damaged == 0 || fs.exists("$dir/damaged-$g-1.log")) continue
            val path = keepDamagedCopy(g)
            if (path != null) {
                copies += path
                if (g == live) liveCopied = true
            } else {
                failed = true
            }
        }
        // Trim a torn or damaged end so the next save follows the last good entry.
        if (!failed && liveScan.goodEnd < liveScan.fileSize) {
            val damagedEnd = !liveScan.tornTail && !liveCopied
            val path = if (damagedEnd) keepDamagedCopy(live) else null
            if (damagedEnd && path == null) {
                failed = true
            } else if (fs.truncate(generationPath(live), liveScan.goodEnd)) {
                liveSize = liveScan.goodEnd
                if (path != null && path !in copies) copies += path
            } else {
                failed = true
            }
        }
        // A log left empty by a cut while it was created gets its header again.
        if (!failed && !liveScan.haveHeader) {
            if (liveSize == 0L) {
                copyId = CopyId.random(random)
                if (!writeHeader(live)) failed = true
            } else {
                failed = true
            }
        }
        totalBytes = scanned.sumOf { (g, s) -> if (g == live) liveSize else s.fileSize }
        return OpenReport(OpenStatus.Ok, damaged, liveScan.tornTail, copies, failed)
    }

    private fun keepDamagedCopy(g: Long): String? {
        for (k in 1 until 1000) {
            val path = "$dir/damaged-$g-$k.log"
            if (fs.exists(path)) continue
            if (fs.copy(generationPath(g), path)) return path
            fs.remove(path)
            return null
        }
        return null
    }

    private fun scan(data: ByteArray, g: Long): Scan {
        val s = Scan()
        s.fileSize = data.size.toLong()
        val r = scanEntries(data) { header, at ->
            clock.observe(header.version)
            when {
                header.type == TYPE_LOG_HEADER && at == 0 -> {
                    val e = EntryCodec.decode(data, at, at + header.size)!!
                    val format = e.fields.lastOrNull { it.tag == 1 && it.value.size == 2 }
                    if (format != null) {
                        s.haveHeader = true
                        s.format = format.value.u16(0)
                        s.headerOrigin = header.origin
                    }
                }
                header.type > 0x0F && g != 0L -> index(data, header, at, g)
            }
        }
        s.goodEnd = r.goodEnd
        s.damaged = r.damaged
        s.tornTail = r.tornTail
        s.complete = r.complete
        return s
    }

    private fun index(data: ByteArray, header: EntryHeader, at: Int, g: Long) {
        if (header.id.isZero) return
        held[HeldKey(header.id, header.origin, header.version)] = data.u32(at + header.size - 4)
        if (header.type == TYPE_LINK) EntryCodec.decode(data.copyOfRange(at, at + header.size))?.let(::noteAttachment)
        val old = index[header.id]
        if (old != null) {
            if (!wins(header.version, header.origin, old.entry.version, old.entry.origin)) return
            recordBytes -= old.bytes.size
        }
        val bytes = data.copyOfRange(at, at + header.size)
        index[header.id] = Slot(EntryCodec.decode(bytes)!!, bytes, g, at.toLong())
        recordBytes += header.size
    }

    private fun headerBytes(g: Long): ByteArray = Entry(
        TYPE_LOG_HEADER, origin = copyId, version = clock.next(),
        fields = listOf(uintField(1, FORMAT_VERSION.toLong(), 2), uintField(2, g, 4)),
    ).encode()

    private fun writeHeader(g: Long): Boolean {
        val bytes = headerBytes(g)
        val path = generationPath(g)
        if (!fs.append(path, bytes)) {
            fs.truncate(path, 0)
            return false
        }
        liveSize = bytes.size.toLong()
        totalBytes = liveSize
        return true
    }

    /**
     * Appends [build]'s entry, given the new version and this copy's origin,
     * durably. Null on failure, with the log as before.
     */
    fun append(build: (version: Long, origin: CopyId) -> Entry): Entry? {
        if (!writable) return null
        return appendExact(build(clock.next(), copyId))?.also { ownWrites++ }
    }

    /**
     * Appends one new entry of this copy's per builder, each with its own
     * version, in one append. When the write fails none of them are kept
     * (the file is cut back). A crash part-way through can still keep the
     * leading entries written whole, as with a received sync batch
     * ([appendAll]); the next open drops only the cut entry at the end.
     */
    fun appendMany(builds: List<(version: Long, origin: CopyId) -> Entry>): List<Entry>? {
        if (!writable) return null
        val entries = builds.map { it(clock.next(), copyId) }
        if (!appendAll(entries)) return null
        ownWrites += entries.size
        return entries
    }

    /**
     * Entries this copy wrote with a new version of its own (items, settings,
     * deletions; not received entries, headers or compaction marks). Counts
     * up for as long as the log is open.
     */
    var ownWrites: Long = 0
        private set

    /** Appends an entry unchanged (origin and version kept), e.g. one received in a sync. */
    fun appendExact(e: Entry): Entry? = if (appendAll(listOf(e))) e else null

    /** Appends entries unchanged in one durable write; on failure the log is as before. */
    fun appendAll(entries: List<Entry>): Boolean {
        if (!writable) return false
        val w = ByteWriter()
        val sizes = ArrayList<Int>(entries.size)
        try {
            for (e in entries) {
                val b = e.encode()
                sizes += b.size
                w.bytes(b)
            }
        } catch (_: IllegalArgumentException) {
            return false
        }
        val all = w.toByteArray()
        val path = generationPath(generation)
        if (!fs.append(path, all)) {
            if (!fs.truncate(path, liveSize)) failed = true
            return false
        }
        var at = 0
        for ((k, e) in entries.withIndex()) {
            val bytes = all.copyOfRange(at, at + sizes[k])
            clock.observe(e.version)
            if (e.isRecord && !e.id.isZero) {
                held[HeldKey(e.id, e.origin, e.version)] = bytes.u32(bytes.size - 4)
                noteAttachment(e)
                val old = index[e.id]
                if (old == null || wins(e.version, e.origin, old.entry.version, old.entry.origin)) {
                    if (old != null) recordBytes -= old.bytes.size
                    index[e.id] = Slot(e, bytes, generation, liveSize + at)
                    recordBytes += bytes.size
                }
            }
            at += sizes[k]
        }
        liveSize += all.size
        totalBytes += all.size
        return true
    }

    fun shouldCompact(): Boolean {
        val dead = (totalBytes - recordBytes).coerceAtLeast(0)
        return writable && dead > COMPACT_MIN_DEAD_BYTES && dead * 2 > totalBytes
    }

    private fun nextGeneration(): Long? {
        val names = fs.list(dir) ?: return null
        val highest = (generationsIn(names, "records") + generation).max()
        if (highest >= 0xFFFFFFFFL) return null
        val next = highest + 1 // numbers are never reused
        return if (fs.exists(generationPath(next))) null else next
    }

    /** Header, every winning entry in file order, then the "compaction complete" entry. */
    private fun snapshot(headerGeneration: Long, drop: Set<RecordId> = emptySet()): Pair<ByteArray, List<Pair<Slot, Long>>> {
        val w = ByteWriter(1 shl 16)
        w.bytes(headerBytes(headerGeneration))
        val order = index.entries.filter { it.key !in drop }.map { it.value }.sortedWith(compareBy<Slot>({ it.generation }, { it.offset }))
        val moves = ArrayList<Pair<Slot, Long>>(order.size)
        for (slot in order) {
            moves += slot to w.size.toLong()
            w.bytes(slot.bytes)
        }
        val before = w.toByteArray()
        val marker = Entry(
            TYPE_COMPACTION_COMPLETE, origin = copyId, version = clock.next(),
            fields = listOf(uintField(1, order.size.toLong(), 4), uintField(2, crc32(before), 4)),
        )
        w.bytes(marker.encode())
        return w.toByteArray() to moves
    }

    /**
     * Writes every winning entry to a new generation, then deletes older ones
     * except the one it replaced, which stays as a backup (D2). Records in
     * [drop] are left out with no marker; they leave the index only once the
     * new generation is complete.
     */
    fun compact(drop: Set<RecordId> = emptySet()): Boolean {
        if (!writable) return false
        val next = nextGeneration() ?: return false
        val path = generationPath(next)
        val (bytes, moves) = snapshot(next, drop)
        if (!fs.append(path, bytes)) {
            if (!fs.remove(path) && !fs.truncate(path, 0)) failed = true
            return false
        }
        val replaced = generation
        for ((slot, offset) in moves) {
            slot.generation = next
            slot.offset = offset
        }
        for (id in drop) index.remove(id)?.let { recordBytes -= it.bytes.size }
        // Only the winning entries are left in the files.
        held.clear()
        attachmentNotes.clear()
        for (slot in index.values) {
            held[HeldKey(slot.entry.id, slot.entry.origin, slot.entry.version)] = slot.bytes.u32(slot.bytes.size - 4)
            noteAttachment(slot.entry)
        }
        generation = next
        liveSize = bytes.size.toLong()
        totalBytes = liveSize
        val names = fs.list(dir) ?: return true
        for (g in generationsIn(names, "records")) if (g != next && g != replaced) fs.remove(generationPath(g))
        return true
    }

    /** The bytes [writeBackup] writes (a whole-store snapshot at generation 0), or null if not open. */
    fun backupBytes(): ByteArray? = if (isOpen) snapshot(0).first else null

    /** Writes the same content as compact() to [path] as a backup (generation 0). */
    fun writeBackup(path: String): Boolean {
        if (!isOpen || readOnly || fs.exists(path)) return false
        if (fs.append(path, snapshot(0).first)) return true
        fs.remove(path)
        return false
    }

    /** A new random copy ID, written by a compaction into a new generation ("Reset sync identity"). */
    fun resetCopyId(): Boolean {
        if (!writable) return false
        val old = copyId
        copyId = CopyId.random(random)
        if (compact()) return true
        copyId = old
        return false
    }

    companion object {
        const val FORMAT_VERSION = 1
        const val COMPACT_MIN_DEAD_BYTES = 1024L * 1024

        /** The winning entry per record ID of a complete snapshot (a backup), or null if it isn't one. */
        fun readSnapshot(data: ByteArray): List<Entry>? {
            var haveHeader = false
            val winners = LinkedHashMap<RecordId, Entry>()
            val r = scanEntries(data) { h, at ->
                if (h.type == TYPE_LOG_HEADER && at == 0) haveHeader = true
                if (h.type > 0x0F && !h.id.isZero) {
                    val old = winners[h.id]
                    if (old == null || wins(h.version, h.origin, old.version, old.origin)) {
                        winners[h.id] = EntryCodec.decode(data, at, at + h.size)!!
                    }
                }
            }
            val ok = haveHeader && r.complete && r.damaged == 0 && !r.tornTail && r.goodEnd == data.size.toLong()
            return if (ok) winners.values.toList() else null
        }
    }
}

internal class ScanResult(val goodEnd: Long, val damaged: Int, val tornTail: Boolean, val complete: Boolean)

/**
 * Walks entries, skipping damage byte by byte to the next valid entry
 * (docs/pim-record-format.md, "Entry layout"). An entry cut off by the end of
 * the file right after the last good one is a torn save, not damage.
 */
internal fun scanEntries(data: ByteArray, onEntry: (EntryHeader, Int) -> Unit): ScanResult {
    var pos = 0
    var goodEnd = 0
    var damaged = 0
    var crcBefore = 0L
    var inDamage = false
    var regionTorn = false
    var regionStart = 0
    var complete = false
    while (pos < data.size) {
        val (r, h) = EntryCodec.check(data, pos)
        if (r == DecodeResult.Ok && h != null) {
            inDamage = false
            if (h.type == TYPE_COMPACTION_COMPLETE) {
                val e = EntryCodec.decode(data, pos, pos + h.size)!!
                val sum = e.fields.lastOrNull { it.tag == 2 && it.value.size == 4 }
                if (sum != null && sum.value.u32(0) == crcBefore) complete = true
            }
            onEntry(h, pos) // meta entries too: their versions count toward the clock
            crcBefore = crc32(data, pos, pos + h.size, crcBefore)
            pos += h.size
            goodEnd = pos
            continue
        }
        if (!inDamage) {
            inDamage = true
            regionStart = pos
            regionTorn = pos == goodEnd && r == DecodeResult.Truncated
            damaged++
        }
        var next = pos + 1
        while (next < data.size && data.u8(next) != ENTRY_MAGIC0) next++
        crcBefore = crc32(data, pos, next, crcBefore)
        pos = next
    }
    var torn = false
    if (inDamage && regionTorn && regionStart == goodEnd) {
        torn = true
        damaged--
    }
    return ScanResult(goodEnd.toLong(), damaged, torn, complete)
}
