package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The hub's backups (hub-sync 10.1): the device's names, format, pruning and safety backup. */
class BackupTest {
    private val noon = 12 * 60 * 60
    private val basic get() = fixture("logs/basic.log").readBytes()

    @Test
    fun namesFollowTheDevice() {
        assertEquals("2027-01-07-120000.log", backupName(20270107, noon))
        assertEquals("0999-12-31-235959.log", backupName(9991231, 86399))
        assertTrue(isBackupName("2027-01-07-120000.log"))
        assertTrue(isBackupName("2027-01-07-120000-update.log"))
        assertFalse(isBackupName("2027-01-07-12000.log"))
        assertFalse(isBackupName("../records-1.log"))
        assertFalse(isBackupName("2027_01-07-120000.log"))
    }

    /** The hub writes the same bytes the firmware does for the same store and clock (Backup.SharedDeviceBackupFixture). */
    @Test
    fun aDesktopBackupMatchesTheDevicesBytes() {
        val t = TestStore.withLog(basic, 1_799_323_200_000) // 2027-01-07 12:00 UTC, as the C++ test
        t.open()
        assertEquals("2027-01-07-120000.log", t.store.backupNow(20270107, noon))
        assertContentEquals(fixture("backup/device-basic.log").readBytes(), t.files.files["/CrossPDA/backups/2027-01-07-120000.log"])
        assertEquals(listOf("2027-01-07-120000.log"), t.store.backups())
    }

    /**
     * Written by the desktop under its own copy ID (not the device's, so the
     * device's restore bases the bodies on another copy's): `basic` with a task
     * renamed, a note deleted and a note added here. Backup.SharedHubBackupFixture (C++) restores it on the
     * device in both modes. Fails if the hub's bytes change;
     * PIM_FIXTURES_REGENERATE=1 rewrites it after a deliberate format change.
     */
    @Test
    fun theSharedHubBackupFixture() {
        val t = TestStore.withLog(basic, 1_799_323_200_000)
        t.open()
        assertTrue(t.store.log.resetCopyId())
        t.clock.now += 60_000
        val task = RecordId.parse("7d3dba489c44dcceaaea756dc3f90117")!!
        val note = RecordId.parse("4a281c9e93f6a1f4b4db3284c009ef04")!!
        assertTrue(t.store.saveItem(t.store.item(task)!!.apply { title = "Order more gravel" }))
        assertTrue(t.store.deleteItem(note))
        assertTrue(t.store.createItem(Item(title = "Written on the desktop", body = "Hub text", roles = Role.NOTE)))
        t.clock.now += 60_000
        val name = assertNotNull(t.store.backupNow(20270107, noon + 120))
        val written = t.files.files["/CrossPDA/backups/$name"]!!
        val path = fixture("backup/hub-written.log")
        if (System.getenv("PIM_FIXTURES_REGENERATE") != null) path.writeBytes(written)
        assertTrue(path.exists(), "$path missing; run with PIM_FIXTURES_REGENERATE=1")
        assertContentEquals(written, path.readBytes(), "the hub's backup writer changed; regenerate only after a deliberate format change")
        assertNotNull(Log.readSnapshot(written))
        assertTrue(t.store.copyId != DEV)
    }

    /** The chosen backup, one of this store's own, stays until a restore of it is done (PimBackup.cpp restoreBackup). */
    @Test
    fun restoringTheOldestOfFourKeepsItUntilDone() {
        val files = FailingFiles()
        files.makeDirs("/CrossPDA")
        files.append("/CrossPDA/records-1.log", basic)
        val store = PimStore(files, FakeClock(1_799_323_200_000), CountingRandom(), "/CrossPDA")
        store.open()
        for (d in 1..4) assertNotNull(store.backupNow(20270100 + d, noon))
        val oldest = "2027-01-01-120000.log"
        val bytes = store.backupBytes(oldest)!!
        files.failAppendTo = { it.startsWith("/CrossPDA/records-") }
        val (cut, _) = store.restoreBackup(bytes, RestoreMode.FromBackup, "/CrossPDA/backups/$oldest", 20270105, noon)
        assertEquals(RestoreStatus.Unfinished, cut)
        // Kept, as one of the four: it didn't take (the safety backup and it, then the two newest).
        assertEquals(listOf("2027-01-05-120000.log", "2027-01-04-120000.log", "2027-01-03-120000.log", oldest), store.backups())
        files.failAppendTo = { false }
        // A bare name (as the device's marker holds) is one of this store's own too.
        val (done, _) = store.restoreBackup(bytes, RestoreMode.FromBackup, oldest, 20270105, noon + 1)
        assertEquals(RestoreStatus.Done, done)
        assertFalse(oldest in store.backups())
        assertEquals(MAX_BACKUPS, store.backups().size)
    }

    @Test
    fun aMarkerThatCantBeWrittenIsRemovedAndNothingIsRestored() {
        val files = FailingFiles()
        files.makeDirs("/CrossPDA")
        files.append("/CrossPDA/records-1.log", basic)
        val store = PimStore(files, FakeClock(1_799_323_200_000), CountingRandom(), "/CrossPDA")
        store.open()
        files.failAppendTo = { it.endsWith("restore.unfinished") }
        val (status, _) = store.restoreBackup(fixture("backup/device-basic.log").readBytes(), RestoreMode.FromBackup, "b.log", 20270108, noon)
        assertEquals(RestoreStatus.Refused, status)
        assertFalse(files.exists("/CrossPDA/restore.unfinished"))
    }

    @Test
    fun theNewestFourAreKept() {
        val t = TestStore.withLog(basic, 1_799_323_200_000)
        t.open()
        for (d in listOf(20270101, 20270102, 20270103, 20270104, 20270105)) assertNotNull(t.store.backupNow(d, noon))
        assertEquals(listOf(5, 4, 3, 2).map { "2027-01-0$it-120000.log" }, t.store.backups())
        // A name already taken (the same second) is refused, as on the device.
        assertNull(t.store.backupNow(20270105, noon))
        // Not a date: no backup.
        assertNull(t.store.backupNow(20270230, noon))
    }

    @Test
    fun aPartialFileUnderABackupNameIsNotListedAndGoesAtTheNextPrune() {
        val t = TestStore.withLog(basic, 1_799_323_200_000)
        t.open()
        val name = t.store.backupNow(20270101, noon)!!
        val whole = t.files.files["/CrossPDA/backups/$name"]!!
        t.files.files["/CrossPDA/backups/2027-01-02-120000.log"] = whole.copyOf(whole.size - 5)
        assertEquals(listOf(name), t.store.backups())
        t.store.backupNow(20270103, noon)
        assertFalse(t.files.exists("/CrossPDA/backups/2027-01-02-120000.log"))
    }

    @Test
    fun restoreSavesASafetyBackupFirstAndRefusesADamagedOne() {
        val t = TestStore.withLog(basic, 1_799_323_200_000)
        t.open()
        val backup = fixture("backup/device-basic.log").readBytes()
        // Damaged: refused before anything is written, no safety backup.
        val (refused, none) = t.store.restoreBackup(backup.copyOf(backup.size - 3), RestoreMode.Latest, "x.log", 20270108, noon)
        assertEquals(RestoreStatus.Refused, refused)
        assertNull(none)
        assertTrue(t.store.backups().isEmpty())
        // Whole: the current data is saved first under the device's name, then restored.
        val (done, safety) = t.store.restoreBackup(backup, RestoreMode.FromBackup, "2027-01-07-120000.log", 20270108, noon)
        assertEquals(RestoreStatus.Done, done)
        assertEquals("2027-01-08-120000.log", safety)
        assertEquals(listOf("2027-01-08-120000.log"), t.store.backups())
        assertNull(t.store.unfinishedRestore())
    }

    @Test
    fun aCutRestoreNamesItsBackup() {
        val files = FailingFiles()
        files.makeDirs("/CrossPDA")
        files.append("/CrossPDA/records-1.log", basic)
        val store = PimStore(files, FakeClock(1_799_323_200_000), CountingRandom(), "/CrossPDA")
        store.open()
        assertTrue(store.deleteItem(RecordId.parse("4a281c9e93f6a1f4b4db3284c009ef04")!!))
        val backup = fixture("backup/device-basic.log").readBytes()
        // The safety backup and the marker are written, then the first record write fails.
        files.failAppendTo = { p -> p.startsWith("/CrossPDA/records-") }
        val (status, _) = store.restoreBackup(backup, RestoreMode.FromBackup, "/home/me/2027-01-07-120000.log", 20270108, noon)
        assertEquals(RestoreStatus.Unfinished, status)
        assertEquals("/home/me/2027-01-07-120000.log", store.unfinishedRestore())
        files.failAppendTo = { false }
        val (again, _) = store.restoreBackup(backup, RestoreMode.FromBackup, "/home/me/2027-01-07-120000.log", 20270108, noon + 1)
        assertEquals(RestoreStatus.Done, again)
        assertNull(store.unfinishedRestore())
    }

    /** Another restore's marker doesn't make this one keep what it listed. */
    @Test
    fun keepsFromAnotherRestoresMarkerAreNotUsed() {
        for (label in listOf("other.log", "b.log")) {
            val t = TestStore.withLog(basic, 1_799_323_200_000)
            t.open()
            val extra = Item(title = "Not in the backup", roles = Role.NOTE)
            assertTrue(t.store.createItem(extra))
            t.files.append("/CrossPDA/restore.unfinished", "$label\n${extra.id}".encodeToByteArray())
            val (status, _) = t.store.restoreBackup(fixture("backup/device-basic.log").readBytes(), RestoreMode.FromBackup, "b.log", 20270108, noon)
            assertEquals(RestoreStatus.Done, status)
            // Kept only when the marker was this restore's (the same label).
            assertEquals(label == "b.log", t.store.item(extra.id) != null, label)
        }
    }
}
