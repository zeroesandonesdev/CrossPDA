package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The sync file (docs/pim-record-format.md, "Sync file"). */
class SyncFileTest {
    private val dir = "/CrossPDA"

    private companion object {
        /** The sync fixtures' time 0, 2026-12-24T12:00:00Z (SyncTest.cpp `kT0`). */
        const val CPP_T0 = 1_798_113_600_000L
        val PHONE: CopyId = CopyId.parse("5566778899aabbcc")!!
        fun cppVersion(seconds: Int, counter: Int = 0) = (CPP_T0 + seconds * 1000L) shl 16 or counter.toLong()
    }

    private fun pairing(n: Int) = Pairing(
        RecordId(ByteArray(16) { (n + it).toByte() }), ByteArray(32) { n.toByte() }, DEV, "X4 Pro $n",
        KnowledgeVector(mapOf(DEV to 1000L + n)), listOf(1, 13), null, 1_798_804_800_000 + n, 999L,
    )

    @Test
    fun pairingsAndTheVectorSurviveReopening() {
        val files = MemoryFiles()
        val clock = VersionClock(FakeClock(1_798_804_800_000))
        val f = SyncFile(files, dir, clock) { HUB }
        assertTrue(f.open())
        assertEquals(1, f.generation)
        assertTrue(f.putPairing(pairing(1)))
        assertTrue(f.putPairing(pairing(2)))
        assertTrue(f.removePairing(pairing(1).id))
        assertTrue(f.raiseVector(KnowledgeVector(mapOf(DEV to 50L, HUB to 99L))))
        assertTrue(f.raiseVector(KnowledgeVector(mapOf(DEV to 10L))))
        val again = SyncFile(files, dir, VersionClock(FakeClock(0))) { HUB }
        assertTrue(again.open())
        assertEquals(mapOf(pairing(2).id to pairing(2)), again.pairings)
        assertEquals(KnowledgeVector(mapOf(DEV to 50L)), again.vector) // own origin left out, never lowered
        assertEquals(KnowledgeVector(mapOf(DEV to 50L, HUB to again.wireVector()[HUB])), again.wireVector())
    }

    @Test
    fun itIsRewrittenPast16KbAndACutRewriteIsIgnored() {
        val files = MemoryFiles()
        val clock = VersionClock(FakeClock(1_798_804_800_000))
        val f = SyncFile(files, dir, clock) { HUB }
        f.open()
        var n = 0
        while (f.generation == 1L) f.putPairing(pairing(n++ % 3))
        assertEquals(2, f.generation)
        assertEquals(listOf("sync-peers-1.log", "sync-peers-2.log"), files.list(dir)!!.sorted()) // 1 goes at the next open
        assertEquals(3, f.pairings.size)
        // A cut rewrite: generation 3 without its "complete" entry.
        val cut = Entry(TYPE_LOG_HEADER, origin = HUB, version = clock.next(), fields = listOf(uintField(1, 1, 2), uintField(2, 3, 4))).encode()
        files.append("$dir/sync-peers-3.log", cut)
        val again = SyncFile(files, dir, clock) { HUB }
        again.open()
        assertEquals(2, again.generation)
        assertEquals(3, again.pairings.size)
        assertEquals(listOf("sync-peers-2.log"), files.list(dir))
    }

    @Test
    fun aCutGenerationsNumberIsUsedAgain() {
        val files = MemoryFiles()
        val clock = VersionClock(FakeClock(1_798_804_800_000))
        val f = SyncFile(files, dir, clock) { HUB }
        f.open()
        f.putPairing(pairing(1))
        val cut = Entry(TYPE_LOG_HEADER, origin = HUB, version = clock.next(), fields = listOf(uintField(1, 1, 2), uintField(2, 2, 4))).encode()
        files.append("$dir/sync-peers-2.log", cut)
        val again = SyncFile(files, dir, clock) { HUB }
        again.open()
        assertEquals(1, again.generation)
        assertTrue(again.rewrite())
        assertEquals(2, again.generation)
        assertEquals(1, again.pairings.size)
    }

    @Test
    fun aFileWrittenUnderAnotherCopyIdIsNotUsed() {
        val files = FailingFiles()
        val clock = VersionClock(FakeClock(1_798_804_800_000))
        SyncFile(files, dir, clock) { HUB }.apply { open(); putPairing(pairing(1)); raiseVector(KnowledgeVector(mapOf(DEV to 5L))) }
        // Reset sync identity cut short: the store now has a new copy ID.
        val fresh = SyncFile(files, dir, clock) { DEV }
        assertTrue(fresh.open())
        assertTrue(fresh.pairings.isEmpty())
        assertEquals(KnowledgeVector(), fresh.vector)
        assertEquals(2, fresh.generation)
        assertTrue(fresh.putPairing(pairing(3)))
        // If the new generation can't be written, saves are refused.
        val files2 = FailingFiles()
        SyncFile(files2, dir, clock) { HUB }.apply { open(); putPairing(pairing(1)) }
        files2.fail = true
        val refused = SyncFile(files2, dir, clock) { DEV }
        assertFalse(refused.open())
        assertTrue(refused.savesRefused)
        assertTrue(refused.pairings.isEmpty())
        files2.fail = false
        assertFalse(refused.putPairing(pairing(2)))
    }

    @Test
    fun anUnreadableGenerationDeletesNothingAndRefusesSaves() {
        val files = FailingFiles()
        val clock = VersionClock(FakeClock(1_798_804_800_000))
        SyncFile(files, dir, clock) { HUB }.apply { open(); putPairing(pairing(1)) }
        val cut = Entry(TYPE_LOG_HEADER, origin = HUB, version = clock.next(), fields = listOf(uintField(1, 1, 2), uintField(2, 2, 4))).encode()
        files.append("$dir/sync-peers-2.log", cut)
        files.failRead = { it.endsWith("sync-peers-1.log") }
        val f = SyncFile(files, dir, clock) { HUB }
        assertFalse(f.open())
        assertTrue(f.savesRefused)
        assertFalse(f.putPairing(pairing(2)))
        assertFalse(f.reset())
        assertEquals(listOf("sync-peers-1.log", "sync-peers-2.log"), files.list(dir)!!.sorted())
    }

    /**
     * Task 4.6: the sync file the C++ store writes (`SyncPeers.SharedSyncFileFixtures` in
     * test/pim_store/SyncTest.cpp writes device-written.log) reads here with every field.
     */
    @Test
    fun cppWrittenSyncFileReads() {
        val bytes = fixture("sync-file/device-written.log").readBytes()
        val files = MemoryFiles()
        files.makeDirs(dir)
        files.append("$dir/sync-peers-1.log", bytes)
        val clock = VersionClock(FakeClock(0))
        val f = SyncFile(files, dir, clock) { DEV }
        assertTrue(f.open())
        assertFalse(f.savesRefused)
        assertEquals(1, f.generation)
        val p = f.pairings.values.single() // the phone's pairing was removed again
        assertEquals(RecordId(ByteArray(16).also { it[0] = 1; it[1] = 0xAA.toByte() }), p.id)
        assertTrue(p.key.contentEquals(ByteArray(32) { (1 + it).toByte() }))
        assertEquals(HUB, p.peerCopyId)
        assertEquals("Desk", p.peerName)
        assertEquals(KnowledgeVector(mapOf(HUB to cppVersion(9), DEV to cppVersion(5))), p.peerVector)
        assertEquals(listOf(1, 13), p.peerAreas)
        assertEquals("192.168.1.20:47321", p.address)
        assertEquals(CPP_T0, p.lastSession)
        assertEquals(cppVersion(3), p.peerOwnHighest)
        assertTrue(p.unknown.isEmpty())
        assertEquals(KnowledgeVector(mapOf(HUB to cppVersion(9), PHONE to cppVersion(4, 2))), f.vector)
        // It stays writable: a save appends to the C++-written generation and reopens.
        assertTrue(f.putPairing(pairing(4)))
        assertFalse(f.savesRefused)
        val again = SyncFile(files, dir, clock) { DEV }
        assertTrue(again.open())
        assertEquals(2, again.pairings.size)
    }

    @Test
    fun resetDropsEveryPairingAndTheVector() {
        val files = MemoryFiles()
        val clock = VersionClock(FakeClock(1_798_804_800_000))
        val f = SyncFile(files, dir, clock) { HUB }
        f.open()
        f.putPairing(pairing(1))
        f.raiseVector(KnowledgeVector(mapOf(DEV to 5L)))
        assertTrue(f.reset())
        val again = SyncFile(files, dir, clock) { HUB }
        again.open()
        assertTrue(again.pairings.isEmpty())
        assertEquals(KnowledgeVector(), again.vector)
        assertEquals(2, again.generation)
    }

    @Test
    fun theSharedSyncFileFixtureReads() {
        // Written by the Kotlin store; SyncPeers.SharedSyncFileFixtures reads it in C++. Fails if the writer's
        // bytes change; PIM_FIXTURES_REGENERATE=1 rewrites it after a deliberate format change.
        val path = fixture("sync-file/hub-written.log")
        val written = MemoryFiles().let { mem ->
            val f = SyncFile(mem, dir, VersionClock(FakeClock(1_798_804_800_000))) { HUB }
            f.open()
            f.putPairing(pairing(1))
            f.putPairing(pairing(2).copy(address = "192.168.1.20:47321", peerAreas = null, lastSession = null, peerOwnHighest = 0))
            f.removePairing(pairing(1).id)
            f.raiseVector(KnowledgeVector(mapOf(DEV to 117841173413888000L, CopyId.parse("5566778899aabbcc")!! to 117841174265856000L)))
            mem.files["$dir/sync-peers-1.log"]!!
        }
        if (System.getenv("PIM_FIXTURES_REGENERATE") != null) {
            path.parentFile.mkdirs()
            path.writeBytes(written)
        }
        assertContentEquals(written, path.readBytes(), "the Kotlin sync file writer changed; regenerate only after a deliberate format change")
        val files = MemoryFiles()
        files.makeDirs(dir)
        files.append("$dir/sync-peers-1.log", path.readBytes())
        val f = SyncFile(files, dir, VersionClock(FakeClock(0))) { HUB }
        assertTrue(f.open())
        val p = f.pairings.values.single()
        assertEquals("X4 Pro 2", p.peerName)
        assertEquals("192.168.1.20:47321", p.address)
        assertNull(p.peerAreas)
        assertEquals(117841173413888000L, f.vector[DEV])
    }
}
