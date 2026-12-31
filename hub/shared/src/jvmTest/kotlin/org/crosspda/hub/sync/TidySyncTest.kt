package org.crosspda.hub.sync

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.RestoreMode
import org.crosspda.hub.store.RestoreStatus
import org.crosspda.hub.store.backupBytes
import org.crosspda.hub.store.backupNow
import org.crosspda.hub.store.backups
import org.crosspda.hub.store.LinkType
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.TYPE_ITEM
import org.crosspda.hub.store.encodeItemFields
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertTrue

/** tasks-without-notebooks 5.2: the hub tidies at the end of every sync session (design D4). */
class TidySyncTest {
    // Older firmware sends a note and task, and a task in its Inbox: after the session both copies hold a note and a
    // linked task, and no task with a notebook.
    @Test
    fun aMixedItemFromOlderFirmwareIsSplitAtTheEndOfTheSession() {
        val hub = HubSide()
        val dev = FakeDevice()
        pair(hub, dev)
        assertTrue(dev.store.ensureDefaultNotebook("Inbox"))
        val inbox = dev.store.defaultNotebook()
        // As older firmware writes them: the store's own saves would refuse the mix and drop the task's notebook.
        val xid = RecordId(ByteArray(16) { 0x30 })
        val mixed = Item(id = xid, title = "Fencing ideas", body = "Posts every 2 m", roles = Role.NOTE or Role.TASK, notebook = inbox, dueDate = 20270110)
        assertTrue(dev.store.writeRecord(TYPE_ITEM, xid, encodeItemFields(mixed)) != null)
        val tid = RecordId(ByteArray(16) { 0x50 })
        val old = Item(id = tid, title = "Pay bills", roles = Role.TASK, notebook = inbox)
        assertTrue(dev.store.writeRecord(TYPE_ITEM, tid, encodeItemFields(old)) != null)

        assertEquals(true, runSession(hub, dev).hub?.ok)
        val s = hub.store
        val x = s.item(xid)!!
        assertEquals(Role.NOTE, x.roles)
        assertEquals(inbox, x.notebook)
        assertEquals("Posts every 2 m", x.body)
        val yBytes = xid.bytes().also { it[0] = (it[0].toInt() xor 1).toByte() }
        val y = s.item(RecordId(yBytes))!!
        assertEquals(Role.TASK, y.roles)
        assertEquals(20270110, y.dueDate)
        assertEquals("", y.body)
        assertTrue(y.notebook.isZero)
        assertTrue(s.linksOf(y.id).any { it.type == LinkType.Attached && it.other == xid && it.outgoing })
        assertTrue(s.item(tid)!!.notebook.isZero)
        // The split and the clear go back in the same session: both copies end the same.
        assertEquals(Role.NOTE, dev.store.item(xid)!!.roles)
        assertEquals(Role.TASK, dev.store.item(y.id)!!.roles)
        assertTrue(dev.store.item(tid)!!.notebook.isZero)
        assertEquals(syncedState(hub.store), syncedState(dev.store))
    }

    // A restored backup from before the update holds a note and task: after the restore it is split, with an update
    // backup taken first.
    @Test
    fun aRestoreIsTidiedWithAnUpdateBackupFirst() {
        val hub = HubSide()
        assertTrue(hub.store.ensureDefaultNotebook("Inbox"))
        val xid = RecordId(ByteArray(16) { 0x30 })
        val mixed = Item(id = xid, title = "Fencing ideas", roles = Role.NOTE or Role.TASK, notebook = hub.store.defaultNotebook())
        assertTrue(hub.store.writeRecord(TYPE_ITEM, xid, encodeItemFields(mixed)) != null)
        val backup = hub.store.backupBytes(assertNotNull(hub.store.backupNow(20261224, 12 * 60 * 60)))!!
        assertTrue(hub.store.tidyTasks() == 0)
        assertEquals(Role.NOTE, hub.store.item(xid)!!.roles)
        // Back as it was, mixed again, by a restore of the old backup.
        hub.clock.now += 60_000
        var r: HubRestoreResult? = null
        hub.sync.edit { r = it.restoreOnHub(backup, RestoreMode.FromBackup, "2026-12-24-120000.log", 20261231, 13 * 60 * 60) }
        assertEquals(RestoreStatus.Done, r!!.status)
        assertEquals(0, r!!.tidyFailed)
        assertEquals(Role.NOTE, hub.store.item(xid)!!.roles)
        assertTrue("2026-12-31-130000-update.log" in hub.store.backups(), "${hub.store.backups()}")
    }

    // Review M3: the session's tidy takes an update backup before it splits; if that fails nothing is tidied (not
    // even the clears), it is logged, and both copies still end the same.
    @Test
    fun aFailedBackupInASessionLeavesTheSplitsUndone() {
        val hub = HubSide()
        val dev = FakeDevice()
        pair(hub, dev)
        assertTrue(dev.store.ensureDefaultNotebook("Inbox"))
        val inbox = dev.store.defaultNotebook()
        val xid = RecordId(ByteArray(16) { 0x30 })
        val mixed = Item(id = xid, title = "Fencing ideas", roles = Role.NOTE or Role.TASK, notebook = inbox)
        assertTrue(dev.store.writeRecord(TYPE_ITEM, xid, encodeItemFields(mixed)) != null)
        val tid = RecordId(ByteArray(16) { 0x50 })
        assertTrue(dev.store.writeRecord(TYPE_ITEM, tid, encodeItemFields(Item(id = tid, title = "Pay bills", roles = Role.TASK, notebook = inbox))) != null)
        val logged = ArrayList<String>()
        hub.sync.onLog = { logged += it }
        hub.files.failAppendTo = { "/backups/" in it }

        assertEquals(true, runSession(hub, dev).hub?.ok)
        assertEquals(Role.NOTE or Role.TASK, hub.store.item(xid)!!.roles)
        assertEquals(inbox, hub.store.item(tid)!!.notebook)
        assertEquals(Role.NOTE or Role.TASK, dev.store.item(xid)!!.roles)
        assertEquals(emptyList(), hub.store.backups())
        assertTrue(logged.single().startsWith("no backup before tidying tasks"), "$logged")
        assertEquals(syncedState(hub.store), syncedState(dev.store))
        // The next session, with the backup working, splits it.
        hub.files.failAppendTo = { false }
        assertEquals(true, runSession(hub, dev).hub?.ok)
        assertEquals(Role.NOTE, hub.store.item(xid)!!.roles)
        assertEquals(Role.NOTE, dev.store.item(xid)!!.roles)
        assertEquals(1, hub.store.backups().size)
    }
}
