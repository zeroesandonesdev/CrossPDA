package org.crosspda.hub.sync

import org.crosspda.hub.store.CopyId
import org.crosspda.hub.store.Entry
import org.crosspda.hub.store.Field
import org.crosspda.hub.store.KnowledgeVector
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** Interrupted follow-up writes, interrupted Inbox adoption, the lock, and held-entry checks. */
class HubRobustnessTest {
    private fun assertEqualStores(hub: HubSide, dev: FakeDevice) = assertEquals(syncedState(hub.store), syncedState(dev.store))

    /**
     * After one sync, both sides edit so that the next merge needs every
     * follow-up write: a hub link swept with a deleted item, an incoming link to
     * an item the hub deleted swept, a series kept against its deletion bringing
     * back its link, and a conflict note with its link.
     */
    private class FollowUps {
        val hub = HubSide()
        val dev = FakeDevice()
        val a: RecordId; val c: RecordId; val s: RecordId; val n: RecordId
        val hubLink: RecordId; val devLink: RecordId; val seriesLink: RecordId

        init {
            pair(hub, dev)
            val d = dev.store
            check(d.ensureDefaultNotebook("Inbox"))
            val ia = note("Old plan"); val ib = note("Shed"); val ic = task("Order posts")
            val isr = note("Weekly"); val inote = note("Fence", "Measure")
            for (i in listOf(ia, ib, ic, isr, inote)) check(d.createItem(i))
            check(d.attach(isr.id, ib.id))
            a = ia.id; c = ic.id; s = isr.id; n = inote.id
            seriesLink = d.linksOf(s).single().link
            check(runSession(hub, dev).hub?.ok == true)
            dev.clock.now += 50_000
            hub.clock.now += 60_000
            // Hub: a new link to A, C deleted, S renamed, N's text edited.
            check(hub.store.attach(a, ib.id))
            hubLink = hub.store.linksOf(a).single().link
            check(hub.store.deleteItem(c))
            check(hub.store.saveItem(hub.store.item(s)!!.apply { title = "Weekly review" }))
            check(hub.store.saveItem(hub.store.item(n)!!.apply { body = "Measure twice" }))
            // Device: A deleted, a link to C, S deleted, N's text edited.
            check(d.deleteItem(a))
            check(d.attach(c, ib.id))
            devLink = d.linksOf(c).single().link
            check(d.deleteItem(s))
            check(d.saveItem(d.item(n)!!.apply { body = "Buy 12" }))
            dev.clock.now += 20_000
            hub.clock.now += 20_000
        }

        fun check(hubOrDev: PimStore) {
            val st = hubOrDev
            assertTrue(st.log.find(hubLink)!!.entry.isDeleted, "the hub's link to A is swept")
            assertTrue(st.log.find(devLink)!!.entry.isDeleted, "the device's link to C is swept")
            assertNotNull(st.item(s), "S kept")
            assertFalse(st.log.find(seriesLink)!!.entry.isDeleted, "S's link brought back")
            val notes = st.itemsInNotebook(CONFLICTS_NOTEBOOK, hidden = PimStore.Hidden.Include)
            assertEquals(1, notes.size, "one conflict note")
            assertEquals(n, st.linksOf(notes.single()).single().other, "the conflict note is attached")
        }
    }

    @Test
    fun followUpWritesAreFinishedAfterAFailureAtEveryWrite() {
        val ref = FollowUps()
        assertEquals(true, runSession(ref.hub, ref.dev).hub?.ok)
        ref.check(ref.hub.store); ref.check(ref.dev.store)
        var k = 0
        while (true) {
            val f = FollowUps()
            f.hub.files.appendsLeft = k
            val first = runSession(f.hub, f.dev)
            f.hub.reopen()
            f.dev.reopen()
            val r = runSession(f.hub, f.dev)
            assertEquals(true, r.hub?.ok, "write $k: ${r.hub} ${f.dev.abort}")
            assertEqualStores(f.hub, f.dev)
            f.check(f.hub.store); f.check(f.dev.store)
            if (first.hub?.ok == true) break
            k++
        }
        assertTrue(k > 8)
    }

    @Test
    fun followUpWritesAreFinishedAfterACutAtEveryMessage() {
        val total = FollowUps().let { runSession(it.hub, it.dev).delivered }
        for (cut in 1 until total) {
            val f = FollowUps()
            runSession(f.hub, f.dev, cutAfter = cut)
            assertEquals(true, runSession(f.hub, f.dev).hub?.ok, "cut $cut")
            assertEqualStores(f.hub, f.dev)
            f.check(f.hub.store); f.check(f.dev.store)
        }
    }

    // --- Inbox adoption, interrupted ---

    private class FirstSession {
        val hub = HubSide()
        val dev = FakeDevice()
        val hubInbox: RecordId
        val devInbox: RecordId
        val item: RecordId

        init {
            pair(hub, dev)
            check(hub.store.ensureDefaultNotebook("Inbox"))
            hubInbox = hub.store.defaultNotebook()
            val n = note("Typed on the desktop")
            check(hub.store.createItem(n))
            item = n.id
            check(dev.store.ensureDefaultNotebook("Inbox"))
            check(dev.store.setCustomLabel(2, "Car"))
            devInbox = dev.store.defaultNotebook()
        }

        fun assertAdopted() {
            for (s in listOf(hub.store, dev.store)) {
                assertEquals(devInbox, s.defaultNotebook())
                assertNull(s.notebook(hubInbox))
                assertEquals(devInbox, s.item(item)!!.notebook)
                assertEquals("Car", s.customLabel(2))
            }
            val p = hub.peers.pairings.values.single()
            assertTrue(p.unknown.none { it.tag == TAG_ADOPT_PENDING || it.tag == TAG_DEVICE_AREA1 })
        }
    }

    @Test
    fun aCutFirstSessionStillAdoptsTheInbox() {
        val total = FirstSession().let { runSession(it.hub, it.dev).delivered }
        for (cut in 1 until total) {
            val f = FirstSession()
            runSession(f.hub, f.dev, cutAfter = cut)
            assertEquals(true, runSession(f.hub, f.dev).hub?.ok, "cut $cut")
            assertEqualStores(f.hub, f.dev)
            f.assertAdopted()
        }
    }

    @Test
    fun aWriteFailurePartWayThroughTheAdoptionIsFinishedNextTime() {
        var k = 0
        while (true) {
            val f = FirstSession()
            f.hub.files.appendsLeft = k
            val first = runSession(f.hub, f.dev)
            f.hub.reopen()
            f.dev.reopen()
            val r = runSession(f.hub, f.dev)
            assertEquals(true, r.hub?.ok, "write $k: ${r.hub}")
            assertEqualStores(f.hub, f.dev)
            f.assertAdopted()
            if (first.hub?.ok == true) break
            k++
        }
        assertTrue(k > 3)
    }

    // --- The lock ---

    @Test
    fun anExceptionEndsTheSessionAndReleasesTheLock() {
        val f = FollowUps() // its merge makes a conflict note, which asks for the local date
        f.hub.sync = HubSync(f.hub.store, f.hub.peers) { throw IllegalStateException("no date") }
        val r = runSession(f.hub, f.dev)
        assertEquals(ABORT_CANT_STORE, r.hub?.abort)
        assertEquals(ABORT_CANT_STORE, f.dev.abort)
        assertFalse(f.hub.sync.busy)
        f.hub.sync = HubSync(f.hub.store, f.hub.peers) { 20261224 }
        assertEquals(true, runSession(f.hub, f.dev).hub?.ok)
    }

    @Test
    fun queuedEditsRunInOrderEachOnItsOwn() {
        val f = FirstSession()
        val session = f.hub.sync.session(f.dev.pairingId)
        session.receive(f.dev.start().single())
        val order = ArrayList<Int>()
        val errors = ArrayList<Throwable>()
        f.hub.sync.onEditError = { errors += it }
        f.hub.sync.edit { order += 1; throw IllegalStateException("one") }
        f.hub.sync.edit { order += 2; f.hub.sync.edit { order += 4 } }
        f.hub.sync.edit { order += 3 }
        assertTrue(order.isEmpty())
        session.connectionLost()
        assertEquals(listOf(1, 2, 3, 4), order) // the edit made while draining queues behind the others
        assertEquals(1, errors.size)
        f.hub.sync.edit { order += 5 }
        assertEquals(5, order.last())
    }

    // --- Held entries after a restart and after a compaction ---

    @Test
    fun heldEntriesAreRefusedWhenForgedAfterAReopenAndWinnersAfterACompaction() {
        val hub = HubSide()
        val dev = FakeDevice()
        pair(hub, dev)
        val x = note("Gate hinges")
        assertTrue(dev.store.createItem(x))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        val first = dev.store.log.find(x.id)!!.entry
        dev.clock.now += 1_000
        assertTrue(dev.store.saveItem(dev.store.item(x.id)!!.apply { title = "Gate hinges, black" }))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        val second = dev.store.log.find(x.id)!!.entry
        fun forged(e: Entry) = e.copy(fields = e.fields.map { if (it.tag == 1) Field(1, "Gate latch".encodeToByteArray()) else it })
        fun send(e: Entry): Msg {
            val s = hub.sync.session(dev.pairingId)
            s.receive(dev.start().single())
            return s.receive(Msg.Batch(1, listOf(e))).single().also { s.connectionLost() }
        }
        hub.reopen()
        assertEquals(ABORT_LOOKS_COPIED, (send(forged(first)) as Msg.Abort).code) // superseded, still in the file
        assertEquals(ABORT_LOOKS_COPIED, (send(forged(second)) as Msg.Abort).code)
        var ok = false
        hub.sync.compact { ok = it }
        assertTrue(ok)
        assertEquals(ABORT_LOOKS_COPIED, (send(forged(second)) as Msg.Abort).code) // the winner is still held
        assertTrue(send(forged(first)) is Msg.Ack) // superseded entries are gone: no longer detectable (documented)
        assertEquals("Gate hinges, black", hub.store.item(x.id)!!.title) // and it loses by its stamps anyway
    }

    // --- Limits ---

    @Test
    fun oversizedBatchesAndTooManyOriginsAreRefused() {
        val f = FirstSession()
        val notes = List(33) { note("n$it").also { n -> assertTrue(f.dev.store.createItem(n)) } }
        val entries = notes.map { f.dev.store.log.find(it.id)!!.entry }
        var s = f.hub.sync.session(f.dev.pairingId)
        s.receive(f.dev.start().single())
        assertEquals(ABORT_PROTOCOL_ERROR, (s.receive(Msg.Batch(1, entries)).single() as Msg.Abort).code)
        s = f.hub.sync.session(f.dev.pairingId)
        s.receive(f.dev.start().single())
        val wide = KnowledgeVector((1..256).associate { CopyId(it.toLong() shl 8) to 5L })
        assertEquals(ABORT_CANT_STORE, (s.receive(Msg.End(wide)).single() as Msg.Abort).code)
        assertFalse(f.hub.sync.busy)
    }
}
