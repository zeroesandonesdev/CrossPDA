package org.crosspda.hub.sync

import org.crosspda.hub.store.ByteWriter
import org.crosspda.hub.store.CopyId
import org.crosspda.hub.store.Entry
import org.crosspda.hub.store.EntryCodec
import org.crosspda.hub.store.KnowledgeVector
import org.crosspda.hub.store.RecordId

// Session messages and framing (docs/pim-sync-protocol.md, "Framing",
// "Common encodings" and "Messages"). Pairing messages come with group 8.

const val PROTOCOL_VERSION = 1
const val FORMAT_VERSION = 1
const val ROLE_DEVICE = 1
const val ROLE_HUB = 2

const val ABORT_BUSY = 1
const val ABORT_PROTOCOL_VERSION = 2
const val ABORT_FORMAT_VERSION = 3
const val ABORT_LOOKS_COPIED = 4
const val ABORT_NOT_PAIRED = 5
const val ABORT_CANT_STORE = 6
const val ABORT_CANCELLED = 7
const val ABORT_PROTOCOL_ERROR = 8
const val ABORT_CLOCK_AHEAD_CODE = 9

const val FRAME_MIN = 5
const val FRAME_MAX = 1_048_587
const val BATCH_MAX_ENTRIES = 32
const val BATCH_MAX_BYTES = 65_536
const val ID_LIST_CHUNK = 4_096

/** The settings areas version 1 syncs (design D13). */
val SYNCED_AREAS = listOf(1, 13)

class ProtocolError(message: String) : Exception(message)

sealed class Msg {
    data class Hello(
        val protocol: Int,
        val format: Int,
        val copyId: CopyId,
        val pairingId: RecordId,
        val time: Long,
        val role: Int,
        val areas: List<Int>,
        val vector: KnowledgeVector,
        val flags: Int = 0,
    ) : Msg()

    class Batch(val sequence: Long, val entries: List<Entry>) : Msg()
    data class Ack(val sequence: Long) : Msg()
    data object Keepalive : Msg()
    data class End(val vector: KnowledgeVector) : Msg()
    class IdList(val chunk: Long, val last: Boolean, val ids: List<RecordId>) : Msg()
    data class Done(
        val vector: KnowledgeVector,
        val merged: Long = 0,
        val sent: Long = 0,
        val conflicts: Long = 0,
        val restored: Long = 0,
        val flags: Int = 0,
    ) : Msg()

    data class Abort(val code: Int, val reason: String = "") : Msg()

    companion object {
        const val HELLO = 0x01
        const val BATCH = 0x02
        const val ACK = 0x03
        const val KEEPALIVE = 0x04
        const val END = 0x05
        const val ID_LIST = 0x06
        const val DONE = 0x07
        const val ABORT = 0x08
    }
}

/** Little-endian writer for message payloads. */
private class Out {
    private val w = ByteWriter()
    fun u8(v: Int) = w.byte(v)
    fun uint(v: Long, n: Int) = w.uint(v, n)
    fun bytes(x: ByteArray) = w.bytes(x)
    fun text(s: String) {
        val t = s.encodeToByteArray()
        uint(t.size.toLong(), 2); bytes(t)
    }
    fun vector(v: KnowledgeVector) = bytes(v.encode())
    fun toByteArray() = w.toByteArray()
}

/** Reader over one message payload; a payload shorter than its fields is a protocol error. */
private class In(private val d: ByteArray, private var p: Int, private val end: Int) {
    fun need(n: Int) { if (end - p < n) throw ProtocolError("payload too short") }
    fun u8(): Int { need(1); return d[p++].toInt() and 0xFF }
    fun uint(n: Int): Long {
        need(n)
        var v = 0L
        for (i in 0 until n) v = v or ((d[p + i].toLong() and 0xFF) shl (8 * i))
        p += n
        return v
    }
    fun bytes(n: Int): ByteArray { need(n); return d.copyOfRange(p, p + n).also { p += n } }
    fun text(): String = bytes(uint(2).toInt()).decodeToString()
    fun vector(): KnowledgeVector {
        val n = uint(2).toInt()
        if (n > KnowledgeVector.MAX_ENTRIES) throw ProtocolError("vector too long")
        p -= 2
        return KnowledgeVector.decode(bytes(2 + n * 16)) ?: throw ProtocolError("bad vector")
    }
    fun areas(): List<Int> {
        val n = u8()
        val a = List(n) { u8() }
        if (a.zipWithNext().any { it.first >= it.second }) throw ProtocolError("areas not ascending")
        return a
    }
    val pos get() = p
    fun skipTo(x: Int) { p = x }
}

object Frames {
    fun encode(m: Msg): ByteArray {
        val o = Out()
        val type = when (m) {
            is Msg.Hello -> {
                o.uint(m.protocol.toLong(), 2); o.uint(m.format.toLong(), 2)
                o.bytes(m.copyId.bytes()); o.bytes(m.pairingId.bytes())
                o.uint(m.time, 8); o.u8(m.role); o.u8(m.flags)
                o.u8(m.areas.size); m.areas.sorted().forEach { o.u8(it) }
                o.vector(m.vector)
                Msg.HELLO
            }
            is Msg.Batch -> {
                o.uint(m.sequence, 4); o.uint(m.entries.size.toLong(), 2)
                m.entries.forEach { o.bytes(it.encode()) }
                Msg.BATCH
            }
            is Msg.Ack -> { o.uint(m.sequence, 4); Msg.ACK }
            Msg.Keepalive -> Msg.KEEPALIVE
            is Msg.End -> { o.vector(m.vector); Msg.END }
            is Msg.IdList -> {
                o.uint(m.chunk, 4); o.u8(if (m.last) 1 else 0); o.uint(m.ids.size.toLong(), 4)
                m.ids.forEach { o.bytes(it.bytes()) }
                Msg.ID_LIST
            }
            is Msg.Done -> {
                o.vector(m.vector); o.u8(m.flags)
                o.uint(m.merged, 4); o.uint(m.sent, 4); o.uint(m.conflicts, 4); o.uint(m.restored, 4)
                Msg.DONE
            }
            is Msg.Abort -> { o.u8(m.code); o.text(m.reason); Msg.ABORT }
        }
        val payload = o.toByteArray()
        val len = 5 + payload.size
        if (len > FRAME_MAX) throw ProtocolError("message too large")
        return byteArrayOf(len.toByte(), (len ushr 8).toByte(), (len ushr 16).toByte(), (len ushr 24).toByte(), type.toByte()) + payload
    }

    /** Decodes one whole frame (length prefix included). */
    fun decode(f: ByteArray): Msg {
        if (f.size < FRAME_MIN) throw ProtocolError("short frame")
        val len = In(f, 0, 4).uint(4)
        if (len != f.size.toLong() || len < FRAME_MIN || len > FRAME_MAX) throw ProtocolError("bad length")
        val r = In(f, 5, f.size)
        return when (f[4].toInt() and 0xFF) {
            Msg.HELLO -> {
                val protocol = r.uint(2).toInt()
                val format = r.uint(2).toInt()
                val copy = CopyId.of(r.bytes(8), 0)
                val pid = RecordId(r.bytes(16))
                val time = r.uint(8)
                val role = r.u8()
                val flags = r.u8()
                Msg.Hello(protocol, format, copy, pid, time, role, r.areas(), r.vector(), flags)
            }
            Msg.BATCH -> {
                val seq = r.uint(4)
                val n = r.uint(2).toInt()
                val entries = ArrayList<Entry>(n)
                repeat(n) {
                    val at = r.pos
                    r.need(6)
                    val size = In(f, at + 2, f.size).uint(4)
                    if (size < 44 || size > f.size - at) throw ProtocolError("bad entry length")
                    entries += EntryCodec.decode(f, at, at + size.toInt()) ?: throw ProtocolError("damaged entry")
                    r.skipTo(at + size.toInt())
                }
                Msg.Batch(seq, entries)
            }
            Msg.ACK -> Msg.Ack(r.uint(4))
            Msg.KEEPALIVE -> Msg.Keepalive
            Msg.END -> Msg.End(r.vector())
            Msg.ID_LIST -> {
                val chunk = r.uint(4)
                val last = r.u8() == 1
                val n = r.uint(4)
                if (n > ID_LIST_CHUNK) throw ProtocolError("ID list chunk too long")
                Msg.IdList(chunk, last, List(n.toInt()) { RecordId(r.bytes(16)) })
            }
            Msg.DONE -> {
                val v = r.vector()
                val flags = r.u8()
                Msg.Done(v, r.uint(4), r.uint(4), r.uint(4), r.uint(4), flags)
            }
            Msg.ABORT -> Msg.Abort(r.u8(), r.text())
            else -> throw ProtocolError("unknown message type")
        }
    }
}

/** Splits a byte stream into frames. */
class FrameReader {
    private var buf = ByteArray(0)

    /** Adds received bytes and returns every complete frame; throws on a bad length. */
    fun feed(data: ByteArray): List<ByteArray> {
        buf += data
        val out = ArrayList<ByteArray>()
        while (buf.size >= 4) {
            val len = (buf[0].toLong() and 0xFF) or ((buf[1].toLong() and 0xFF) shl 8) or
                ((buf[2].toLong() and 0xFF) shl 16) or ((buf[3].toLong() and 0xFF) shl 24)
            if (len < FRAME_MIN || len > FRAME_MAX) throw ProtocolError("bad length")
            if (buf.size < len) break
            out += buf.copyOfRange(0, len.toInt())
            buf = buf.copyOfRange(len.toInt(), buf.size)
        }
        return out
    }
}

/** Splits entries into batches: at most 32 entries and 65,536 bytes; a bigger entry goes alone. */
fun batchesOf(entries: List<Entry>): List<List<Entry>> {
    val out = ArrayList<List<Entry>>()
    var cur = ArrayList<Entry>()
    var bytes = 0L
    for (e in entries) {
        val size = EntryCodec.encodedSize(e)
        if (cur.isNotEmpty() && (cur.size == BATCH_MAX_ENTRIES || bytes + size > BATCH_MAX_BYTES)) {
            out += cur; cur = ArrayList(); bytes = 0
        }
        cur += e
        bytes += size
    }
    if (cur.isNotEmpty()) out += cur
    return out
}
