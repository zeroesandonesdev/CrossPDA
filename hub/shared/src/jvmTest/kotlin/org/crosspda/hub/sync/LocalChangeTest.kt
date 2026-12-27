package org.crosspda.hub.sync

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

// HubSync.onLocalChange, the trigger of Sync automatically
// (hub-desktop-redesign 11.4): only the desktop's own saved changes count,
// never what a session merges, so an automatic Go can't answer a sync.
class LocalChangeTest {
    private val hub = HubSide()
    private var changes = 0

    init {
        hub.sync.onLocalChange = { changes++ }
    }

    @Test
    fun aSavedEditCountsAndANoOpOrCompactionDoesNot() {
        hub.sync.edit { check(it.createItem(note("Desktop"))) }
        assertEquals(1, changes)
        hub.sync.edit { it.itemCount() } // read only
        hub.sync.compact()
        assertEquals(1, changes)
    }

    @Test
    fun whatASessionMergesIsNotALocalChange() {
        val dev = FakeDevice(seed = 3)
        pair(hub, dev)
        repeat(3) { check(dev.store.createItem(note("From the device $it"))) }
        changes = 0
        val run = runSession(hub, dev)
        assertTrue(run.hub!!.ok, "${run.hub}")
        assertEquals(3, hub.store.itemCount())
        assertEquals(0, changes, "no Go after a merge: no ping-pong")
        // The next session, with nothing new on either side, changes nothing either.
        assertTrue(runSession(hub, dev).hub!!.ok)
        assertEquals(0, changes)
    }

    @Test
    fun anEditQueuedDuringASessionCountsWhenItIsWritten() {
        val dev = FakeDevice(seed = 4)
        pair(hub, dev)
        changes = 0
        val s = hub.sync.session(dev.pairingId)
        s.receive(Frames.encode(dev.start().first())) // Hello: the session takes the store
        assertTrue(hub.sync.busy)
        hub.sync.edit { check(it.createItem(note("Typed during the sync"))) }
        assertEquals(0, changes, "queued, not written yet")
        s.connectionLost()
        assertEquals(1, changes)
    }
}
