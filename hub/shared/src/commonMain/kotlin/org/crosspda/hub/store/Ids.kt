package org.crosspda.hub.store

/** A 16-byte record ID; all zeros means "none" (docs/pim-record-format.md). */
class RecordId(bytes: ByteArray) : Comparable<RecordId> {
    private val b: ByteArray = bytes.copyOf()

    init {
        require(b.size == 16) { "a record ID is 16 bytes" }
    }

    fun bytes(): ByteArray = b.copyOf()
    internal fun copyInto(dest: ByteArray, at: Int) {
        b.copyInto(dest, at)
    }

    val isZero: Boolean get() = b.all { it.toInt() == 0 }

    /** Settings records: bytes 0-14 zero, byte 15 the area. */
    val settingsArea: Int? get() = if ((0 until 15).all { b[it].toInt() == 0 }) b[15].toInt() and 0xFF else null

    override fun compareTo(other: RecordId): Int = compareBytes(b, other.b)
    override fun equals(other: Any?): Boolean = other is RecordId && b.contentEquals(other.b)
    override fun hashCode(): Int = b.contentHashCode()
    override fun toString(): String = b.toHex()

    companion object {
        val ZERO = RecordId(ByteArray(16))
        fun parse(hex: String): RecordId? = hexToBytes(hex)?.takeIf { it.size == 16 }?.let { RecordId(it) }
        fun of(data: ByteArray, at: Int) = RecordId(data.copyOfRange(at, at + 16))
        fun settings(area: Int) = RecordId(ByteArray(16).also { it[15] = area.toByte() })
        fun random(random: RandomSource): RecordId {
            while (true) {
                val b = random.bytes(16)
                if (b.any { it.toInt() != 0 }) return RecordId(b)
            }
        }
    }
}

/**
 * An 8-byte copy ID. Kept as the bytes read big-endian, so comparing [value]
 * unsigned compares the bytes as unsigned bytes, as the format orders origins.
 */
data class CopyId(val value: Long) : Comparable<CopyId> {
    fun bytes(): ByteArray = ByteArray(8) { (value ushr (56 - 8 * it)).toByte() }
    val isZero: Boolean get() = value == 0L
    override fun compareTo(other: CopyId): Int = value.toULong().compareTo(other.value.toULong())
    override fun toString(): String = bytes().toHex()

    companion object {
        val ZERO = CopyId(0)
        fun of(data: ByteArray, at: Int): CopyId {
            var v = 0L
            for (i in 0 until 8) v = (v shl 8) or (data[at + i].toLong() and 0xFF)
            return CopyId(v)
        }
        fun parse(hex: String): CopyId? = hexToBytes(hex)?.takeIf { it.size == 8 }?.let { of(it, 0) }
        fun random(random: RandomSource): CopyId {
            while (true) {
                val id = of(random.bytes(8), 0)
                if (!id.isZero) return id
            }
        }
    }
}

fun interface RandomSource {
    fun bytes(n: Int): ByteArray
}

fun interface WallClock {
    /** Milliseconds since 1970 UTC, or 0 while the time is not known. */
    fun nowMs(): Long
}

/**
 * Hybrid-clock versions (design D17; `lib/PimStore` VersionClock): 48 bits of
 * milliseconds and a 16-bit counter, each higher than every one issued or
 * observed before.
 */
class VersionClock(private val clock: WallClock) {
    var last: Long = 0
        private set

    /** Raises the floor; versions at the very top of the range are ignored. */
    fun observe(version: Long) {
        if ((version ushr 16) >= MAX_TIME_MS) return
        if (versionCompare(version, last) > 0) last = version
    }

    fun next(): Long {
        var now = clock.nowMs().coerceAtLeast(0)
        if (now >= MAX_TIME_MS) now = MAX_TIME_MS - 1
        last = if (now > (last ushr 16)) now shl 16 else last + 1
        return last
    }

    companion object {
        const val MAX_TIME_MS = (1L shl 48) - 1
        fun timeOf(version: Long): Long = version ushr 16
    }
}
