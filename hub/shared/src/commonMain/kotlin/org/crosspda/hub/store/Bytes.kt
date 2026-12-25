package org.crosspda.hub.store

// Little-endian helpers and IEEE CRC32 (docs/pim-record-format.md).

internal fun ByteArray.u8(at: Int): Int = this[at].toInt() and 0xFF

internal fun ByteArray.u16(at: Int): Int = u8(at) or (u8(at + 1) shl 8)

internal fun ByteArray.u32(at: Int): Long = (u16(at).toLong()) or (u16(at + 2).toLong() shl 16)

internal fun ByteArray.u64(at: Int): Long = u32(at) or (u32(at + 4) shl 32)

/** Reads `width` bytes (1..8) little-endian. */
internal fun ByteArray.uintLe(at: Int, width: Int): Long {
    var v = 0L
    for (i in 0 until width) v = v or ((this[at + i].toLong() and 0xFF) shl (8 * i))
    return v
}

internal class ByteWriter(initial: Int = 64) {
    private var buf = ByteArray(initial)
    var size = 0
        private set

    private fun ensure(extra: Int) {
        if (size + extra <= buf.size) return
        var n = buf.size * 2
        while (n < size + extra) n *= 2
        buf = buf.copyOf(n)
    }

    fun byte(v: Int) {
        ensure(1)
        buf[size++] = v.toByte()
    }

    fun uint(v: Long, width: Int) {
        ensure(width)
        for (i in 0 until width) buf[size++] = (v ushr (8 * i)).toByte()
    }

    fun u16(v: Int) = uint(v.toLong(), 2)
    fun u32(v: Long) = uint(v, 4)
    fun u64(v: Long) = uint(v, 8)

    fun bytes(b: ByteArray, from: Int = 0, to: Int = b.size) {
        ensure(to - from)
        b.copyInto(buf, size, from, to)
        size += to - from
    }

    fun toByteArray(): ByteArray = buf.copyOf(size)
}

internal fun uintBytes(v: Long, width: Int): ByteArray = ByteArray(width) { (v ushr (8 * it)).toByte() }

private const val HEX = "0123456789abcdef"

fun ByteArray.toHex(): String {
    val sb = StringBuilder(size * 2)
    for (b in this) {
        val v = b.toInt() and 0xFF
        sb.append(HEX[v shr 4]).append(HEX[v and 0x0F])
    }
    return sb.toString()
}

/** Parses lowercase or uppercase hex; null if malformed. */
fun hexToBytes(text: String): ByteArray? {
    if (text.length % 2 != 0) return null
    val out = ByteArray(text.length / 2)
    for (i in out.indices) {
        val hi = text[2 * i].digitToIntOrNull(16) ?: return null
        val lo = text[2 * i + 1].digitToIntOrNull(16) ?: return null
        out[i] = ((hi shl 4) or lo).toByte()
    }
    return out
}

/** Unsigned byte-wise comparison, then length. */
fun compareBytes(a: ByteArray, b: ByteArray): Int {
    val n = minOf(a.size, b.size)
    for (i in 0 until n) {
        val d = (a[i].toInt() and 0xFF) - (b[i].toInt() and 0xFF)
        if (d != 0) return d
    }
    return a.size - b.size
}

private val CRC_TABLE = IntArray(256) { n ->
    var c = n
    repeat(8) { c = if (c and 1 != 0) (c ushr 1) xor 0xEDB88320.toInt() else c ushr 1 }
    c
}

/** IEEE CRC32; pass a previous result as [crc] to continue over more data. */
fun crc32(data: ByteArray, from: Int = 0, to: Int = data.size, crc: Long = 0): Long {
    var c = crc.toInt().inv()
    for (i in from until to) c = CRC_TABLE[(c xor data[i].toInt()) and 0xFF] xor (c ushr 8)
    return c.inv().toLong() and 0xFFFFFFFFL
}

/** Unsigned comparison of versions (u64 in the format). */
internal fun versionCompare(a: Long, b: Long): Int = a.toULong().compareTo(b.toULong())
