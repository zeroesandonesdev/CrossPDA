package org.crosspda.hub.store

/**
 * What the store needs from a file system: whole-file reads (the desktop has
 * the RAM; design D2) and durable appends. Paths use '/'.
 */
interface StoreFiles {
    fun makeDirs(dir: String): Boolean
    /** Plain file names in [dir], or null if it can't be listed. */
    fun list(dir: String): List<String>?
    fun exists(path: String): Boolean
    fun size(path: String): Long?
    fun readAll(path: String): ByteArray?
    /** Appends and flushes to the disk before returning. Creates the file. */
    fun append(path: String, data: ByteArray): Boolean
    fun truncate(path: String, size: Long): Boolean
    fun remove(path: String): Boolean
    fun copy(from: String, to: String): Boolean
}

/** An in-memory file system, for tests. */
class MemoryFiles : StoreFiles {
    val files = LinkedHashMap<String, ByteArray>()
    private val dirs = HashSet<String>()

    override fun makeDirs(dir: String): Boolean {
        dirs += dir.trimEnd('/')
        return true
    }

    override fun list(dir: String): List<String>? {
        val prefix = dir.trimEnd('/') + "/"
        if (dir.trimEnd('/') !in dirs) return null
        return files.keys.filter { it.startsWith(prefix) && '/' !in it.substring(prefix.length) }.map { it.substring(prefix.length) }
    }

    override fun exists(path: String) = path in files
    override fun size(path: String) = files[path]?.size?.toLong()
    override fun readAll(path: String) = files[path]?.copyOf()
    override fun append(path: String, data: ByteArray): Boolean {
        files[path] = (files[path] ?: ByteArray(0)) + data
        return true
    }

    override fun truncate(path: String, size: Long): Boolean {
        val f = files[path] ?: return false
        files[path] = f.copyOf(size.toInt())
        return true
    }

    override fun remove(path: String) = files.remove(path) != null
    override fun copy(from: String, to: String): Boolean {
        files[to] = files[from]?.copyOf() ?: return false
        return true
    }
}

/** N from each `<prefix>-<N>.log` (N from 1, no leading zeros). */
internal fun generationsIn(names: List<String>, prefix: String): List<Long> = names.mapNotNull { name ->
    if (!name.startsWith("$prefix-") || !name.endsWith(".log")) return@mapNotNull null
    val digits = name.substring(prefix.length + 1, name.length - 4)
    if (digits.isEmpty() || digits[0] !in '1'..'9' || digits.any { it !in '0'..'9' } || digits.length > 10) return@mapNotNull null
    digits.toLong().takeIf { it <= 0xFFFFFFFFL }
}
