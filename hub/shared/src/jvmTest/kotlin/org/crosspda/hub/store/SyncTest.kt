package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** test/pim_fixtures/sync: export, clock and idlist cases (merge is group 5). */
class SyncTest {
    private val SHARED = setOf(1, 13)

    private fun storeOf(entries: List<Entry>, now: Long): TestStore {
        val t = TestStore.withLog(logWith(DEV, entries), now)
        t.open()
        return t
    }

    @Test
    fun exportSendsWinnersAboveTheReceiversVector() {
        for (name in listOf("records-above-vector", "settings-areas")) {
            val doc = fixtureJson("sync/export/$name.json")
            val t = storeOf(doc["store"]!!.arr.map { entryOf(it) }, 1_798_804_800_000)
            val sent = t.store.export(vectorOf(doc["receiverVector"]!!), doc["sharedAreas"]!!.arr.map { it.num.toInt() }.toSet(),
                doc["previousSharedAreas"]!!.arr.map { it.num.toInt() }.toSet())
            assertEquals(doc["expectSend"]!!.arr.map { it.obj["hex"]!!.str }, sent.map { it.encode().toHex() }, name)
        }
    }

    @Test
    fun aBatchMoreThanADayAheadIsRefusedWhole() {
        val doc = fixtureJson("sync/clock/cases.json")
        val trusted = doc["receiverTrustedTime"]!!.num
        for (c in doc["cases"]!!.arr) {
            val t = TestStore(FakeClock(trusted))
            t.open()
            val batch = c.obj["batch"]!!.arr.map { entryOf(it) }
            val expect = c.obj["expect"]!!.obj
            val r = t.store.applyReceived(batch, trusted, KnowledgeVector(), SHARED)
            val abort = expect["abort"]!!.let { if (it.toString() == "null") null else it.num.toInt() }
            assertEquals(if (abort == ABORT_CLOCK_AHEAD) ApplyStatus.ClockAhead else ApplyStatus.Ok, r.status, c.obj["name"]!!.str)
            assertTrue(abort == null || abort == ABORT_CLOCK_AHEAD)
            assertEquals(expect["written"]!!.arr.map { it.str }, r.written.map { it.encode().toHex() })
            if (abort == null) {
                // Received versions move the clock (design D17).
                assertTrue(t.store.clock.next() > batch.maxOf { it.version })
                for (e in batch) assertEquals(e.encode().toHex(), t.store.log.find(e.id)!!.bytes.toHex())
            } else {
                assertTrue(t.store.log.slots.isEmpty())
            }
        }
    }

    @Test
    fun anOlderOrEqualEntryIsIgnoredByRecordLevelApply() {
        val doc = fixtureJson("sync/export/records-above-vector.json")
        val entries = doc["store"]!!.arr.map { entryOf(it) }
        val t = storeOf(entries, 1_798_804_800_000)
        val vector = KnowledgeVector()
        val r = t.store.applyReceived(entries, 0, vector, SHARED)
        assertEquals(ApplyStatus.Ok, r.status)
        assertTrue(r.written.isEmpty())
        // Ignored entries still raise the vector, except this copy's own origin (D).
        val phone = CopyId.parse("5566778899aabbcc")!!
        assertEquals(entries.filter { it.origin == phone }.maxOf { it.version }, vector[phone])
        assertEquals(0L, vector[DEV])
    }

    @Test
    fun metaEntriesAndZeroIdsAreDamageAndAFailedWriteIsAFailure() {
        val entries = fixtureJson("sync/export/records-above-vector.json")["store"]!!.arr.map { entryOf(it) }
        val t = TestStore()
        t.open()
        val header = Entry(TYPE_LOG_HEADER, origin = DEV, version = entries[0].version)
        assertEquals(ApplyStatus.Damaged, t.store.applyReceived(listOf(entries[0], header), 0, KnowledgeVector(), SHARED).status)
        val zero = entries[0].copy(id = RecordId.ZERO)
        assertEquals(ApplyStatus.Damaged, t.store.applyReceived(listOf(zero), 0, KnowledgeVector(), SHARED).status)
        assertTrue(t.store.log.slots.isEmpty())
        // Unknown trusted time: no clock-ahead check.
        val ahead = entries[0].copy(version = (VersionClock.timeOf(entries[0].version) + 10 * CLOCK_AHEAD_LIMIT_MS) shl 16)
        assertEquals(ApplyStatus.Ok, t.store.applyReceived(listOf(ahead), 0, KnowledgeVector(), SHARED).status)

        val failing = FailingFiles()
        val f = PimStore(failing, FakeClock(1_798_804_800_000), CountingRandom(), "/CrossPDA")
        f.open()
        failing.fail = true
        val vector = KnowledgeVector()
        val r = f.applyReceived(listOf(entries[1]), 0, vector, SHARED)
        assertEquals(ApplyStatus.Failed, r.status)
        assertTrue(r.written.isEmpty())
        assertEquals(KnowledgeVector(), vector) // not raised for a batch that wasn't written
    }

    @Test
    fun theIdListDeletesCoveredRecordsTheHubLacksWithoutMarkers() {
        val doc = fixtureJson("sync/idlist/cases.json")
        val t = storeOf(doc["store"]!!.arr.map { entryOf(it) }, 1_798_804_800_000)
        val shared = doc["sharedAreas"]!!.arr.map { it.num.toInt() }.toSet()
        val gone = t.store.applyIdList(doc["hubIds"]!!.arr.map { RecordId.parse(it.str)!! }, vectorOf(doc["hubVector"]!!), shared)
        val expected = doc["expectDeleted"]!!.arr.map { RecordId.parse(it.str)!! }
        assertEquals(expected, gone)
        val reopened = PimStore(t.files, t.clock, CountingRandom(4), "/CrossPDA")
        reopened.open()
        for (id in expected) assertNull(reopened.log.find(id)) // no marker either
        assertTrue(reopened.log.find(RecordId.settings(7)) != null) // area 7 is never listed, so kept
        assertEquals(doc["store"]!!.arr.size - expected.size, reopened.log.slots.size)
    }

    @Test
    fun settingsOutsideTheSharedAreasAndTooManyOriginsAreDamageAndNothingIsWritten() {
        val entries = fixtureJson("sync/export/settings-areas.json")["store"]!!.arr.map { entryOf(it) }
        val area1 = entries.first { it.id == RecordId.settings(1) }
        val area7 = entries.first { it.id == RecordId.settings(7) }
        val item = fixtureJson("sync/export/records-above-vector.json")["store"]!!.arr.map { entryOf(it) }.first { !it.isDeleted }
        val t = TestStore()
        t.open()
        // Area 7 isn't shared: the whole batch is refused, the good entries too.
        assertEquals(ApplyStatus.Damaged, t.store.applyReceived(listOf(item, area1, area7), 0, KnowledgeVector(), SHARED).status)
        // A settings record whose ID isn't a settings ID.
        val badId = area1.copy(id = RecordId(ByteArray(16).also { it[0] = 1; it[15] = 1 }))
        assertEquals(ApplyStatus.Damaged, t.store.applyReceived(listOf(badId), 0, KnowledgeVector(), SHARED).status)
        // 256 origins known, one more would pass the vector's limit.
        val full = KnowledgeVector((1..256).associate { CopyId(it.toLong() shl 8) to 5L })
        assertEquals(ApplyStatus.Damaged, t.store.applyReceived(listOf(item), 0, full, SHARED).status)
        assertTrue(t.store.log.slots.isEmpty())
        val notFull = KnowledgeVector((1..255).associate { CopyId(it.toLong() shl 8) to 5L })
        assertEquals(ApplyStatus.Ok, t.store.applyReceived(listOf(item, area1), 0, notFull, SHARED).status)
        assertEquals(256, notFull.entries.size)
    }

    @Test
    fun aFailedCompactionDropsNothingFromTheIdList() {
        val doc = fixtureJson("sync/idlist/cases.json")
        val failing = FailingFiles()
        failing.makeDirs("/CrossPDA")
        failing.append("/CrossPDA/records-1.log", logWith(DEV, doc["store"]!!.arr.map { entryOf(it) }))
        val s = PimStore(failing, FakeClock(1_798_804_800_000), CountingRandom(), "/CrossPDA")
        s.open()
        failing.failAppendTo = { it.endsWith("records-2.log") }
        val gone = s.applyIdList(doc["hubIds"]!!.arr.map { RecordId.parse(it.str)!! }, vectorOf(doc["hubVector"]!!), SHARED)
        assertTrue(gone.isEmpty())
        for (id in doc["expectDeleted"]!!.arr.map { RecordId.parse(it.str)!! }) assertTrue(s.log.find(id) != null)
    }

    @Test
    fun vectorsEncodeAscendingAsUnsignedBytes() {
        val v = KnowledgeVector(mapOf(HUB to 5L, DEV to 7L))
        val b = v.encode()
        assertEquals(2, b.u16(0))
        assertEquals(DEV, CopyId.of(b, 2))
        assertEquals(HUB, CopyId.of(b, 18))
        assertEquals(v, KnowledgeVector.decode(b))
        v.raise(DEV, 3)
        assertEquals(7L, v[DEV]) // never lowered
        assertNull(KnowledgeVector.decode(b.copyOf(b.size - 1)))
    }
}
