package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

class LogTest {
    private val loadTime = 1_799_323_200_000L

    @Test
    fun aNewStoreGetsAHeaderAndACopyId() {
        val t = TestStore()
        val r = t.open()
        assertEquals(Log.OpenStatus.Created, r.log.status)
        assertFalse(t.store.copyId.isZero)
        val header = EntryCodec.decode(t.files.files["/CrossPDA/records-1.log"]!!)!!
        assertEquals(TYPE_LOG_HEADER, header.type)
        assertEquals(t.store.copyId, header.origin)
    }

    @Test
    fun aTornTailIsTrimmedAndTheNextSaveFollowsTheLastGoodEntry() {
        val t = TestStore.withLog(fixture("logs/torn-tail.log").readBytes(), loadTime)
        val r = t.open()
        assertTrue(r.log.tornTail)
        assertEquals(0, r.log.damagedRegions)
        assertTrue(t.store.writable)
        val nb = assertNotNull(t.store.createNotebook("After"))
        val reopened = PimStore(t.files, t.clock, CountingRandom(99), "/CrossPDA")
        val r2 = reopened.open()
        assertFalse(r2.log.tornTail)
        assertEquals(0, r2.log.damagedRegions)
        assertEquals("After", reopened.notebook(nb)?.name)
    }

    @Test
    fun aNewerFormatIsReadableButRefusesSaves() {
        val t = TestStore.withLog(fixture("logs/newer-format.log").readBytes(), loadTime)
        assertEquals(Log.OpenStatus.ReadOnlyNewer, t.open().log.status)
        assertFalse(t.store.writable)
        assertNull(t.store.createNotebook("No"))
        assertFalse(t.store.log.writeBackup("/CrossPDA/backups/x.log"))
    }

    @Test
    fun damageIsCopiedOnceAndSkipped() {
        val data = fixture("logs/basic.log").readBytes()
        // Spoil one byte inside the second entry.
        val (_, h0) = EntryCodec.check(data, 0)
        val spoilt = data.copyOf().also { it[h0!!.size + 20] = (it[h0.size + 20] + 1).toByte() }
        val t = TestStore.withLog(spoilt, loadTime)
        val r = t.open()
        assertEquals(1, r.log.damagedRegions)
        assertEquals(listOf("/CrossPDA/damaged-1-1.log"), r.log.damagedCopies)
        assertContentEquals(spoilt, t.files.files["/CrossPDA/damaged-1-1.log"])
        val again = PimStore(t.files, t.clock, CountingRandom(5), "/CrossPDA").open()
        assertEquals(1, again.log.damagedRegions)
        assertTrue(again.log.damagedCopies.isEmpty())
    }

    @Test
    fun compactionKeepsEveryWinnerAndTheGenerationItReplaced() {
        val t = TestStore.withLog(fixture("logs/edits.log").readBytes(), loadTime)
        t.open()
        val before = t.store.log.slots.mapValues { it.value.bytes.toHex() }
        assertTrue(t.store.log.compact())
        assertEquals(2, t.store.log.generation)
        assertTrue(t.store.log.compact())
        assertEquals(3, t.store.log.generation)
        assertEquals(setOf("records-2.log", "records-3.log"), t.files.list("/CrossPDA")!!.toSet())
        val log3 = t.files.files["/CrossPDA/records-3.log"]!!
        assertNotNull(Log.readSnapshot(log3))
        val reopened = PimStore(t.files, t.clock, CountingRandom(3), "/CrossPDA")
        reopened.open()
        assertEquals(before, reopened.log.slots.mapValues { it.value.bytes.toHex() })
        assertEquals(t.store.copyId, reopened.copyId)
        assertEquals(3, reopened.log.generation)
    }

    @Test
    fun aCutCompactionIsLoadedWithTheGenerationBeforeIt() {
        val t = TestStore()
        t.open()
        val a = t.store.createNotebook("A")!!
        // A newer generation without its "complete" entry, holding a later save.
        val g2 = logWith(t.store.copyId, listOf(encodeNotebook(Notebook(a, "A2", position = 1)).copy(origin = t.store.copyId, version = t.store.clock.last + 10)))
        t.files.append("/CrossPDA/records-2.log", g2)
        val reopened = PimStore(t.files, t.clock, CountingRandom(3), "/CrossPDA")
        reopened.open()
        assertEquals("A2", reopened.notebook(a)?.name)
        assertEquals(1, reopened.log.generation) // saves still go to the complete generation, as on the device
    }

    @Test
    fun theClockStartsAboveEveryVersionInTheLog() {
        val t = TestStore.withLog(fixture("logs/basic.log").readBytes(), 1000) // a wall clock far behind
        t.open()
        val highest = t.store.log.slots.values.maxOf { it.entry.version }
        assertTrue(t.store.clock.last >= highest)
        val nb = t.store.createNotebook("Later")!!
        assertTrue(t.store.log.find(nb)!!.entry.version > highest)
    }

    @Test
    fun theClockCountsTheCompactionCompleteEntry() {
        val t = TestStore.withLog(fixture("logs/basic.log").readBytes(), loadTime)
        t.open()
        assertTrue(t.store.log.compact())
        val data = t.files.files["/CrossPDA/records-2.log"]!!
        var lastVersion = 0L
        var lastType = 0
        scanEntries(data) { h, _ -> lastVersion = h.version; lastType = h.type }
        assertEquals(TYPE_COMPACTION_COMPLETE, lastType)
        val clock = FakeClock(1000) // far behind
        val again = PimStore(t.files, clock, CountingRandom(6), "/CrossPDA")
        again.open()
        assertTrue(again.clock.last >= lastVersion)
    }

    @Test
    fun backupsAreCompleteSnapshotsOfGenerationZero() {
        val t = TestStore.withLog(fixture("logs/basic.log").readBytes(), loadTime)
        t.open()
        assertTrue(t.store.log.writeBackup("/CrossPDA/backups/b.log"))
        val b = t.files.files["/CrossPDA/backups/b.log"]!!
        val header = EntryCodec.decode(b)!!
        assertEquals(0L, header.field(2)!!.u32(0))
        assertEquals(t.store.log.slots.size, Log.readSnapshot(b)!!.size)
        assertNull(Log.readSnapshot(b.copyOf(b.size - 1)))
    }
}
