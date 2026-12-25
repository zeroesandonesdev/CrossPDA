package org.crosspda.hub.sync

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RestoreMode
import org.crosspda.hub.store.RestoreStatus
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.backupBytes
import org.crosspda.hub.store.backups
import org.crosspda.hub.store.unfinishedRestore
import org.crosspda.hub.store.backupNow
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The hub-app spec's restore scenarios, restoring on the desktop and syncing with the fake device (task 10.1). */
class HubRestoreTest {
    private val noon = 12 * 60 * 60
    private val week = 7 * 24 * 60 * 60 * 1000L

    private class Copies {
        val hub = HubSide()
        val dev = FakeDevice()
        init { pair(hub, dev) }

        fun sync() {
            val r = runSession(hub, dev)
            assertEquals(true, r.hub?.ok, "${r.hub} ${dev.abort}")
        }

        fun later(ms: Long) {
            hub.clock.now += ms
            dev.clock.now += ms
        }

        /** The hub's backup "last week", its bytes. */
        fun backup(): ByteArray = hub.store.backupBytes(assertNotNull(hub.store.backupNow(20261224, 12 * 60 * 60)))!!

        fun restore(backup: ByteArray, mode: RestoreMode, seconds: Int = 12 * 60 * 60, label: String = "2026-12-24-120000.log"): HubRestoreResult {
            var r: HubRestoreResult? = null
            hub.sync.edit { r = it.restoreOnHub(backup, mode, label, 20261231, seconds) }
            return r!!
        }
    }

    private fun conflictNotes(store: PimStore): List<Item> =
        store.itemsInNotebook(CONFLICTS_NOTEBOOK, Role.NOTE, onlyThis = true, hidden = PimStore.Hidden.Include).mapNotNull { store.item(it) }

    /** "Restore from backup": a task's due date changed on the device since goes back on every copy. */
    @Test
    fun restoreFromBackupRollsBackADueDateEverywhere() {
        val c = Copies()
        val t = Item(title = "Order gravel", roles = Role.TASK, dueDate = 20270105)
        assertTrue(c.dev.store.createItem(t))
        c.sync()
        val backup = c.backup()
        c.later(week)
        assertTrue(c.dev.store.saveItem(c.dev.store.item(t.id)!!.apply { dueDate = 20270110 }))
        c.sync()
        assertEquals(20270110, c.hub.store.item(t.id)!!.dueDate)
        c.later(60_000)

        val r = c.restore(backup, RestoreMode.FromBackup)
        assertEquals(RestoreStatus.Done, r.status)
        assertEquals("2026-12-31-120000.log", r.safetyBackup)
        c.sync()
        assertEquals(20270105, c.hub.store.item(t.id)!!.dueDate)
        assertEquals(20270105, c.dev.store.item(t.id)!!.dueDate)
        assertEquals(syncedState(c.hub.store), syncedState(c.dev.store))
    }

    /** Text typed on the device since the backup is kept as a conflict note, whether or not it had synced. */
    @Test
    fun restoreFromBackupKeepsTextTypedElsewhere() {
        for (syncedFirst in listOf(true, false)) {
            val c = Copies()
            val n = Item(title = "Shed plan", body = "Backup text", roles = Role.NOTE)
            assertTrue(c.dev.store.createItem(n))
            c.sync()
            val backup = c.backup()
            c.later(week)
            assertTrue(c.dev.store.saveItem(c.dev.store.item(n.id)!!.apply { body = "Typed on the device" }))
            if (syncedFirst) c.sync()
            c.later(60_000)

            val r = c.restore(backup, RestoreMode.FromBackup)
            assertEquals(RestoreStatus.Done, r.status)
            assertEquals(if (syncedFirst) 1 else 0, r.conflictNotes, "syncedFirst=$syncedFirst")
            c.sync()
            for (store in listOf(c.hub.store, c.dev.store)) {
                assertEquals("Backup text", store.item(n.id)!!.body, "syncedFirst=$syncedFirst")
                val notes = conflictNotes(store)
                assertEquals(listOf("Typed on the device"), notes.map { it.body }, "syncedFirst=$syncedFirst")
                assertTrue(store.linksOf(n.id).any { it.other == notes.single().id }, "attached, syncedFirst=$syncedFirst")
            }
            assertEquals(syncedState(c.hub.store), syncedState(c.dev.store), "syncedFirst=$syncedFirst")
        }
    }

    /** Text edited on the desktop since (even an edit of the device's text) is replaced, with no conflict note. */
    @Test
    fun restoreFromBackupRollsBackTextEditedHere() {
        val c = Copies()
        val n = Item(title = "Shed plan", body = "Backup text", roles = Role.NOTE)
        assertTrue(c.dev.store.createItem(n))
        c.sync()
        val backup = c.backup()
        c.later(week)
        assertTrue(c.dev.store.saveItem(c.dev.store.item(n.id)!!.apply { body = "Typed on the device" }))
        c.sync()
        c.later(60_000)
        assertTrue(c.hub.store.saveItem(c.hub.store.item(n.id)!!.apply { body = "Typed on the device, then edited here" }))
        c.later(60_000)

        val r = c.restore(backup, RestoreMode.FromBackup)
        assertEquals(RestoreStatus.Done, r.status)
        assertEquals(0, r.conflictNotes)
        c.sync()
        for (store in listOf(c.hub.store, c.dev.store)) {
            assertEquals("Backup text", store.item(n.id)!!.body)
            assertTrue(conflictNotes(store).isEmpty())
        }
        assertEquals(syncedState(c.hub.store), syncedState(c.dev.store))
    }

    /** "Restore latest": a note deleted since comes back; a note edited since keeps its newer text. */
    @Test
    fun restoreLatestBringsBackOnlyWhatWasLost() {
        val c = Copies()
        val gone = Item(title = "Fence posts", body = "Six posts", roles = Role.NOTE)
        val edited = Item(title = "Shed plan", body = "Backup text", roles = Role.NOTE)
        assertTrue(c.dev.store.createItem(gone))
        assertTrue(c.dev.store.createItem(edited))
        c.sync()
        val backup = c.backup()
        c.later(week)
        assertTrue(c.dev.store.deleteItem(gone.id))
        assertTrue(c.dev.store.saveItem(c.dev.store.item(edited.id)!!.apply { body = "Newer text" }))
        c.sync()
        assertNull(c.hub.store.item(gone.id))
        c.later(60_000)

        val r = c.restore(backup, RestoreMode.Latest)
        assertEquals(RestoreStatus.Done, r.status)
        assertEquals(0, r.conflictNotes)
        c.sync()
        for (store in listOf(c.hub.store, c.dev.store)) {
            assertEquals("Six posts", store.item(gone.id)?.body)
            assertEquals("Newer text", store.item(edited.id)!!.body)
            assertTrue(conflictNotes(store).isEmpty())
        }
        assertEquals(syncedState(c.hub.store), syncedState(c.dev.store))
    }

    /** A note made private on the device since the backup keeps that text as a private note, though the backup's copy isn't private. */
    @Test
    fun aConflictNoteIsPrivateIfTheItemWasPrivateBefore() {
        val c = Copies()
        val n = Item(title = "Shed plan", body = "Backup text", roles = Role.NOTE)
        assertTrue(c.dev.store.createItem(n))
        c.sync()
        val backup = c.backup()
        c.later(week)
        assertTrue(c.dev.store.saveItem(c.dev.store.item(n.id)!!.apply { isPrivate = true; body = "Secret plan" }))
        c.sync()
        c.later(60_000)

        val r = c.restore(backup, RestoreMode.FromBackup)
        assertEquals(1, r.conflictNotes)
        c.sync()
        for (store in listOf(c.hub.store, c.dev.store)) {
            assertEquals(false, store.item(n.id)!!.isPrivate) // the backup wins
            val note = conflictNotes(store).single()
            assertEquals("Secret plan", note.body)
            assertTrue(note.isPrivate)
        }
    }

    /**
     * The notes come first, with fixed IDs, and the marker lists them: a
     * restore that stops after them (a throw, or a write failing part way)
     * and runs again ends with one note each and the text kept.
     */
    @Test
    fun aRestoreStoppedAfterItsNotesLosesNothingWhenRunAgain() {
        for (cut in listOf("throw", "write")) {
            val c = Copies()
            val a = Item(title = "Shed plan", body = "Backup A", roles = Role.NOTE)
            val b = Item(title = "Fence", body = "Backup B", roles = Role.NOTE)
            assertTrue(c.dev.store.createItem(a))
            assertTrue(c.dev.store.createItem(b))
            c.sync()
            val backup = c.backup()
            c.later(week)
            assertTrue(c.dev.store.saveItem(c.dev.store.item(a.id)!!.apply { body = "Device A" }))
            assertTrue(c.dev.store.saveItem(c.dev.store.item(b.id)!!.apply { body = "Device B" }))
            c.sync()
            c.later(60_000)

            val first = runCatching {
                c.hub.store.restoreOnHub(backup, RestoreMode.FromBackup, "b.log", 20261231, noon) {
                    if (cut == "throw") error("stopped")
                    // The marker and one restored record, then every write fails.
                    c.hub.files.appendsLeft = 2
                }
            }
            if (cut == "throw") assertTrue(first.isFailure) else assertEquals(RestoreStatus.Unfinished, first.getOrThrow().status, cut)
            c.hub.files.appendsLeft = Int.MAX_VALUE
            assertEquals(2, conflictNotes(c.hub.store).size, cut)

            c.later(1000)
            // The same restore again (its label), at a new safety backup name.
            val again = c.restore(backup, RestoreMode.FromBackup, noon + 1, "b.log")
            assertEquals(RestoreStatus.Done, again.status, cut)
            c.sync()
            for (store in listOf(c.hub.store, c.dev.store)) {
                assertEquals("Backup A", store.item(a.id)!!.body, cut)
                assertEquals("Backup B", store.item(b.id)!!.body, cut)
                assertEquals(listOf("Device A", "Device B"), conflictNotes(store).map { it.body }.sorted(), cut)
            }
            assertEquals(syncedState(c.hub.store), syncedState(c.dev.store), cut)
        }
    }

    /** Typed on the device, synced, then typed again there before the restore reaches it: both texts are kept. */
    @Test
    fun textTypedAgainAfterASyncIsKeptToo() {
        val c = Copies()
        val n = Item(title = "Shed plan", body = "Backup text", roles = Role.NOTE)
        assertTrue(c.dev.store.createItem(n))
        c.sync()
        val backup = c.backup()
        c.later(week)
        assertTrue(c.dev.store.saveItem(c.dev.store.item(n.id)!!.apply { body = "Typed first" }))
        c.sync()
        c.later(60_000)
        assertTrue(c.dev.store.saveItem(c.dev.store.item(n.id)!!.apply { body = "Typed first, then more" }))
        c.later(60_000)

        val r = c.restore(backup, RestoreMode.FromBackup)
        assertEquals(1, r.conflictNotes)
        c.sync()
        for (store in listOf(c.hub.store, c.dev.store)) {
            assertEquals("Backup text", store.item(n.id)!!.body)
            assertEquals(listOf("Typed first", "Typed first, then more"), conflictNotes(store).map { it.body }.sorted())
        }
        assertEquals(syncedState(c.hub.store), syncedState(c.dev.store))
    }

    /** A conflict note that can't be saved stops the restore: nothing is overwritten, the safety backup stays. */
    @Test
    fun aConflictNoteThatFailsStopsTheRestore() {
        val c = Copies()
        val n = Item(title = "Shed plan", body = "Backup text", roles = Role.NOTE)
        assertTrue(c.dev.store.createItem(n))
        c.sync()
        val backup = c.backup()
        c.later(week)
        assertTrue(c.dev.store.saveItem(c.dev.store.item(n.id)!!.apply { body = "Typed on the device" }))
        c.sync()
        c.later(60_000)
        // The safety backup goes to /hub/backups; the note, the first write to the log, fails.
        c.hub.files.failAppendTo = { it.startsWith("/hub/records-") }
        val r = c.restore(backup, RestoreMode.FromBackup)
        c.hub.files.failAppendTo = { false }
        assertEquals(RestoreStatus.Refused, r.status)
        assertEquals(1, r.conflictNotesFailed)
        assertEquals("2026-12-31-120000.log", r.safetyBackup)
        assertTrue("2026-12-31-120000.log" in c.hub.store.backups())
        assertNull(c.hub.store.unfinishedRestore())
        assertEquals("Typed on the device", c.hub.store.item(n.id)!!.body)
    }

    /**
     * The merge already made a note for the backup's text T and the device's D (T lost). The
     * restore's note for D has another ID ([now, then] order), so D is kept, not skipped.
     */
    @Test
    fun aMergesNoteForTheSameBodiesDoesntHideTheDevicesText() {
        val c = Copies()
        val n = Item(title = "Shed plan", body = "First", roles = Role.NOTE)
        assertTrue(c.dev.store.createItem(n))
        c.sync()
        c.later(60_000)
        assertTrue(c.hub.store.saveItem(c.hub.store.item(n.id)!!.apply { body = "Hub T" }))
        val backup = c.backup() // holds T
        c.later(60_000)
        assertTrue(c.dev.store.saveItem(c.dev.store.item(n.id)!!.apply { body = "Device D" }))
        c.sync() // concurrent: D, the newer, wins; the merge keeps T as a conflict note
        assertEquals("Device D", c.hub.store.item(n.id)!!.body)
        assertEquals(listOf("Hub T"), conflictNotes(c.hub.store).map { it.body })
        c.later(60_000)

        val r = c.restore(backup, RestoreMode.FromBackup)
        assertEquals(RestoreStatus.Done, r.status)
        assertEquals(1, r.conflictNotes)
        c.sync()
        for (store in listOf(c.hub.store, c.dev.store)) {
            assertEquals("Hub T", store.item(n.id)!!.body)
            assertTrue("Device D" in conflictNotes(store).map { it.body })
        }
        assertEquals(syncedState(c.hub.store), syncedState(c.dev.store))
    }

    /** A restore asked for during a session waits for it (design D12), like any edit. */
    @Test
    fun aRestoreDuringASessionWaitsForIt() {
        val c = Copies()
        val n = Item(title = "Shed plan", body = "Backup text", roles = Role.NOTE)
        assertTrue(c.dev.store.createItem(n))
        c.sync()
        val backup = c.backup()
        assertTrue(c.hub.store.deleteItem(n.id))
        val s = c.hub.sync.session(c.dev.pairingId)
        val hello = c.dev.start().single()
        s.receive(Frames.encode(hello))
        assertTrue(c.hub.sync.busy)
        var r: HubRestoreResult? = null
        c.hub.sync.edit { r = it.restoreOnHub(backup, RestoreMode.Latest, "b.log", 20261231, noon) }
        assertNull(r) // queued
        s.connectionLost()
        assertEquals(RestoreStatus.Done, r?.status)
        assertEquals("Backup text", c.hub.store.item(n.id)?.body)
    }
}
