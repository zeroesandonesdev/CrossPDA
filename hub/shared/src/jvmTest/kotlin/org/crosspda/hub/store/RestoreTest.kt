package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** Restore in both modes (docs/pim-record-format.md, "Restore"; design D15). */
class RestoreTest {
    private val loadTime = 1_799_323_200_000L

    private fun backupOf(entries: List<Entry>): ByteArray {
        val t = TestStore.withLog(logWith(DEV, entries), 1)
        t.open()
        assertTrue(t.store.log.writeBackup("/CrossPDA/backups/b.log"))
        return t.files.files["/CrossPDA/backups/b.log"]!!
    }

    /** The device's restored entry in the merge fixtures, made here byte for byte. */
    @Test
    fun restoredEntriesMatchTheMergeFixtures() {
        for (name in listOf("restore-from-backup-keeps-other-text", "restore-from-backup-replaces-own-text")) {
            val doc = fixtureJson("sync/merge/$name.json")
            val held = doc["hub"]!!.arr.map { entryOf(it) }
            val expected = entryOf(doc["batches"]!!.arr.single().arr.single())
            val backup = backupOf(listOf(held.first()))
            val t = TestStore.withLog(logWith(DEV, held), VersionClock.timeOf(expected.version))
            t.open()
            assertEquals(RestoreStatus.Done, t.store.restore(backup, RestoreMode.FromBackup), name)
            assertContentEquals(expected.encode(), t.store.log.find(expected.id)!!.bytes, name)
        }
    }

    @Test
    fun aDeviceBackupRestoresOnTheDesktopInBothModes() {
        // A store made by the C++ firmware (the shared fixture), backed up.
        val device = TestStore.withLog(fixture("logs/basic.log").readBytes(), loadTime)
        device.open()
        assertTrue(device.store.log.writeBackup("/CrossPDA/backups/device.log"))
        val backup = device.files.files["/CrossPDA/backups/device.log"]!!
        val noteId = RecordId.parse("4a281c9e93f6a1f4b4db3284c009ef04")!!
        val taskId = RecordId.parse("7d3dba489c44dcceaaea756dc3f90117")!!

        val hub = TestStore(FakeClock(loadTime + 60_000))
        hub.open()
        val hubCopy = hub.store.copyId
        // Restore latest into an empty store brings everything back as this copy's.
        assertEquals(RestoreStatus.Done, hub.store.restore(backup, RestoreMode.Latest))
        assertEquals(Log.readSnapshot(backup)!!.size, hub.store.log.slots.size)
        assertEquals(hubCopy, hub.store.copyId) // the copy ID never changes
        assertEquals("Fence posts", hub.store.getItem(noteId)!!.title)
        assertEquals(hubCopy, hub.store.log.find(noteId)!!.entry.origin)
        val stamps = FieldStamps.of(hub.store.log.find(noteId)!!.entry)
        assertEquals(hub.store.log.find(noteId)!!.entry.version, stamps.base)
        assertTrue(stamps.listed.isEmpty())

        // Edit one, delete another, add a third; Restore latest brings back only the deleted one.
        hub.clock.now += 60_000
        val edited = hub.store.getItem(taskId)!!.apply { title = "Order more gravel" }
        assertTrue(hub.store.saveItem(edited))
        assertTrue(hub.store.deleteItem(noteId))
        val extra = Item(title = "New on the desktop", roles = Role.NOTE)
        assertTrue(hub.store.createItem(extra))
        hub.clock.now += 60_000
        assertEquals(RestoreStatus.Done, hub.store.restore(backup, RestoreMode.Latest))
        assertEquals("Fence posts", hub.store.getItem(noteId)!!.title)
        assertEquals("Order more gravel", hub.store.getItem(taskId)!!.title)
        assertTrue(hub.store.getItem(extra.id) != null)

        // Restore from backup: the backup wins, and records it lacks get markers.
        hub.clock.now += 60_000
        assertEquals(RestoreStatus.Done, hub.store.restore(backup, RestoreMode.FromBackup))
        assertEquals("Order gravel", hub.store.getItem(taskId)!!.title)
        assertNull(hub.store.getItem(extra.id))
        assertTrue(hub.store.log.find(extra.id)!!.entry.isDeleted)
        val reopened = PimStore(hub.files, hub.clock, CountingRandom(8), "/CrossPDA")
        reopened.open()
        assertEquals(hubCopy, reopened.copyId)
        assertEquals("Order gravel", reopened.getItem(taskId)!!.title)
    }

    @Test
    fun backupMarkersAreWrittenAgainAndFlagsKept() {
        val entries = fixtureJson("sync/export/records-above-vector.json")["store"]!!.arr.map { entryOf(it) }
        val marker = entries.first { it.isDeleted }
        val flagged = entries.first { !it.isDeleted && it.type == TYPE_ITEM }.let { it.copy(flags = 0x80) }
        val backup = backupOf(listOf(marker, flagged))
        val t = TestStore(FakeClock(1_798_804_900_000))
        t.open()
        assertEquals(RestoreStatus.Done, t.store.restore(backup, RestoreMode.FromBackup))
        val m = t.store.log.find(marker.id)!!.entry
        assertTrue(m.isDeleted) // written although the record was missing here, as the firmware does
        assertEquals(t.store.copyId, m.origin)
        assertEquals(0x80, t.store.log.find(flagged.id)!!.entry.flags)
    }

    @Test
    fun aCutRestoreLeavesTheUnfinishedFileAndRestoringAgainFinishes() {
        val device = TestStore.withLog(fixture("logs/basic.log").readBytes(), loadTime)
        device.open()
        assertTrue(device.store.log.writeBackup("/CrossPDA/backups/device.log"))
        val backup = device.files.files["/CrossPDA/backups/device.log"]!!
        val failing = FailingFiles()
        val clock = FakeClock(loadTime + 60_000)
        val s = PimStore(failing, clock, CountingRandom(), "/CrossPDA")
        s.open()
        val extra = s.createNotebook("Not in the backup")!!
        failing.appendsLeft = 4 // the unfinished file and three records
        assertEquals(RestoreStatus.Unfinished, s.restore(backup, RestoreMode.FromBackup, "2027-01-07.log"))
        assertEquals("2027-01-07.log", failing.inner.files["/CrossPDA/restore.unfinished"]!!.decodeToString())
        assertFalse(s.log.find(extra)!!.entry.isDeleted) // no markers before every record is written
        failing.appendsLeft = Int.MAX_VALUE
        val reopened = PimStore(failing, clock, CountingRandom(2), "/CrossPDA")
        assertTrue(reopened.open().restoreUnfinished)
        assertEquals(RestoreStatus.Done, reopened.restore(backup, RestoreMode.FromBackup, "2027-01-07.log"))
        assertFalse(failing.exists("/CrossPDA/restore.unfinished"))
        assertTrue(reopened.log.find(extra)!!.entry.isDeleted)
        assertFalse(PimStore(failing, clock, CountingRandom(3), "/CrossPDA").open().restoreUnfinished)
    }

    @Test
    fun aRestoreWhoseCompactionFailsIsUncompacted() {
        val backup = backupOf(listOf(entryOf(fixtureJson("sync/export/records-above-vector.json")["store"]!!.arr.first())))
        val failing = FailingFiles()
        val s = PimStore(failing, FakeClock(1_798_804_900_000), CountingRandom(), "/CrossPDA")
        s.open()
        failing.failAppendTo = { it.endsWith("records-2.log") }
        assertEquals(RestoreStatus.Uncompacted, s.restore(backup, RestoreMode.Latest))
        assertFalse(failing.exists("/CrossPDA/restore.unfinished"))
    }

    @Test
    fun anIncompleteBackupIsRefused() {
        val backup = backupOf(listOf(entryOf(fixtureJson("sync/export/records-above-vector.json")["store"]!!.arr.first())))
        val t = TestStore()
        t.open()
        assertEquals(RestoreStatus.Refused, t.store.restore(backup.copyOf(backup.size - 2), RestoreMode.FromBackup))
        assertEquals(RestoreStatus.Refused, t.store.restore(fixture("logs/basic.log").readBytes(), RestoreMode.FromBackup)) // a log, not a snapshot
        assertTrue(t.store.log.slots.isEmpty()) // nothing written, no markers
        assertFalse(t.files.exists("/CrossPDA/restore.unfinished"))
    }
}
