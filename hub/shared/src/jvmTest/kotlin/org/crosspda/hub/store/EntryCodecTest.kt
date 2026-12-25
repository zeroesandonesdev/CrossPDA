package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The entry and field layout rules of docs/pim-record-format.md. */
class EntryCodecTest {
    private val id = RecordId(ByteArray(16) { (it + 1).toByte() })
    private val sample = Entry(TYPE_ITEM, 0, id, DEV, 0x0123456789ABL, listOf(Field(1, "Hi".encodeToByteArray()), Field(60, byteArrayOf(9, 8, 7))))

    @Test
    fun layoutIsLittleEndianWithMagicLengthAndCrc() {
        val b = sample.encode()
        assertEquals(0xD7, b.u8(0))
        assertEquals(0x3A, b.u8(1))
        assertEquals(b.size.toLong(), b.u32(2))
        assertEquals(ENTRY_MIN_SIZE + 6 + 2 + 6 + 3, b.size)
        assertEquals(TYPE_ITEM, b.u8(6))
        assertContentEquals(id.bytes(), b.copyOfRange(8, 24))
        assertContentEquals(DEV.bytes(), b.copyOfRange(24, 32))
        assertEquals(0x0123456789ABL, b.u64(32))
        assertEquals(1, b.u16(40))
        assertEquals(2L, b.u32(42))
        assertEquals(crc32(b, 0, b.size - 4), b.u32(b.size - 4))
        assertEquals(sample, EntryCodec.decode(b))
    }

    @Test
    fun unknownFlagsAndFieldsAreKept() {
        val e = sample.copy(flags = 0x80, fields = sample.fields + Field(65000, byteArrayOf(1)))
        val back = assertNotNull(EntryCodec.decode(e.encode()))
        assertEquals(0x80, back.flags)
        assertEquals(e.fields, back.fields)
        assertContentEquals(e.encode(), back.encode())
    }

    @Test
    fun damageIsReportedByKind() {
        val b = sample.encode()
        assertEquals(DecodeResult.Truncated, EntryCodec.check(b, 0, b.size - 1).first)
        assertEquals(DecodeResult.Truncated, EntryCodec.check(byteArrayOf(0xD7.toByte()), 0).first)
        assertEquals(DecodeResult.BadMagic, EntryCodec.check(byteArrayOf(1, 2, 3, 4, 5, 6, 7), 0).first)
        val crc = b.copyOf().also { it[45] = (it[45] + 1).toByte() }
        assertEquals(DecodeResult.BadCrc, EntryCodec.check(crc, 0).first)
        val tooSmall = b.copyOf().also { it[2] = 10; it[3] = 0; it[4] = 0; it[5] = 0 }
        assertEquals(DecodeResult.BadLength, EntryCodec.check(tooSmall, 0).first)
        val tooBig = b.copyOf().also { it[2] = 1; it[3] = 0; it[4] = 0x10; it[5] = 0 }
        assertEquals(DecodeResult.BadLength, EntryCodec.check(tooBig, 0).first)
        // Fields that don't fill the entry exactly, with a matching CRC.
        val bad = b.copyOf()
        bad[42] = 3 // first field claims 3 bytes, not 2
        val fixed = bad.copyOf(bad.size - 4) + uintBytes(crc32(bad, 0, bad.size - 4), 4)
        assertEquals(DecodeResult.BadFields, EntryCodec.check(fixed, 0).first)
        assertNull(EntryCodec.decode(fixed))
    }

    @Test
    fun scanSkipsDamageAndSpotsATornTail() {
        val a = sample.encode()
        val c = sample.copy(version = sample.version + 1).encode()
        val damaged = a + byteArrayOf(1, 2, 3, 0xD7.toByte()) + c
        var seen = 0
        val r = scanEntries(damaged) { _, _ -> seen++ }
        assertEquals(2, seen)
        assertEquals(1, r.damaged)
        assertTrue(!r.tornTail)
        val torn = a + c.copyOf(c.size - 3)
        val t = scanEntries(torn) { _, _ -> }
        assertTrue(t.tornTail)
        assertEquals(0, t.damaged)
        assertEquals(a.size.toLong(), t.goodEnd)
    }

    @Test
    fun winnerIsHighestVersionThenHigherOriginAsBytes() {
        val d = sample.copy(origin = DEV)
        val h = sample.copy(origin = HUB)
        assertTrue(h.winsOver(d)) // 0x99... > 0x11... as unsigned bytes
        assertTrue(!d.winsOver(h))
        assertTrue(d.copy(version = d.version + 1).winsOver(h))
        assertTrue(!d.winsOver(d))
    }

    @Test
    fun versionClockCountsOnWhenTimeStandsStill() {
        val clock = FakeClock(1000)
        val vc = VersionClock(clock)
        assertEquals(1000L shl 16, vc.next())
        assertEquals((1000L shl 16) + 1, vc.next())
        vc.observe(5000L shl 16)
        assertEquals((5000L shl 16) + 1, vc.next())
        clock.now = 6000
        assertEquals(6000L shl 16, vc.next())
        vc.observe(-1L) // the very top of the range is ignored
        assertEquals((6000L shl 16) + 1, vc.next())
    }
}
