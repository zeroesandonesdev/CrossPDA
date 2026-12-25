package org.crosspda.hub.store

// The entry codec (docs/pim-record-format.md, "Entry layout"), shared by the
// store log, backups, the sync file and the wire format.

const val ENTRY_MAGIC0 = 0xD7
const val ENTRY_MAGIC1 = 0x3A
const val ENTRY_HEADER_SIZE = 40
const val ENTRY_MIN_SIZE = ENTRY_HEADER_SIZE + 4
const val ENTRY_MAX_SIZE = 1024 * 1024
const val FIELD_HEADER_SIZE = 6
const val FLAG_DELETED = 0x01

const val TYPE_LOG_HEADER = 0x01
const val TYPE_COMPACTION_COMPLETE = 0x02
const val TYPE_ITEM = 0x10
const val TYPE_NOTEBOOK = 0x11
const val TYPE_TAG = 0x12
const val TYPE_LINK = 0x13
const val TYPE_SETTINGS = 0x14

const val TAG_FIELD_STAMPS = 65520
const val TAG_DELETED_WITH = 65521
const val TAG_SWEPT_FOR = 65522

enum class DecodeResult { Ok, BadMagic, BadLength, Truncated, BadCrc, BadFields }

class Field(val tag: Int, val value: ByteArray) {
    override fun equals(other: Any?) = other is Field && tag == other.tag && value.contentEquals(other.value)
    override fun hashCode() = tag * 31 + value.contentHashCode()
    override fun toString() = "$tag=${value.toHex()}"
}

/** One decoded entry, with every field in file order (unknown ones kept). */
data class Entry(
    val type: Int,
    val flags: Int = 0,
    val id: RecordId = RecordId.ZERO,
    val origin: CopyId = CopyId.ZERO,
    val version: Long = 0,
    val fields: List<Field> = emptyList(),
) {
    val isDeleted: Boolean get() = flags and FLAG_DELETED != 0
    val isRecord: Boolean get() = type > 0x0F

    fun field(tag: Int): ByteArray? = fields.lastOrNull { it.tag == tag }?.value
    fun all(tag: Int): List<ByteArray> = fields.filter { it.tag == tag }.map { it.value }

    /** True if this entry wins over [other] for the same ID: higher version, then higher origin. */
    fun winsOver(other: Entry): Boolean = wins(version, origin, other.version, other.origin)

    fun encode(): ByteArray = EntryCodec.encode(this)
}

fun wins(aVersion: Long, aOrigin: CopyId, bVersion: Long, bOrigin: CopyId): Boolean {
    val c = versionCompare(aVersion, bVersion)
    return c > 0 || (c == 0 && aOrigin > bOrigin)
}

class EntryHeader(val size: Int, val type: Int, val flags: Int, val id: RecordId, val origin: CopyId, val version: Long)

object EntryCodec {
    fun encodedSize(entry: Entry): Long = ENTRY_MIN_SIZE.toLong() + entry.fields.sumOf { FIELD_HEADER_SIZE.toLong() + it.value.size }

    /** Throws if the entry would exceed the 1 MiB limit. */
    fun encode(entry: Entry): ByteArray {
        val size = encodedSize(entry)
        require(size <= ENTRY_MAX_SIZE) { "entry too large" }
        val w = ByteWriter(size.toInt())
        w.byte(ENTRY_MAGIC0)
        w.byte(ENTRY_MAGIC1)
        w.u32(size)
        w.byte(entry.type)
        w.byte(entry.flags)
        w.bytes(entry.id.bytes())
        w.bytes(entry.origin.bytes())
        w.u64(entry.version)
        for (f in entry.fields) {
            w.u16(f.tag)
            w.u32(f.value.size.toLong())
            w.bytes(f.value)
        }
        val body = w.toByteArray()
        w.u32(crc32(body))
        return w.toByteArray()
    }

    /**
     * Checks the entry starting at [at] (the data may run past it). Fewer bytes
     * than a header that could start an entry give Truncated.
     */
    fun check(data: ByteArray, at: Int, end: Int = data.size): Pair<DecodeResult, EntryHeader?> {
        val len = end - at
        if (len < 6) {
            val prefix = (len < 1 || data.u8(at) == ENTRY_MAGIC0) && (len < 2 || data.u8(at + 1) == ENTRY_MAGIC1)
            return (if (prefix) DecodeResult.Truncated else DecodeResult.BadMagic) to null
        }
        if (data.u8(at) != ENTRY_MAGIC0 || data.u8(at + 1) != ENTRY_MAGIC1) return DecodeResult.BadMagic to null
        val size = data.u32(at + 2)
        if (size < ENTRY_MIN_SIZE || size > ENTRY_MAX_SIZE) return DecodeResult.BadLength to null
        val n = size.toInt()
        if (len < n) return DecodeResult.Truncated to null
        if (crc32(data, at, at + n - 4) != data.u32(at + n - 4)) return DecodeResult.BadCrc to null
        var pos = at + ENTRY_HEADER_SIZE
        val fieldsEnd = at + n - 4
        while (pos != fieldsEnd) {
            if (fieldsEnd - pos < FIELD_HEADER_SIZE) return DecodeResult.BadFields to null
            val valueLen = data.u32(pos + 2)
            if (valueLen > fieldsEnd - pos - FIELD_HEADER_SIZE) return DecodeResult.BadFields to null
            pos += FIELD_HEADER_SIZE + valueLen.toInt()
        }
        return DecodeResult.Ok to EntryHeader(
            n, data.u8(at + 6), data.u8(at + 7), RecordId.of(data, at + 8), CopyId.of(data, at + 24), data.u64(at + 32),
        )
    }

    fun decode(data: ByteArray, at: Int = 0, end: Int = data.size): Entry? {
        val (result, h) = check(data, at, end)
        if (result != DecodeResult.Ok || h == null) return null
        val fields = ArrayList<Field>()
        var pos = at + ENTRY_HEADER_SIZE
        val fieldsEnd = at + h.size - 4
        while (pos < fieldsEnd) {
            val tag = data.u16(pos)
            val len = data.u32(pos + 2).toInt()
            fields += Field(tag, data.copyOfRange(pos + FIELD_HEADER_SIZE, pos + FIELD_HEADER_SIZE + len))
            pos += FIELD_HEADER_SIZE + len
        }
        return Entry(h.type, h.flags, h.id, h.origin, h.version, fields)
    }

    /** Decodes a whole buffer of back-to-back entries; null if any is bad or the bytes don't end on an entry. */
    fun decodeAll(data: ByteArray): List<Entry>? {
        val out = ArrayList<Entry>()
        var pos = 0
        while (pos < data.size) {
            val (r, h) = check(data, pos)
            if (r != DecodeResult.Ok || h == null) return null
            out += decode(data, pos, pos + h.size)!!
            pos += h.size
        }
        return out
    }
}

internal fun uintField(tag: Int, v: Long, width: Int) = Field(tag, uintBytes(v, width))
