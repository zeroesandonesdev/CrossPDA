package org.crosspda.hub.sync

import org.crosspda.hub.store.CopyId
import org.crosspda.hub.store.EntryCodec
import org.crosspda.hub.store.KnowledgeVector
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.arr
import org.crosspda.hub.store.fixtureJson
import org.crosspda.hub.store.num
import org.crosspda.hub.store.obj
import org.crosspda.hub.store.str
import kotlinx.serialization.json.boolean
import kotlinx.serialization.json.jsonPrimitive
import org.crosspda.hub.store.hexToBytes
import org.crosspda.hub.store.toHex
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith

/** The worked example in docs/pim-sync-protocol.md, byte for byte. */
class FramesTest {
    private val dev = CopyId.parse("1122334455667788")!!
    private val pid = RecordId.parse("a0a1a2a3a4a5a6a7a8a9aaabacadaeaf")!!
    private val version = 0x01A2A7EC22000002L

    @Test
    fun workedExampleHelloBatchAck() {
        val hello = Msg.Hello(1, 1, dev, pid, 0, ROLE_DEVICE, listOf(1, 13), KnowledgeVector(mapOf(dev to version)))
        val helloHex = "40000000" + "01" + "0100" + "0100" + "1122334455667788" + "a0a1a2a3a4a5a6a7a8a9aaabacadaeaf" +
            "0000000000000000" + "01" + "00" + "02010d" + "0100" + "1122334455667788" + "02000022eca7a201"
        assertEquals(helloHex, Frames.encode(hello).toHex())
        assertEquals(hello, Frames.decode(hexToBytes(helloHex)!!))

        val entryHex = "d73a" + "37000000" + "11" + "00" + "0f1e2d3c4b5a69788796a5b4c3d2e1f0" + "1122334455667788" +
            "02000022eca7a201" + "010005000000" + "46656e6365" + "e69ad4a1"
        val entry = EntryCodec.decode(hexToBytes(entryHex)!!)!!
        val batchHex = "42000000" + "02" + "01000000" + "0100" + entryHex
        assertEquals(batchHex, Frames.encode(Msg.Batch(1, listOf(entry))).toHex())
        val back = Frames.decode(hexToBytes(batchHex)!!) as Msg.Batch
        assertEquals(listOf(entry), back.entries)

        assertEquals("090000000301000000", Frames.encode(Msg.Ack(1)).toHex())
    }

    @Test
    fun everyMessageRoundTripsAndBadFramesAreRefused() {
        val v = KnowledgeVector(mapOf(dev to version))
        val msgs = listOf(
            Msg.Keepalive, Msg.End(v), Msg.Abort(ABORT_BUSY, "busy"), Msg.Done(v, 1, 2, 3, 4),
        )
        for (m in msgs) assertEquals(m, Frames.decode(Frames.encode(m)))
        val ids = Frames.decode(Frames.encode(Msg.IdList(3, true, listOf(pid)))) as Msg.IdList
        assertEquals(listOf(pid), ids.ids)
        // A reader splits a stream at any byte boundary.
        val stream = msgs.map { Frames.encode(it) }.reduce { a, b -> a + b }
        val r = FrameReader()
        val got = stream.toList().chunked(3).flatMap { r.feed(it.toByteArray()) }.map { Frames.decode(it) }
        assertEquals(msgs, got)
        assertFailsWith<ProtocolError> { FrameReader().feed(byteArrayOf(4, 0, 0, 0)) } // shorter than 5
        assertFailsWith<ProtocolError> { Frames.decode(byteArrayOf(5, 0, 0, 0, 0x0B)) } // unknown type
        assertFailsWith<ProtocolError> { Frames.decode(byteArrayOf(6, 0, 0, 0, 0x03, 1)) } // Ack payload too short
        // Bytes after the known fields are ignored.
        assertEquals(Msg.Ack(1), Frames.decode(hexToBytes("0a000000030100000077")!!))
    }

    @Test
    fun batchesRespectTheEntryAndByteLimits() {
        val entry = EntryCodec.decode(hexToBytes(
            "d73a37000000110" + "00f1e2d3c4b5a69788796a5b4c3d2e1f0112233445566778802000022eca7a20101000500000046656e6365e69ad4a1",
        )!!)!!
        assertEquals(listOf(32, 8), batchesOf(List(40) { entry }).map { it.size })
    }

    /** test/pim_fixtures/sync/frames.json, shared with the firmware's WireTest. */
    @Test
    fun waitingFramesMatchTheSharedFixtures() {
        val frames = fixtureJson("sync/frames.json")["frames"]!!.arr
        assertEquals(true, frames.size >= 5)
        for (f in frames.map { it.obj }) {
            val name = f["name"]!!.str
            val bytes = hexToBytes(f["hex"]!!.str)!!
            val expected = when (f["type"]!!.num.toInt()) {
                Msg.WAIT -> Msg.Wait
                Msg.GO -> Msg.Go
                Msg.KEEPALIVE -> Msg.Keepalive
                Msg.ABORT -> Msg.Abort(f["abort"]!!.num.toInt(), f["reason"]!!.str)
                else -> error("$name: no expected message")
            }
            assertEquals(expected, Frames.decode(bytes), name)
            if (f["encodes"]!!.jsonPrimitive.boolean) assertEquals(f["hex"]!!.str, Frames.encode(expected).toHex(), name)
        }
    }
}
