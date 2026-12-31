package org.crosspda.hub.store

// The bytes of attachments (pim-projects design D8), beside the store's log:
// `<store>/files/<id>-<h8>.<ext>`, `files/deleted/` for files whose item was
// deleted, `files/stray/` for bytes the store has no record for, and `open/`
// for the copies the system opens. Files are streamed,
// never read whole, because there is no size limit.

/** Bytes read in order. [read] gives the count read, [END] at the end, or [FAILED]. */
interface ByteSource {
    fun read(buffer: ByteArray, from: Int, count: Int): Int
    fun close()

    companion object {
        const val END = -1
        const val FAILED = -2
    }
}

/** A new file being written; [finish] makes it durable and closes it, [abandon] closes and removes it. */
interface ByteSink {
    fun write(buffer: ByteArray, from: Int, count: Int): Boolean
    fun finish(): Boolean
    fun abandon()
}

/** The file access the attachment store needs, streamed (unlike [StoreFiles], which reads whole files). */
interface BlobFiles {
    fun makeDirs(dir: String): Boolean
    /** Plain file names in [dir], or null if it can't be listed. */
    fun list(dir: String): List<String>?
    fun exists(path: String): Boolean
    fun size(path: String): Long?
    fun openRead(path: String): ByteSource?
    /** A new file at [path], replacing any there. The callers write under names nothing else uses (a `.part` name, `open/`). */
    fun create(path: String): ByteSink?
    /** Moves [from] to [to], replacing [to]. */
    fun move(from: String, to: String): Boolean
    fun remove(path: String): Boolean
}

/** What the store holds for a file item's ID, for [AttachmentFiles.tidy]. */
sealed class FileRecord {
    /** A live file item (in the trash or not) with these fields. */
    data class Live(val info: FileInfo) : FileRecord()
    /** A deletion marker: the bytes are kept in `deleted/` until it is removed. */
    data object Deleted : FileRecord()
    /** Nothing, or a record that isn't a readable file item: the bytes are kept aside in `stray/`, never deleted. */
    data object None : FileRecord()
}

/** How [PimStore] holds [id], for [AttachmentFiles.tidy]. */
fun PimStore.fileRecord(id: RecordId): FileRecord {
    val e = log.find(id)?.entry ?: return FileRecord.None
    if (e.isDeleted) return if (e.type == TYPE_ITEM) FileRecord.Deleted else FileRecord.None
    return item(id)?.let(::fileInfo)?.let { FileRecord.Live(it) } ?: FileRecord.None
}

class AttachmentFiles(private val fs: BlobFiles, storeDir: String, private val random: RandomSource) {
    val filesDir = "$storeDir/files"
    val deletedDir = "$filesDir/deleted"
    val strayDir = "$filesDir/stray"
    val openDir = "$storeDir/open"

    sealed class CopyResult {
        /** Copied to [part] (in `files/`), with its size and SHA-256; pass it to [keep] or [discard]. */
        class Copied(val part: String, val size: Long, val sha256: ByteArray) : CopyResult()
        data object Cancelled : CopyResult()
        data object Failed : CopyResult()
    }

    /** One byte file found by [list]. */
    data class Stored(val id: RecordId, val hashPrefix: String, val name: String, val deleted: Boolean)

    /**
     * Copies [source] into `files/` under a temporary name, hashing it on
     * the way; [progress] gets the bytes copied so far after each block, and
     * [cancelled] is asked before each block. Closes [source]. Nothing is
     * left behind unless it returns [CopyResult.Copied].
     */
    fun copyIn(source: ByteSource, progress: (Long) -> Unit = {}, cancelled: () -> Boolean = { false }): CopyResult {
        try {
            if (!fs.makeDirs(filesDir)) return CopyResult.Failed
            val part = "$filesDir/${random.bytes(8).toHex()}$PART"
            val sink = fs.create(part) ?: return CopyResult.Failed
            val result = try {
                copyInto(source, sink, progress, cancelled)
            } catch (t: Throwable) {
                // progress or cancelled threw: nothing is left behind.
                sink.abandon()
                throw t
            }
            if (result == null) return CopyResult.Cancelled
            val (total, hash) = result
            if (total < 0 || !sink.finish()) {
                if (total < 0) sink.abandon() else fs.remove(part)
                return CopyResult.Failed
            }
            return CopyResult.Copied(part, total, hash)
        } finally {
            source.close()
        }
    }

    /** Copies and hashes; null when cancelled (the sink abandoned), a negative total when a read or write failed. */
    private fun copyInto(source: ByteSource, sink: ByteSink, progress: (Long) -> Unit, cancelled: () -> Boolean): Pair<Long, ByteArray>? {
        val hash = Sha256()
        val buffer = ByteArray(BLOCK)
        var total = 0L
        while (true) {
            if (cancelled()) {
                sink.abandon()
                return null
            }
            val n = source.read(buffer, 0, buffer.size)
            if (n == ByteSource.END) break
            if (n < 0 || !sink.write(buffer, 0, n)) return -1L to ByteArray(0)
            hash.update(buffer, 0, n)
            total += n
            progress(total)
        }
        return total to hash.digest()
    }

    /** Gives copied bytes their place as file item [id] named [fileName] (its original name, for the extension). */
    fun keep(copied: CopyResult.Copied, id: RecordId, fileName: String): Boolean =
        fs.move(copied.part, "$filesDir/${nameFor(id, copied.sha256, fileName)}")

    fun discard(copied: CopyResult.Copied) {
        fs.remove(copied.part)
    }

    /** The bytes of file item [id] are here. */
    fun has(id: RecordId, info: FileInfo): Boolean = fs.exists(pathOf(id, info))

    fun openRead(id: RecordId, info: FileInfo): ByteSource? = fs.openRead(pathOf(id, info))

    /** Moves the bytes of deleted file item [id] to `deleted/`; true if there were none. */
    fun delete(id: RecordId, info: FileInfo): Boolean {
        val path = pathOf(id, info)
        if (!fs.exists(path)) return true
        return fs.makeDirs(deletedDir) && fs.move(path, "$deletedDir/${nameFor(id, info.sha256, info.name)}")
    }

    /** Moves the bytes of file item [id] back from `deleted/` (the item was brought back); true if there were none. */
    fun bringBack(id: RecordId, info: FileInfo): Boolean {
        val from = "$deletedDir/${nameFor(id, info.sha256, info.name)}"
        if (!fs.exists(from)) return true
        return fs.move(from, pathOf(id, info))
    }

    /** Every byte file in `files/` and `deleted/` (not `stray/`), by ID then name. Other names are left out. */
    fun list(): List<Stored> {
        val out = ArrayList<Stored>()
        for ((dir, deleted) in listOf(filesDir to false, deletedDir to true)) {
            for (name in fs.list(dir).orEmpty()) parse(name)?.let { (id, h8) -> out += Stored(id, h8, name, deleted) }
        }
        return out.sortedWith(compareBy<Stored>({ it.id }, { it.name }))
    }

    /**
     * [tidy] after [store] was opened with [opened]: only after a clean open
     * of a writable store, since a damaged or unreadable log may be missing
     * records whose bytes are still wanted. Null when skipped.
     */
    fun tidyAfterOpen(store: PimStore, opened: PimStore.OpenResult): Int? {
        val r = opened.log
        val clean = (r.status == Log.OpenStatus.Ok || r.status == Log.OpenStatus.Created) && r.damagedRegions == 0 && !r.tornTail &&
            r.damagedCopies.isEmpty() && !r.savesRefused && opened.damagedFields == 0 && !opened.restoreUnfinished && store.writable
        return if (clean) tidy(store::fileRecord) else null
    }

    /**
     * At start (D8): partial copies and the `open/` copies are removed; bytes
     * of a live item stay (or come back from `deleted/`); bytes of a deleted
     * item move to `deleted/` and stay there while its marker does; bytes of
     * a live item with another hash are removed. Bytes with no readable
     * record are never deleted: they move to `stray/`, where the user can
     * find them. Returns the number of files removed or moved; names not made
     * by this store are left alone. Call through [tidyAfterOpen].
     */
    fun tidy(record: (RecordId) -> FileRecord): Int {
        var n = 0
        fun stray(path: String, name: String) {
            if (fs.makeDirs(strayDir) && fs.move(path, "$strayDir/$name")) n++
        }
        for (name in fs.list(filesDir).orEmpty()) {
            val path = "$filesDir/$name"
            if (PART_NAME.matches(name)) {
                if (fs.remove(path)) n++
                continue
            }
            val (id, h8) = parse(name) ?: continue
            when (val r = record(id)) {
                is FileRecord.Live -> if (r.info.sha256.toHex().take(8) != h8) {
                    if (fs.remove(path)) n++
                } else if (name != nameFor(id, r.info.sha256, r.info.name) && fs.move(path, pathOf(id, r.info))) {
                    n++
                }
                FileRecord.Deleted -> if (fs.makeDirs(deletedDir) && fs.move(path, "$deletedDir/$name")) n++
                FileRecord.None -> stray(path, name)
            }
        }
        for (name in fs.list(deletedDir).orEmpty()) {
            val (id, h8) = parse(name) ?: continue
            val path = "$deletedDir/$name"
            when (val r = record(id)) {
                is FileRecord.Live -> if (r.info.sha256.toHex().take(8) == h8) {
                    if (fs.move(path, pathOf(id, r.info))) n++
                } else if (fs.remove(path)) {
                    n++
                }
                FileRecord.Deleted -> {}
                // The marker is gone: removed at compaction, or lost with a damaged log. Kept aside, not deleted.
                FileRecord.None -> stray(path, name)
            }
        }
        for (name in fs.list(openDir).orEmpty()) if (fs.remove("$openDir/$name")) n++
        return n
    }

    /**
     * Copies the bytes of file item [id] to `open/` under its original name
     * (made safe for a file name), for the system to open, so editing the
     * copy can't change the stored bytes. Returns the copy's path, or null.
     */
    fun copyToOpen(id: RecordId, info: FileInfo): String? {
        val source = openRead(id, info) ?: return null
        try {
            if (!fs.makeDirs(openDir)) return null
            val path = "$openDir/${safeName(info.name)}"
            val sink = fs.create(path) ?: return null
            val buffer = ByteArray(BLOCK)
            while (true) {
                val n = source.read(buffer, 0, buffer.size)
                if (n == ByteSource.END) break
                if (n < 0 || !sink.write(buffer, 0, n)) {
                    sink.abandon()
                    return null
                }
            }
            return if (sink.finish()) path else null
        } finally {
            source.close()
        }
    }

    private fun pathOf(id: RecordId, info: FileInfo) = "$filesDir/${nameFor(id, info.sha256, info.name)}"

    companion object {
        private const val PART = ".part"
        /** [copyIn]'s temporary names: 16 hex digits and `.part`. */
        private val PART_NAME = Regex("""[0-9a-f]{16}\.part""")
        private const val BLOCK = 64 * 1024

        /** `<id>-<h8>.<ext>`: the ID, the hash's first 8 hex digits and the lower-case extension when it is 1-8 ASCII letters or digits. */
        fun nameFor(id: RecordId, sha256: ByteArray, fileName: String): String {
            val dot = fileName.lastIndexOf('.')
            val ext = if (dot > 0) fileName.substring(dot + 1).lowercase() else ""
            val keepExt = ext.length in 1..8 && ext.all { it in 'a'..'z' || it in '0'..'9' }
            return "${id.bytes().toHex()}-${sha256.toHex().take(8)}" + if (keepExt) ".$ext" else ""
        }

        private val NAME = Regex("""([0-9a-f]{32})-([0-9a-f]{8})(\.[a-z0-9]{1,8})?""")

        internal fun parse(name: String): Pair<RecordId, String>? {
            val m = NAME.matchEntire(name) ?: return null
            return RecordId(hexToBytes(m.groupValues[1])!!) to m.groupValues[2]
        }

        /** [name] with path separators, characters Windows refuses and control characters replaced, and no trailing dots or spaces. */
        internal fun safeName(name: String): String {
            val cleaned = name.map { c -> if (c < ' ' || c in "/\\:*?\"<>|") '_' else c }.joinToString("").trimEnd('.', ' ')
            return cleaned.ifEmpty { "file" }
        }
    }
}

/** An in-memory [BlobFiles], for tests. Each file is kept as a list of blocks, so large ones don't need one array. */
class MemoryBlobFiles : BlobFiles {
    val files = LinkedHashMap<String, List<ByteArray>>()
    private val dirs = HashSet<String>()
    /** Paths whose next write fails (tests). */
    val failWrites = HashSet<String>()

    override fun makeDirs(dir: String): Boolean {
        var d = dir.trimEnd('/')
        while (d.isNotEmpty() && dirs.add(d)) d = d.substringBeforeLast('/', "")
        return true
    }

    override fun list(dir: String): List<String>? {
        val d = dir.trimEnd('/')
        if (d !in dirs) return null
        val prefix = "$d/"
        return files.keys.filter { it.startsWith(prefix) && '/' !in it.substring(prefix.length) }.map { it.substring(prefix.length) }
    }

    override fun exists(path: String) = path in files
    override fun size(path: String) = files[path]?.sumOf { it.size.toLong() }

    fun bytes(path: String): ByteArray? = files[path]?.let { blocks ->
        val out = ByteArray(blocks.sumOf { it.size })
        var at = 0
        for (b in blocks) {
            b.copyInto(out, at)
            at += b.size
        }
        out
    }

    fun put(path: String, data: ByteArray) {
        makeDirs(path.substringBeforeLast('/'))
        files[path] = listOf(data.copyOf())
    }

    override fun openRead(path: String): ByteSource? {
        val blocks = files[path] ?: return null
        return object : ByteSource {
            var block = 0
            var at = 0
            override fun read(buffer: ByteArray, from: Int, count: Int): Int {
                while (block < blocks.size && at == blocks[block].size) {
                    block++
                    at = 0
                }
                if (block == blocks.size) return ByteSource.END
                val n = minOf(count, blocks[block].size - at)
                blocks[block].copyInto(buffer, from, at, at + n)
                at += n
                return n
            }

            override fun close() {}
        }
    }

    override fun create(path: String): ByteSink? {
        if (path.substringBeforeLast('/') !in dirs) return null
        val blocks = ArrayList<ByteArray>()
        return object : ByteSink {
            override fun write(buffer: ByteArray, from: Int, count: Int): Boolean {
                if (failWrites.remove(path)) return false
                blocks += buffer.copyOfRange(from, from + count)
                return true
            }

            override fun finish(): Boolean {
                files[path] = blocks
                return true
            }

            override fun abandon() {
                files.remove(path)
            }
        }
    }

    override fun move(from: String, to: String): Boolean {
        val f = files.remove(from) ?: return false
        if (to.substringBeforeLast('/') !in dirs) {
            files[from] = f
            return false
        }
        files[to] = f
        return true
    }

    override fun remove(path: String) = files.remove(path) != null
}

/** A [ByteSource] over [data]. */
fun byteSourceOf(data: ByteArray): ByteSource = object : ByteSource {
    var at = 0
    override fun read(buffer: ByteArray, from: Int, count: Int): Int {
        if (at == data.size) return ByteSource.END
        val n = minOf(count, data.size - at)
        data.copyInto(buffer, from, at, at + n)
        at += n
        return n
    }

    override fun close() {}
}
